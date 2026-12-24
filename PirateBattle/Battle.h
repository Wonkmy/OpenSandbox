#pragma once
#include <glm/glm.hpp>
#include "Config.h"
#include <vector>
#include <array>
struct Ship
{
    glm::vec2 pos{}, velocity{};
    float yaw = 0, rudder = 0, turn = 0, height = 0, pitch = 0, roll = 0;
    float reload = 0, hit = 0;
    // 原固定血量和单发冷却改为按阵营配置。
    // int hp = 3;
    int hp = rules.enemyHP, ammo = rules.enemyMagazine;
    glm::vec2 Forward() const;
};

struct Island { glm::vec2 pos; bool owned = false; };
struct Shot { glm::vec2 pos, velocity; float age, height; bool friendly; };
struct Impact { glm::vec2 pos; float age; bool damage; };

class Battle
{
public:
    Ship player;
    // std::array<Ship, 3> enemies; // 敌船数量改由配置决定
    // std::array<Ship, rules.enemyCount> enemies; // 只保存本波已入场的船
    std::vector<Ship> enemies;
    static constexpr int waves = rules.enemyCount<rules.waveCount ? rules.enemyCount : rules.waveCount;
    int wave=0, waveEnd=0, spawned=0, sunk=0;
    float spawnTimer=0;
    std::array<Island, rules.islandCount> bases;
    std::vector<Shot> shots;
    std::vector<Impact> impacts;
    int goal = rules.victoryIslands, captured = 0, nearby = -1;
    int lockedEnemy = -1;
    float gunYaw = 0;
    float time = 0;
    bool started = false;
    // bool pointerOnUi = false; // 自动炮不读取鼠标
    // bool Finished() const { return player.hp <= 0 || captured >= goal; } // 占岛胜利保留给练习模式
    bool Finished() const { return player.hp<=0 || (waves>0 ? sunk>=rules.enemyCount : captured>=goal); }
    void Reset();
    void UpdateWaves(float dt);
    void UpdateLock();
    Vector3 GunPosition() const;
    void UpdateGun(float dt);
    void Sail(Ship& ship, float throttle, float steer, float dt);
    void Fire(Ship& ship);
    void Step(float dt);
    void Update(float dt);
};
