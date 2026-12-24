#include "Player.h"
#include "raylib.h"
#include <algorithm>
#include <cmath>

using glm::ivec3;
using glm::vec3;

static constexpr float radius = 0.30f, height = 1.80f, reach = 6.f;
static constexpr double doubleTapTime = 0.30, holdTime = 0.12;
static constexpr float liftSpeed = 6.f;
static constexpr BlockType materials[] = {
    BlockType::Grass, BlockType::Rock, BlockType::Dirt, BlockType::Sand, BlockType::Wood
};

vec3 Player::Eye() const { return position + vec3(0,1.62f,0); }
vec3 Player::Forward() const { return {sinf(yaw)*cosf(pitch),sinf(pitch),-cosf(yaw)*cosf(pitch)}; }
bool Player::Captured() const { return captured; }
bool Player::HasTarget() const { return hit; }
ivec3 Player::Target() const { return target; }
int Player::Selected() const { return selected; }

void Player::Spawn(Terrain& world, int x, int z)
{
    int y = world.GetHeight(x,z);
    // 出生列被挖空时，优先找附近仍有地面的列。
    if (y<Terrain::MinY)
    {
        for (int dz=-8; dz<=8 && y<Terrain::MinY; ++dz)
        {
            for (int dx=-8; dx<=8; ++dx)
            {
                y = world.GetHeight(x+dx,z+dz);
                if (y>=Terrain::MinY)
                {
                    x += dx;
                    z += dz;
                    break;
                }
            }
        }
        if (y<Terrain::MinY)
        {
            y = 0;
            world.SetBlock({x,y,z},BlockType::Rock);
        }
    }
    position = vec3(x,y+0.5f,z);
    flying = false;
    lastJumpPress = liftAt = -1;
    velocityY = 0;
    grounded = y >= Terrain::MinY;
    hit = false;
}

void Player::Capture(bool enabled)
{
    captured = enabled;
    lastJumpPress = liftAt = -1;
    if (enabled) { DisableCursor(); }
    else { EnableCursor(); }
    hit = false;
}

// 方块中心在整数坐标，偏移半格后取整，负坐标也能正确拾取。
static ivec3 Cell(vec3 p)
{
    return ivec3(glm::floor(p+0.5f));
}

bool Player::Collides(Terrain& world, vec3 feet) const
{
    const ivec3 low = Cell(feet+vec3(-radius,0.001f,-radius));
    const ivec3 high = Cell(feet+vec3(radius,height-0.001f,radius));
    for (int z=low.z; z<=high.z; ++z)
    {
        for (int x=low.x; x<=high.x; ++x)
        {
            for (int y=low.y; y<=high.y; ++y)
            {
                // 当前水面也是不透明方块，暂按实体处理。
                if (world.GetBlock({x,y,z})!=BlockType::Air)
                {
                    return true;
                }
            }
        }
    }
    return false;
}

void Player::Move(Terrain& world, float delta)
{
    auto key = [](int k){ return IsKeyDown(k) ? 1.f : 0.f; };
    vec3 forward(sinf(yaw),0,-cosf(yaw)), right(cosf(yaw),0,sinf(yaw));
    vec3 move = forward*(key(KEY_W)-key(KEY_S)) + right*(key(KEY_D)-key(KEY_A));
    if (glm::dot(move,move)>0)
    {
        move = glm::normalize(move)*(IsKeyDown(KEY_LEFT_SHIFT) ? 7.f : 4.5f);
    }
    const double now = GetTime();
    if (IsKeyPressed(KEY_SPACE))
    {
        // 双击只切换一次，退出时清除上升速度，立即交给重力。
        if (lastJumpPress >= 0 && now-lastJumpPress <= doubleTapTime)
        {
            flying = !flying;
            velocityY = 0;
            lastJumpPress = -1;
        }
        else
        {
            lastJumpPress = now;
            if (!flying && grounded) { velocityY = 8.f; }
        }
        liftAt = flying ? now+holdTime : -1;
    }
    if (flying)
    {
        // 短按不抬高，松键立即悬停。水平移动仍复用原有分轴碰撞。
        velocityY = IsKeyDown(KEY_SPACE) && liftAt >= 0 && now >= liftAt ? liftSpeed : 0.f;
    }

    // 小步分轴移动，撞墙后仍可沿墙滑动，低帧率下也不会穿过一格厚的地面。
    for (float remaining=std::min(delta,0.1f); remaining>0; )
    {
        float dt = std::min(remaining,1.f/90.f);
        remaining -= dt;
        if (!flying) { velocityY = std::max(-30.f,velocityY-22.f*dt); }
        move.y = velocityY;
        grounded = false;
        for (int axis : {0,2,1})
        {
            if (move[axis]==0)
            {
                continue;
            }
            vec3 next = position;
            next[axis] += move[axis]*dt;
            if (!Collides(world,next))
            {
                position = next;
            }
            else if (axis==1)
            {
                grounded = velocityY<0;
                if (grounded)
                {
                    position.y = floorf(position.y)+0.5f;
                }
                velocityY = 0;
            }
        }
    }
    // 最后一个时间步可能很短，额外探测脚下，避免站立时偶尔无法跳跃。
    grounded = velocityY<=0 && Collides(world,position-vec3(0,0.01f,0));
    if (position.y<Terrain::MinY-5)
    {
        Spawn(world);
    }
}

// 逐格穿过最近的方块面，记录命中格和贴着该面的空格。
void Player::Aim(Terrain& world)
{
    hit = false;
    vec3 eye = Eye(), dir = Forward();
    ivec3 cell = Cell(eye), step(glm::sign(dir));
    vec3 next(1e30f), interval(1e30f);
    for (int i=0; i<3; ++i)
    {
        if (fabsf(dir[i])>0.000001f)
        {
            interval[i] = 1.f/fabsf(dir[i]);
            next[i] = (cell[i]+step[i]*0.5f-eye[i])/dir[i];
        }
    }
    while (true)
    {
        int axis = next.x<next.y ? 0 : 1;
        if (next.z<next[axis])
        {
            axis = 2;
        }
        if (next[axis]>reach)
        {
            return;
        }
        adjacent = cell;
        cell[axis] += step[axis];
        next[axis] += interval[axis];
        if (world.GetBlock(cell)!=BlockType::Air)
        {
            target = cell;
            hit = true;
            return;
        }
    }
}

void Player::Interact(Terrain& world)
{
    auto pressed = [](int key){ return IsKeyPressed(key); };
    for (int i=0; i<5; ++i)
    {
        if (pressed(int(KEY_ONE+i)))
        {
            selected = i;
        }
    }
    // 重建世界会清空编辑，使用组合键与普通局部操作分开。
    if (IsKeyDown(KEY_LEFT_CONTROL) && (pressed(KEY_F8) || pressed(KEY_F9)))
    {
        if (pressed(KEY_F8))
        {
            world.CreateTerrain(64,48,0.f);
        }
        else
        {
            Ecosystem forest;
            forest.biome = Biome::Forest;
            world.CreateEcosystem(forest);
        }
        Spawn(world);
        return;
    }
    if (!hit)
    {
        return;
    }
    if (IsMouseButtonPressed(0))
    {
        world.RemoveBlock(target);
    }
    else if (IsMouseButtonPressed(1))
    {
        // 放置前检查玩家包围盒，不能把方块放进自己身体里。
        vec3 offset = vec3(adjacent)-position;
        if (fabsf(offset.x)>radius+0.5f || fabsf(offset.z)>radius+0.5f ||
            offset.y<=-0.5f || offset.y>=height+0.5f)
        {
            world.SetBlock(adjacent,materials[selected]);
        }
    }
    else if (pressed(KEY_T))
    {
        if (adjacent.y>target.y && world.GetBlock(target)!=BlockType::Water)
        {
            world.CreateTree(adjacent);
        }
    }
    else if (pressed(KEY_F) || pressed(KEY_G))
    {
        // 以准星为中心，F 整平，G 生成起伏地形。
        world.CreateTerrain(target-ivec3(4,0,4),9,9,pressed(KEY_F) ? 0.f : 0.35f);
    }
    else
    {
        return;
    }
    // 局部地形或树冠可能覆盖玩家，将脚底移至该列顶部。
    if (Collides(world,position))
    {
        ivec3 cell = Cell(position);
        Spawn(world,cell.x,cell.z);
    }
    Aim(world);
}

void Player::Update(Terrain& world, float delta)
{
    if (!captured)
    {
        return;
    }
    Vector2 mouse = GetMouseDelta();
    yaw += mouse.x*0.0025f;
    pitch = std::clamp(pitch-mouse.y*0.0025f,-1.54f,1.54f);
    Move(world,delta);
    Aim(world);
    Interact(world);
}
