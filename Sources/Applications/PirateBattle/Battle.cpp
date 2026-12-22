#include "Battle.h"
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <random>
#include <cstdio>

using glm::vec2;

glm::vec2 Ship::Forward() const
{
    return {sinf(yaw), -cosf(yaw)};
}

// 与 Water.vert 共用波长、振幅和传播速度。船身只跟随影响浮力的四道主浪。
static float Wave(vec2 p, float time)
{
    auto swell = [&](float angle, float ratio, float weight, float phase)
    {
        float k = 6.283185f / (7.5f * ratio);
        return 0.62f * weight * sinf(k * glm::dot(p, vec2(cosf(angle), sinf(angle))) -
                                    sqrtf(9.81f * k) * time + phase);
    };
    return swell(0.48f, 1, 0.42f, 0) + swell(1, 0.71f, 0.24f, 1.7f)
         + swell(-0.2f, 0.46f, 0.15f, 4.1f) + swell(1.72f, 0.29f, 0.1f, 2.2f);
}

void Battle::Reset()
{
    time = 0;
    captured = 0;
    nearby = -1;
    shots.clear();
    impacts.clear();
    player = {};
    player.hp = rules.playerHP;
    player.ammo = rules.playerMagazine;
    // 分扇区随机布岛，出生点和航道保持畅通。
    std::mt19937 rng(std::random_device{}());
    for (int i = 0; i < 5; ++i)
    {
        float a = i * 1.256637f + std::uniform_real_distribution<float>(-0.14f, 0.14f)(rng);
        float radius = std::uniform_real_distribution<float>(19, 29)(rng);
        bases[i] = {radius * vec2(sinf(a), -cosf(a))};
    }
    enemies = {};
    // 保留前三艘的出生位置，额外敌船沿内外两圈分布，避免数量不足时越界。
    const vec2 starts[] = {{6,-12}, {-16,-4}, {13,12}};
    for (int i = 0; i < rules.enemyCount; ++i)
    {
        auto& s = enemies[i];
        if (i < 3)
        {
            s.pos = starts[i];
        }
        else
        {
            int extra = rules.enemyCount - 3;
            int inner = std::min(12, extra);
            bool outer = i >= 3 + inner;
            float angle = 6.283185f * (outer ? (i-3-inner)/float(extra-inner) : (i-3)/float(inner));
            s.pos = (outer ? 36.f : 9.f) * vec2(sinf(angle),cosf(angle));
        }
        s.yaw = atan2f(-s.pos.x, s.pos.y) + 0.8f;
        s.reload = rules.enemyFirstDelay;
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
        s.velocity -= 1.25f * std::min(0.f, glm::dot(s.velocity, normal)) * normal;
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
    float bow = Wave(s.pos + 1.45f*f, time), stern = Wave(s.pos - 1.45f*f, time);
    float starboard = Wave(s.pos + 0.8f*right, time), port = Wave(s.pos - 0.8f*right, time);
    s.height += (0.25f*(bow+stern+port+starboard) - s.height) * 9.f * dt;
    s.pitch += ((bow-stern)/2.9f - s.pitch) * 7.f * dt;
    s.roll += ((starboard-port)/1.6f - s.turn*0.12f - s.roll) * 6.f * dt;

    // 舵要时间打满，回正后角速度仍会延续。横浪会推偏船头。
    s.rudder += (steer - s.rudder) * 3.f * dt;
    float speed = glm::dot(s.velocity, f);
    float grip = 0.58f + 0.42f * std::min(1.f, fabsf(speed)/4.f);
    s.turn += (s.rudder*2.05f*grip - 1.48f*s.turn + 1.9f*(port-starboard)) * dt;
    s.yaw += s.turn * dt;
    s.velocity += (f*(throttle*3.6f - 0.24f*speed - 0.042f*speed*fabsf(speed) - s.pitch*3.f)
                 - right*(1.45f*glm::dot(s.velocity, right) + s.roll*3.f)) * dt;
    s.pos += s.velocity * dt;
    for (const auto& base : bases)
    {
        KeepOutside(s, base.pos, 5.5f);
    }
    if (glm::length(s.pos) > 42)
    {
        vec2 n = glm::normalize(s.pos);
        s.pos = 42.f*n;
        s.velocity -= 1.3f*std::max(0.f, glm::dot(s.velocity, n))*n;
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
    shots.push_back({ship.pos + 1.95f*f, rules.shotSpeed*f, 0, ship.height + 0.75f + 1.65f*ship.pitch, friendly});
    // 原来每发都装填。现在只有打空时才换弹，保留按住左键连续开炮。
    // ship.reload = friendly ? 1.15f : 3.6f;
    --ship.ammo;
    ship.reload = ship.ammo == 0 ? (friendly ? rules.playerReload : rules.enemyReload)
                                 : (friendly ? rules.playerInterval : rules.enemyInterval);
    ship.velocity -= f * 0.65f;
}

void Battle::Step(float dt)
{
    time += dt;
    auto down = [](ImGuiKey key) { return ImGui::IsKeyDown(key) ? 1.f : 0.f; };
    Sail(player, down(ImGuiKey_W)-0.58f*down(ImGuiKey_S), down(ImGuiKey_D)-down(ImGuiKey_A), dt);
    if (ImGui::IsMouseDown(0) && !ImGui::GetIO().WantCaptureMouse)
    {
        Fire(player);
    }

    for (auto& s : enemies)
    {
        if (s.hp <= 0)
        {
            continue;
        }
        vec2 target = player.pos - s.pos;
        float distance = glm::length(target);
        vec2 aim = target + player.velocity * (distance/rules.shotSpeed);
        bool blocked = false;
        // 遇岛先绕开，接近射程后减速并用反舵抵消惯性。
        for (const auto& b : bases)
        {
            vec2 delta = b.pos - s.pos;
            float t = glm::dot(delta,target) / std::max(0.01f,distance*distance);
            if (t > 0 && t < 1 && glm::length(delta-t*target) < 5.4f)
            {
                vec2 side = vec2(-target.y,target.x)/distance;
                aim = delta + (glm::dot(delta,side)>0 ? -8.f : 8.f)*side;
                blocked = true;
                break;
            }
        }
        vec2 f = s.Forward();
        float error = atan2f(f.x*aim.y-f.y*aim.x, glm::dot(f,aim));
        float steer = std::clamp(2.2f*error - 1.5f*s.turn - 0.4f*s.rudder, -1.f, 1.f);
        float throttle = distance < 6 ? -0.48f : (distance > 12 || blocked ? 0.76f : 0.f);
        if (fabsf(error) > 1.15f && throttle > 0)
        {
            throttle = 0;
        }
        Sail(s, throttle, steer, dt);
        KeepOutside(s, player.pos, 3.4f);
        for (auto& other : enemies)
        {
            if (&other != &s && other.hp > 0)
            {
                KeepOutside(s, other.pos, 3.4f);
            }
        }
        if (!blocked && distance < rules.enemyRange && glm::dot(s.Forward(), aim) > 0.996f*glm::length(aim))
        {
            Fire(s);
        }
    }

    for (auto& hit : impacts)
    {
        hit.age += dt;
    }
    std::erase_if(impacts, [](const Impact& h){ return h.age > 0.42f; });
    for (auto& shot : shots)
    {
        shot.age += dt;
        shot.pos += shot.velocity*dt;
        bool stop = shot.age >= rules.shotLifetime;
        for (const auto& b : bases)
        {
            stop |= glm::distance(b.pos, shot.pos) < 4.3f;
        }
        bool damage = false;
        auto strike = [&](Ship& s)
        {
            // 以船身中轴线段判断命中，侧面对炮火暴露的面积更大。
            vec2 offset = shot.pos-s.pos;
            vec2 f = s.Forward();
            if (!stop && s.hp > 0 && glm::length(offset-f*std::clamp(glm::dot(offset,f),-1.1f,1.1f)) < 0.95f)
            {
                // --s.hp; // 改用配置伤害，避免血量变成负数
                s.hp = std::max(0, s.hp - rules.damage);
                s.hit = 0.35f;
                s.velocity += shot.velocity*0.05f;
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
}

void Battle::Update(float dt)
{
    if (ImGui::IsKeyPressed(ImGuiKey_R, false))
    {
        Reset();
        started = false;
    }
    if (!started || Finished())
    {
        return;
    }
    // 限制步长，低帧率时炮弹也不会穿过船身。
    for (float left = std::min(dt, 0.1f); left > 0 && player.hp > 0; )
    {
        float step = std::min(left, 1.f/60.f);
        Step(step);
        left -= step;
    }
    nearby = -1;
    for (int i = 0; i < 5; ++i)
    {
        if (!bases[i].owned && glm::distance(player.pos,bases[i].pos) < rules.captureDistance)
        {
            nearby = i;
            break;
        }
    }
    if (nearby >= 0 && player.hp > 0 && ImGui::IsKeyPressed(ImGuiKey_E,false))
    {
        bases[nearby].owned = true;
        ++captured;
        nearby = -1;
    }
}

// 所有标记复用同一个相机投影，瞄准线只显示船头真实方向。
void Battle::Hud()
{
    auto* ui = ImGui::GetBackgroundDrawList();
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    const float w = size.x, h = size.y;
    constexpr ImU32 navy = IM_COL32(9,27,40,226), gold = IM_COL32(255,211,113,255);
    constexpr ImU32 cyan = IM_COL32(95,241,220,255), red = IM_COL32(255,102,80,255);
    constexpr ImU32 ivory = IM_COL32(255,248,221,255);
    auto project = [&](vec2 p, float y)
    {
        glm::vec4 q = vp * glm::vec4(p.x,y,p.y,1);
        if (q.w < 0.1f)
        {
            return ImVec2(-500,-500);
        }
        return ImVec2((1+q.x/q.w)*w*0.5f,(1-q.y/q.w)*h*0.5f);
    };
    auto label = [&](ImVec2 p, const char* text, ImU32 color)
    {
        float half = ImGui::CalcTextSize(text).x*0.5f;
        ui->AddRectFilled({p.x-half-11,p.y-6},{p.x+half+11,p.y+23},navy,6);
        ui->AddText({p.x-half,p.y},color,text);
    };

    if (!started || Finished())
    {
        ImGui::SetNextWindowPos({w*0.5f,h*0.5f},ImGuiCond_Always,{0.5f,0.5f});
        ImGui::SetNextWindowSize({390,0});
        ImGui::PushStyleColor(ImGuiCol_WindowBg,navy);
        ImGui::PushStyleColor(ImGuiCol_Button,IM_COL32(20,123,125,255));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,12);
        ImGui::Begin("##voyage",nullptr,ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                     ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        ImGui::TextColored({1,0.83f,0.44f,1},"%s",!started ? "群岛争夺战    /    PIRATE BATTLE" :
                           (player.hp <= 0 ? "战舰沉没    /    远航失败" : "群岛归航    /    占领成功"));
        ImGui::Separator();
        if (!started)
        {
            ImGui::TextUnformatted("W / S   前进与倒船     A / D   左右打舵");
            ImGui::TextUnformatted("鼠标左键   船头开炮    E   靠近占岛");
            ImGui::TextDisabled("提前回舵，留意横浪。金色岛屿为目标。");
            ImGui::SliderInt("胜利岛数",&goal,1,5,"%d 座");
            if (ImGui::Button("扬帆出航",{-1,38}))
            {
                started = true;
            }
        }
        else
        {
            ImGui::Text("已占领 %d / %d 座岛屿",captured,goal);
            if (ImGui::Button("再次出航",{-1,38}))
            {
                Reset();
            }
        }
        ImGui::End();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(2);
        return;
    }

    for (int i = 0; i < 5; ++i)
    {
        const auto& b = bases[i];
        char title[48];
        std::snprintf(title,sizeof(title),"%c  %s", 'A'+i,b.owned ? "已占领" : "据点");
        label(project(b.pos,5.1f), title, b.owned ? cyan : gold);
    }
    for (const auto& s : enemies)
    {
        if (s.hp <= 0)
        {
            continue;
        }
        ImVec2 p = project(s.pos,s.height+3.9f);
        ui->AddRectFilled({p.x-26,p.y-5},{p.x+26,p.y+5},navy,4);
        ui->AddRectFilled({p.x-24,p.y-3},{p.x-24+48.f*s.hp/rules.enemyHP,p.y+3},s.hit>0 ? ivory : red,3);
    }
    for (int i=0; i<9; ++i)
    {
        ImVec2 p = project(player.pos+(2.5f+i*0.84f)*player.Forward(),0.35f);
        ui->AddCircleFilled(p,3.6f,navy);
        ui->AddCircleFilled(p,2.1f,player.reload>0 ? ivory : gold);
    }
    for (const auto& shot : shots)
    {
        float t = shot.age/rules.shotLifetime;
        float y = shot.height*(1-t)+4.f*t*(1-t);
        ImVec2 p = project(shot.pos,y);
        ImU32 tint = shot.friendly ? gold : red;
        ui->AddLine(project(shot.pos-shot.velocity*0.045f,y),p,tint,3);
        ui->AddCircle(p,5,tint,12,2);
    }
    for (const auto& hit : impacts)
    {
        float t = hit.age/0.42f;
        ImVec2 p = project(hit.pos,0.65f);
        ui->AddCircle(p,7+24*t,IM_COL32(255,hit.damage?165:245,hit.damage?67:255,int(255*(1-t))),24,4);
    }
    // 在瞄准点和炮弹之后绘制，避免遮住玩家血条。受击只闪边框，血量保持绿色。
    const ImVec2 hpPos = project(player.pos, player.height + 4.1f);
    const float hpRatio = std::clamp(float(player.hp) / rules.playerHP, 0.f, 1.f);
    ui->AddRectFilled({hpPos.x-38, hpPos.y-6}, {hpPos.x+38, hpPos.y+6}, navy, 5);
    ui->AddRectFilled({hpPos.x-36, hpPos.y-4}, {hpPos.x-36+72*hpRatio, hpPos.y+4},
                      IM_COL32(76, 232, 122, 255), 3);
    if (player.hit > 0)
    {
        ui->AddRect({hpPos.x-38, hpPos.y-6}, {hpPos.x+38, hpPos.y+6}, ivory, 5, 0, 2);
        ui->AddRect({3,3},{w-3,h-3},IM_COL32(255,72,36,int(player.hit*560)),0,0,8);
    }

    // 海图上方同样指北，地图圆周对应航行边界。
    constexpr float cx=113, cy=118;
    ui->AddCircleFilled({cx,cy},94,navy,64);
    ui->AddCircle({cx,cy},89,IM_COL32(214,201,154,200),64,1.5f);
    ui->AddCircle({cx,cy},45,IM_COL32(214,201,154,60),48);
    ui->AddText({cx-5,cy-87},ivory,"N");
    auto map = [](vec2 p){ return ImVec2(cx+p.x*2.1f,cy+p.y*2.1f); };
    for (const auto& b : bases)
    {
        ui->AddCircleFilled(map(b.pos),7,b.owned ? cyan : gold);
    }
    for (const auto& s : enemies)
    {
        if (s.hp > 0)
        {
            ui->AddCircleFilled(map(s.pos),4.5f,red);
        }
    }
    vec2 f = player.Forward(), r(-f.y,f.x);
    ui->AddTriangleFilled(map(player.pos+4.f*f),map(player.pos-2.5f*f+2.2f*r),
                          map(player.pos-2.5f*f-2.2f*r),ivory);
    char text[128];
    std::snprintf(text,sizeof(text),"占领   %d / %d      船体   %d / %d",captured,goal,player.hp,rules.playerHP);
    label({w*0.5f,25},text,gold);
    if (nearby >= 0)
    {
        label({w*0.5f,h-129},"按 E 占领据点",gold);
    }
    else if (glm::length(player.pos)>39)
    {
        label({w*0.5f,h-129},"接近海域边界，请调头",gold);
    }
    const char* status = player.ammo == 0 ? "火炮装填中" : (player.reload > 0 ? "射击间隔" : "船头炮就绪");
    std::snprintf(text,sizeof(text),"%s    %d / %d",status,player.ammo,rules.playerMagazine);
    label({w*0.5f,h-86},text,player.reload>0 ? ivory : cyan);
    ui->AddRectFilled({w*0.5f-55,h-62},{w*0.5f+55,h-58},navy);
    const float duration = player.ammo == 0 ? rules.playerReload : rules.playerInterval;
    ui->AddRectFilled({w*0.5f-55,h-62},{w*0.5f+55-110*player.reload/duration,h-58},cyan);
    label({w*0.5f,h-38},"W S 航行    A D 转舵    左键开炮    E 占岛    R 重开    F3 统计",ivory);
}
