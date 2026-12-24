#pragma once
#include "Terrain.h"

// position 是脚底中心。玩家只依赖方块查询和编辑接口，不持有渲染资源。
class Player
{
public:
    void Spawn(Terrain& world, int x = 0, int z = 0);
    void Capture(bool enabled);
    void Update(Terrain& world, float delta);
    glm::vec3 Eye() const;
    glm::vec3 Forward() const;
    bool Captured() const;
    bool Flying() const { return flying; }
    bool HasTarget() const;
    glm::ivec3 Target() const;
    int Selected() const;

private:
    glm::vec3 position{};
    float yaw = 0, pitch = -0.32f, velocityY = 0;
    bool grounded = false, captured = false, hit = false;
    bool flying = false;
    double lastJumpPress = -1, liftAt = -1;
    glm::ivec3 target{}, adjacent{};
    int selected = 0;
    bool Collides(Terrain& world, glm::vec3 feet) const;
    void Move(Terrain& world, float delta);
    void Aim(Terrain& world);
    void Interact(Terrain& world);
};
