#include "Battle.h"
#include "raylib.h"
#include "raymath.h"
#include <algorithm>
#include <cmath>
#include <random>
#include <cstdio>

using glm::vec2;

glm::vec2 Ship::Forward() const
{
    return {sinf(yaw), -cosf(yaw)};
}

static float Height(vec2 p,float time)
{
    return WaveHeight({p.x,p.y},time,rules.sea);
}

void Battle::Reset()
{
    time = 0;
    captured = 0;
    nearby = -1;
    shots.clear();
    impacts.clear();
    player = {};
    player.pos = {rules.playerStart.x,rules.playerStart.y};
    player.yaw = rules.playerYaw;
    gunYaw = player.yaw;
    lockedEnemy = -1;
    player.hp = rules.playerHP;
    player.ammo = rules.playerMagazine;
    // 分扇区随机布岛，出生点和航道保持畅通。
    std::mt19937 rng(rules.seed ? unsigned(rules.seed) : std::random_device{}());
    for (int i = 0; i < rules.islandCount; ++i)
    {
        float a = i * (2*PI/rules.islandCount) + std::uniform_real_distribution<float>(-rules.angleJitter,rules.angleJitter)(rng);
        float radius = std::uniform_real_distribution<float>(rules.minRadius,rules.maxRadius)(rng);
        bases[i] = {radius * vec2(sinf(a), -cosf(a))};
    }
    enemies.clear();
    wave = waveEnd = spawned = sunk = 0;
    spawnTimer = 0;
    /* 原开局一次性生成所有敌船，改为出航后按波次入场。
    enemies = {};
    // 保留前三艘的出生位置，额外敌船沿内外两圈分布，避免数量不足时越界。
    const auto& starts = rules.starts;
    for (int i = 0; i < rules.enemyCount; ++i)
    {
        auto& s = enemies[i];
        if (i < 3)
        {
            s.pos = {starts[i].x,starts[i].y};
        }
        else
        {
            int extra = rules.enemyCount - 3;
            int inner = std::min(rules.innerCapacity, extra);
            bool outer = i >= 3 + inner;
            float angle = 6.283185f * (outer ? (i-3-inner)/float(extra-inner) : (i-3)/float(inner));
            s.pos = (outer ? rules.outerRadius : rules.innerRadius) * vec2(sinf(angle),cosf(angle));
        }
        s.yaw = atan2f(-s.pos.x, s.pos.y) + rules.enemyYawOffset;
        s.reload = rules.enemyFirstDelay;
    }
    UpdateLock();
    */
}

void Battle::UpdateWaves(float dt)
{
    if (spawned>=rules.enemyCount) { return; }
    spawnTimer -= dt;
    if (spawnTimer>0) { return; }
    if (sunk==waveEnd)
    {
        // 清场后才释放旧船，战斗中不改变锁定目标的下标。
        enemies.clear();
        lockedEnemy = -1;
        ++wave;
        // 按波次权重计算累计数量，给后续每波至少留一艘。
        float share = float(wave)*(wave+1)/(std::max(1,waves)*(waves+1.f));
        waveEnd = std::clamp(int(roundf(rules.enemyCount*share)),waveEnd+1,rules.enemyCount-(waves-wave));
    }
    if (spawned>=waveEnd) { return; }

    // 轮换入场方向。找不到空位时下一帧再试，不消耗本波名额。
    for (int i=0; i<24; ++i)
    {
        float angle = (spawned*137.5f+i*15.f)*DEG2RAD;
        vec2 pos = player.pos+rules.spawnDistance*vec2(cosf(angle),sinf(angle));
        if (glm::length(pos)>rules.boundary) { continue; }
        bool blocked = false;
        for (const auto& island : bases)
        {
            if (glm::distance(island.pos,pos)<rules.islandRadius+rules.shipDistance*.5f) { blocked=true; break; }
        }
        for (const auto& other : enemies)
        {
            if (other.hp>0 && glm::distance(other.pos,pos)<rules.shipDistance) { blocked=true; break; }
        }
        if (blocked) { continue; }
        Ship& enemy = enemies.emplace_back();
        enemy.pos = pos;
        enemy.height = Height(pos,time);
        enemy.yaw = atan2f(player.pos.x-pos.x,pos.y-player.pos.y);
        enemy.reload = rules.enemyFirstDelay;
        ++spawned;
        spawnTimer = rules.spawnInterval;
        break;
    }
}

Vector3 Battle::GunPosition() const
{
    // 炮座跟随甲板起伏，绘制和发射共用这一位置。
    Vector3 offset = Vector3Transform(rules.gunMount,Sea::ShipPose(player.yaw,player.pitch,player.roll));
    return {player.pos.x+offset.x,player.height+offset.y,player.pos.y+offset.z};
}

void Battle::UpdateLock()
{
    // 目标脱离射程也保留锁定，只有击沉后才重新选敌。
    if (lockedEnemy>=0 && enemies[lockedEnemy].hp>0) { return; }
    lockedEnemy = -1;
    Vector3 gun = GunPosition();
    float nearest = 0;
    for (int i=0; i<int(enemies.size()); ++i)
    {
        if (enemies[i].hp<=0) { continue; }
        if (glm::distance(vec2(gun.x,gun.z),enemies[i].pos)>rules.playerRange) { continue; }
        float distance = glm::distance(player.pos,enemies[i].pos);
        if (lockedEnemy<0 || distance<nearest)
        {
            nearest = distance;
            lockedEnemy = i;
        }
    }
    /* 原锁定会接管玩家船头和速度，改由独立炮塔追踪。
    if (lockedEnemy<0) { return; }
    vec2 delta = enemies[lockedEnemy].pos-player.pos;
    float speed = glm::dot(player.velocity,player.Forward());
    player.turn = player.rudder = 0;
    player.yaw = atan2f(delta.x,-delta.y);
    float limit = rules.playerMaxSpeed*rules.lockSpeedScale;
    player.velocity = player.Forward()*std::clamp(speed,-limit*rules.reverse,limit);
    */
}

void Battle::UpdateGun(float dt)
{
    if (lockedEnemy<0) { return; }
    const Ship& target = enemies[lockedEnemy];
    Vector3 gun = GunPosition();
    vec2 delta = target.pos-vec2(gun.x,gun.z);
    float distance = glm::length(delta);
    // 预瞄移动目标，跨过正负 180 度时仍沿最短方向转炮。
    float travel = std::max(0.f,distance-rules.gunLength*rules.gunScale)/rules.shotSpeed;
    vec2 aim = delta+target.velocity*(rules.lead*travel);
    float error = remainderf(atan2f(aim.x,-aim.y)-gunYaw,2*PI);
    float step = rules.gunTurnSpeed*DEG2RAD*dt;
    gunYaw = remainderf(gunYaw+std::clamp(error,-step,step),2*PI);
    if (distance<=rules.playerRange && fabsf(error)<=step)
    {
        Fire(player);
    }
}

static void KeepOutside(Ship& s, vec2 center, float radius)
{
    vec2 diff = s.pos - center;
    float d = glm::length(diff);
    if (d < radius)
    {
        vec2 normal = d > 0.001f ? diff / d : vec2(1, 0);
        s.pos = center + radius * normal;
        s.velocity -= rules.islandBounce * std::min(0.f, glm::dot(s.velocity, normal)) * normal;
    }
}

void Battle::Sail(Ship& s, float throttle, float steer, float dt)
{
    s.reload = std::max(0.f, s.reload - dt);
    if (s.ammo == 0 && s.reload <= 0)
    {
        s.ammo = (&s == &player) ? rules.playerMagazine : rules.enemyMagazine;
    }
    s.hit = std::max(0.f, s.hit - dt);
    vec2 f = s.Forward(), right(-f.y, f.x);
    float bow = Height(s.pos + rules.bow*f, time), stern = Height(s.pos - rules.bow*f, time);
    float starboard = Height(s.pos + rules.beam*right, time), port = Height(s.pos - rules.beam*right, time);
    s.height += (0.25f*(bow+stern+port+starboard) - s.height) * rules.heaveRate * dt;
    s.pitch += ((bow-stern)/(2*rules.bow) - s.pitch) * rules.pitchRate * dt;
    const bool isPlayer = &s == &player;
    float bank = isPlayer ? rules.playerBank : rules.bank;
    s.roll += ((starboard-port)/(2*rules.beam) - s.turn*bank - s.roll) * rules.rollRate * dt;

    float speed = glm::dot(s.velocity, f);
    float drag = rules.drag, sideDrag = rules.lateralDrag, wavePush = rules.slopeForce;
    if (isPlayer)
    {
        // 玩家直接控制目标角速度，低速也能瞄准。松键或反打时快速消除旧转速。
        s.rudder = steer;
        float target = steer*rules.playerTurnSpeed*DEG2RAD;
        float response = (steer==0 || steer*s.turn<0) ? rules.playerTurnStop : rules.playerTurnResponse;
        s.turn += (target-s.turn)*(1.f-expf(-response*dt));
        s.yaw += s.turn*dt;

        // 让航向跟随本帧的转角，保留少量侧滑和炮击后坐力。
        float angle = s.turn*dt*rules.playerCourseFollow;
        s.velocity = s.velocity*cosf(angle) + vec2(-s.velocity.y,s.velocity.x)*sinf(angle);
        f = s.Forward();
        right = vec2(-f.y,f.x);
        speed = glm::dot(s.velocity,f);
        // 旧版玩家和敌船共用推力、波浪和阻力积分，低速时难以精确靠岸。
        // sideDrag = rules.playerSideDrag;
        // wavePush *= rules.playerWavePush;
        // if (throttle==0) { drag += rules.playerCoastDrag; }
        // else if (throttle*speed<0) { drag += rules.playerBrake; }

        /* 旧版匀加减速，保留以便对照水阻曲线。
        float targetSpeed = throttle*rules.playerMaxSpeed;
        float acceleration = throttle<0 ? rules.playerReverseAcceleration : rules.playerAcceleration;
        if (throttle==0)
        {
            acceleration = rules.playerCoastDeceleration;
        }
        else if (throttle*speed<0)
        {
            targetSpeed = 0;
            acceleration = rules.playerBrakeDeceleration;
        }
        float change = acceleration*dt;
        */
        // 按实际转速逐渐增加水阻，回正后自然恢复航速。
        float turnRatio = std::min(1.f, fabsf(s.turn)/(rules.playerTurnSpeed*DEG2RAD));
        float limit = rules.playerMaxSpeed*(1.f-turnRatio*(1.f-rules.playerTurnRetention));
        // if (lockedEnemy>=0) { limit *= rules.lockSpeedScale; } // 转炮不影响航速
        float targetSpeed = throttle*limit;
        float ratio = speed/limit;
        float resistance = ratio*ratio;
        float power = rules.playerCoastAssist + resistance;
        if (throttle*speed < 0)
        {
            // 反向操作先用全推力制动，停稳后才切换方向。
            targetSpeed = 0;
            power = 1.f + resistance;
        }
        else if (throttle != 0)
        {
            // 推力与平方水阻平衡时达到目标速度，倒船也能快速起步。
            float relativeSpeed = speed/targetSpeed;
            power = fabsf(1.f-relativeSpeed*relativeSpeed);
        }
        float change = rules.playerAcceleration*power*dt;
        speed += std::clamp(targetSpeed-speed,-change,change);
        // 浪只影响船身姿态，转弯时仍保留横向惯性和水阻。
        float lateral = glm::dot(s.velocity,right)*std::max(0.f,1.f-rules.playerSideDrag*dt);
        s.velocity = f*speed + right*lateral;
    }
    else
    {
        // 敌船保留原来的舵效、惯性和横浪偏航，避免改变 AI 的预判。
        s.rudder += (steer - s.rudder) * rules.rudderRate * dt;
        float grip = rules.lowGrip + (1-rules.lowGrip) * std::min(1.f, fabsf(speed)/rules.gripSpeed);
        s.turn += (s.rudder*rules.steerForce*grip - rules.turnDrag*s.turn + rules.waveTurn*(port-starboard)) * dt;
        s.yaw += s.turn * dt;
        s.velocity += (f*(throttle*rules.thrust - drag*speed - rules.quadraticDrag*speed*fabsf(speed) - s.pitch*wavePush)
                     - right*(sideDrag*glm::dot(s.velocity, right) + s.roll*wavePush)) * dt;
    }
    s.pos += s.velocity * dt;
    for (const auto& base : bases)
    {
        KeepOutside(s, base.pos, rules.islandRadius);
    }
    if (glm::length(s.pos) > rules.boundary)
    {
        vec2 n = glm::normalize(s.pos);
        s.pos = rules.boundary*n;
        s.velocity -= rules.edgeBounce*std::max(0.f, glm::dot(s.velocity, n))*n;
    }
}

void Battle::Fire(Ship& ship)
{
    if (ship.reload > 0)
    {
        return;
    }
    bool friendly = &ship == &player;
    vec2 f = ship.Forward();
    if (friendly)
    {
        Vector3 gun = GunPosition();
        f = vec2(sinf(gunYaw),-cosf(gunYaw));
        vec2 muzzle = vec2(gun.x,gun.z)+rules.gunLength*rules.gunScale*f;
        shots.push_back({muzzle,rules.shotSpeed*f,0,gun.y+rules.gunHeight*rules.gunScale,true});
    }
    else
    {
        shots.push_back({ship.pos + rules.muzzle*f, rules.shotSpeed*f, 0, ship.height + rules.muzzleHeight + rules.muzzlePitch*ship.pitch, friendly});
    }
    // 只有打空时才换弹。
    // ship.reload = friendly ? 1.15f : 3.6f;
    --ship.ammo;
    ship.reload = ship.ammo == 0 ? (friendly ? rules.playerReload : rules.enemyReload)
                                 : (friendly ? rules.playerInterval : rules.enemyInterval);
    ship.velocity -= f * rules.recoil;
}

void Battle::Step(float dt)
{
    time += dt;
    UpdateWaves(dt);
    auto down = [](int key) { return IsKeyDown(key) ? 1.f : 0.f; };
    // float steerInput = lockedEnemy>=0 ? 0.f : down(rules.rightKey)-down(rules.leftKey); // 取消锁舵
    float steerInput = down(rules.rightKey)-down(rules.leftKey);
    Sail(player, down(rules.forwardKey)-rules.reverse*down(rules.reverseKey), steerInput, dt);
    UpdateLock();
    UpdateGun(dt);
    /* 原鼠标开炮改为对准后自动开火。
    if (!pointerOnUi && IsMouseButtonDown(rules.fireButton))
    {
        Fire(player);
    }
    */

    for (auto& s : enemies)
    {
        if (s.hp <= 0)
        {
            continue;
        }
        vec2 target = player.pos - s.pos;
        float distance = glm::length(target);
        vec2 aim = target + player.velocity * (rules.lead*distance/rules.shotSpeed);
        bool blocked = false;
        // 遇岛先绕开，接近射程后减速并用反舵抵消惯性。
        for (const auto& b : bases)
        {
            vec2 delta = b.pos - s.pos;
            float t = glm::dot(delta,target) / std::max(0.01f,distance*distance);
            if (t > 0 && t < 1 && glm::length(delta-t*target) < rules.avoidRadius)
            {
                vec2 side = vec2(-target.y,target.x)/distance;
                aim = delta + (glm::dot(delta,side)>0 ? -rules.detour : rules.detour)*side;
                blocked = true;
                break;
            }
        }
        vec2 f = s.Forward();
        float error = atan2f(f.x*aim.y-f.y*aim.x, glm::dot(f,aim));
        float steer = std::clamp(rules.aimGain*error - rules.turnBrake*s.turn - rules.rudderBrake*s.rudder, -1.f, 1.f);
        float throttle = distance < rules.retreatDistance ? rules.retreat : (distance > rules.chaseDistance || blocked ? rules.chase : 0.f);
        if (fabsf(error) > rules.stopAngle && throttle > 0)
        {
            throttle = 0;
        }
        Sail(s, throttle, steer, dt);
        KeepOutside(s, player.pos, rules.shipDistance);
        for (auto& other : enemies)
        {
            if (&other != &s && other.hp > 0)
            {
                KeepOutside(s, other.pos, rules.shipDistance);
            }
        }
        if (!blocked && distance < rules.enemyRange && glm::dot(s.Forward(), aim) > rules.fireCos*glm::length(aim))
        {
            Fire(s);
        }
    }

    for (auto& hit : impacts)
    {
        hit.age += dt;
    }
    std::erase_if(impacts, [](const Impact& h){ return h.age > rules.impactDuration; });
    for (auto& shot : shots)
    {
        shot.age += dt;
        shot.pos += shot.velocity*dt;
        bool stop = shot.age >= rules.shotLifetime;
        for (const auto& b : bases)
        {
            stop |= glm::distance(b.pos, shot.pos) < rules.shotIslandRadius;
        }
        bool damage = false;
        auto strike = [&](Ship& s)
        {
            // 以船身中轴线段判断命中，侧面对炮火暴露的面积更大。
            vec2 offset = shot.pos-s.pos;
            vec2 f = s.Forward();
            if (!stop && s.hp > 0 && glm::length(offset-f*std::clamp(glm::dot(offset,f),-rules.hitLength,rules.hitLength)) < rules.hitRadius)
            {
                // --s.hp; // 改用配置伤害，避免血量变成负数
                s.hp = std::max(0, s.hp - rules.damage);
                if (shot.friendly && s.hp==0)
                {
                    ++sunk;
                    if (sunk==waveEnd) { spawnTimer=rules.waveBreak; }
                }
                s.hit = rules.flashTime;
                s.velocity += shot.velocity*rules.knockback;
                damage = stop = true;
            }
        };
        if (shot.friendly)
        {
            for (auto& s : enemies)
            {
                strike(s);
            }
        }
        else
        {
            strike(player);
        }
        if (stop)
        {
            impacts.push_back({shot.pos,0,damage});
            shot.age = -1;
        }
    }
    std::erase_if(shots, [](const Shot& s){ return s.age < 0; });
    // 敌船移动或沉没后立即更新，画面和下一步操控使用同一个目标。
    UpdateLock();
}

void Battle::Update(float dt)
{
    if (IsKeyPressed(rules.restartKey))
    {
        Reset();
        started = false;
    }
    if (!started || Finished())
    {
        return;
    }
    // 限制步长，低帧率时炮弹也不会穿过船身。
    for (float left = std::min(dt, rules.maxFrame); left > 0 && !Finished(); )
    {
        float step = std::min(left, rules.step);
        Step(step);
        left -= step;
    }
    nearby = -1;
    for (int i = 0; i < rules.islandCount; ++i)
    {
        if (!bases[i].owned && glm::distance(player.pos,bases[i].pos) < rules.captureDistance)
        {
            nearby = i;
            break;
        }
    }
    if (nearby >= 0 && !Finished() && IsKeyPressed(rules.captureKey))
    {
        bases[nearby].owned = true;
        if (waves>0) { player.hp=std::min(rules.playerHP,player.hp+rules.islandHeal); }
        ++captured;
        nearby = -1;
    }
}

