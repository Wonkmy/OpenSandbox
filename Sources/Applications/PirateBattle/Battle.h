#pragma once
#include <OpenSandboxRender/Environment.h>
#include <OpenSandboxRender/SceneDepth.h>
#include <OpenSandboxRender/StatsPanel.h>
#include <array>
#include <vector>

// 只改这里的默认值，时间单位为秒。弹夹容量为 1 时，每发都需要完整装填。
struct GameConfig
{
    int enemyCount = 3;            // 敌船数量，0 可练习航行
    int playerHP = 10;
    int enemyHP = 3;
    int victoryIslands = 3;        // 默认胜利目标，开局仍可改为 1~5
    float captureDistance = 8.f;

    int playerMagazine = 1;        // 玩家每夹弹数
    float playerInterval = 0.25f;  // 夹内射击间隔
    float playerReload = 1.15f;    // 打空后整夹装填时间
    int enemyMagazine = 1;
    float enemyInterval = 0.55f;
    float enemyReload = 3.6f;
    float enemyFirstDelay = 2.5f;  // 开局首次开火延迟
    float enemyRange = 21.f;

    float shotSpeed = 21.f;
    float shotLifetime = 1.08f;
    int damage = 1;                // 双方单发伤害
};
inline constexpr GameConfig rules{};
static_assert(rules.enemyCount >= 0 && rules.playerHP > 0 && rules.enemyHP > 0);
static_assert(rules.playerMagazine > 0 && rules.enemyMagazine > 0 && rules.damage > 0);
static_assert(rules.playerInterval > 0 && rules.enemyInterval > 0 && rules.playerReload > 0 && rules.enemyReload > 0);
static_assert(rules.shotSpeed > 0 && rules.shotLifetime > 0 && rules.enemyRange > 0);
static_assert(rules.victoryIslands >= 1 && rules.victoryIslands <= 5 && rules.captureDistance > 5.5f);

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
    OpenSandbox::Context::Driver driver{OpenSandbox::Settings::DriverSettings{}};
    OpenSandbox::Render::Environment sky;
    OpenSandbox::Render::SceneDepth depth;
    OpenSandbox::Buffers::VertexArray vao;
    OpenSandbox::Resources::ShaderProgram water, material;
    OpenSandbox::Render::Mesh vessel, pirate, cannon, ball, island, tower, palm, flag, blackFlag;

    Ship player;
    // std::array<Ship, 3> enemies; // 敌船数量改由配置决定
    std::array<Ship, rules.enemyCount> enemies;
    std::array<Island, 5> bases;
    std::vector<Shot> shots;
    std::vector<Impact> impacts;
    int goal = rules.victoryIslands, captured = 0, nearby = -1;
    float time = 0;
    bool started = false;
    glm::mat4 vp{1};
    bool Finished() const { return player.hp <= 0 || captured >= goal; }
    void Reset();
    void Sail(Ship& ship, float throttle, float steer, float dt);
    void Fire(Ship& ship);
    void Step(float dt);
    void Hud();
    void DrawOcean(int width, int height, const glm::vec3& eye, const glm::mat4& projection);

public:
    OpenSandbox::Render::StatsPanel stats{false};
    Battle();
    void Update(float dt);
    void Draw(int width, int height);
    void EndFrame() { driver.OnFrameCompleted(); }
    const auto& GetDrawStats() const { return driver.GetDrawStats(); }
};
