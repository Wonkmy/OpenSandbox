#pragma once
#include "Terrain.h"

struct GLFWwindow;

// position 是脚底中心。玩家只依赖方块查询和编辑接口，不持有渲染资源。
class Player
{
public:
    void Spawn(Terrain& world, int x = 0, int z = 0);
    void Capture(GLFWwindow* window, bool enabled);
    void Update(GLFWwindow* window, Terrain& world, float delta);
    glm::vec3 Eye() const;
    glm::vec3 Forward() const;
    bool Captured() const;
    bool HasTarget() const;
    glm::ivec3 Target() const;
    int Selected() const;

private:
    glm::vec3 position{};
    float yaw = 0, pitch = -0.32f, velocityY = 0;
    bool grounded = false, captured = false, hit = false;
    double lastX = 0, lastY = 0;
    glm::ivec3 target{}, adjacent{};
    int selected = 0;
    bool Collides(Terrain& world, glm::vec3 feet) const;
    void Move(Terrain& world, float delta);
    void Aim(Terrain& world);
    void Interact(Terrain& world);
};
