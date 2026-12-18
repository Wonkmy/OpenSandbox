#pragma once
#include <OpenSandboxRender/Environment.h>
#include <OpenSandboxRender/StatsPanel.h>
#include <OpenSandboxRender/Mesh.h>
#include <OpenSandboxRender/SceneDepth.h>
#include <filesystem>
#include <memory>
#include <vector>

struct Surface
{
    float height, length, speed, direction, detail;
    glm::vec3 base, crest;
};

struct Water
{
    float steepness = 0.76f, ripples = 0.13f, scale = 1.0f;
    float depth = 1.6f, absorption = 0.85f, refraction = 1.333f, caustics = 0.35f;
    float reflection = 1.0f, roughness = 0.095f;
    float foam = 0.95f, threshold = 0.30f, foamScale = 1, shore = 0.42f;
    bool rocks = true;
    float rockSize = 1;
};

struct Lava
{
    float cooling = 0.52f, fissure = 0.18f, heat = 1.15f, shear = 0.72f;
    int sparks = 120;
};

struct Air
{
    float swirl = 1.45f, spread = 1.0f, trail = 1.0f, width = 1.0f, mist = 0.65f;
    int streams = 270;
};

class FluidTool
{
public:
    FluidTool();
    // 三轴旋转单位为度，缩放为相对原尺寸的倍数，位置对应模型包围盒中心。
    bool AddModel(const std::filesystem::path& path, glm::vec3 position = glm::vec3(0),
                  glm::vec3 rotation = glm::vec3(0), glm::vec3 scale = glm::vec3(1),
                  const OpenSandbox::Render::DiffuseOverrides& overrides = {});
    void UpdatePanel();
    bool AddAnimation(size_t modelIndex, const std::filesystem::path& path);
    void ImportOBJ(const std::filesystem::path& path, glm::vec3 position = glm::vec3(0),
                   float size = 3.0f, float yawDegrees = 0.0f);
    void EndFrame() { driver.OnFrameCompleted(); }
    const auto& GetDrawStats() const { return driver.GetDrawStats(); }
    void Draw(int width, int height, int left);

    static constexpr float panel = 312;

private:
    void DrawMeshes(const glm::mat4& vp, const glm::vec3& eye, const OpenSandbox::Data::PipelineState& state);
    // 先初始化 GL 驱动，再创建着色器和顶点数组。
    OpenSandbox::Context::Driver driver{OpenSandbox::Settings::DriverSettings{}};
    OpenSandbox::Render::Environment environment;
    // 旧版 surfaceShader 同时绘制岩浆和气流，现改为独立着色器。
    OpenSandbox::Resources::ShaderProgram lavaShader, airShader, waterShader;
    OpenSandbox::Resources::ShaderProgram meshShader;
    OpenSandbox::Resources::ShaderProgram materialShader;
    OpenSandbox::Render::SceneDepth sceneDepth;
    OpenSandbox::Render::Mesh stones[5];
    // 原来每次加载都会覆盖单个模型，改为每个实例独立保存变换。
    // std::unique_ptr<OpenSandbox::Render::Mesh> imported;
    // glm::vec3 meshPosition{0};
    // float meshSize = 3, meshYaw = 0;
    struct Model
    {
        std::filesystem::path path;
        std::shared_ptr<OpenSandbox::Render::Mesh> mesh;
        glm::vec3 position, rotation, scale;
        OpenSandbox::Render::DiffuseOverrides overrides;
        char animationPath[1024]{};
    };
    std::vector<Model> models;
    std::string importError;
    OpenSandbox::Buffers::VertexArray vao;
    Water water;
    Lava lava;
    Air air;
    int grid = 224;
    const Surface defaults[3] = {
        // 旧水面预设保留，独立水面使用较低波幅和深浅水色。
        // {0.32f, 3.4f, 1.4f, 25, 0.55f, {0.01f, 0.15f, 0.29f}, {0.32f, 0.94f, 0.92f}},
        {0.24f, 3.6f, 0.8f, 25, 0.72f, {0.015f, 0.19f, 0.29f}, {0.28f, 0.83f, 0.75f}},
        {0.38f, 3.4f, 0.55f, 65, 0.8f, {0.125f, 0.105f, 0.115f}, {1, 0.31f, 0.025f}},
        {0.68f, 6.4f, 2.8f, 0, 0.58f, {0.16f, 0.53f, 0.82f}, {0.75f, 1, 0.98f}}
    };
    Surface surfaces[3] = {defaults[0], defaults[1], defaults[2]};
    int mode = 0;
    // 岩浆从斜上方观察冷壳，气流从侧面观察涡旋。切换时独立保留各自视角。
    struct View
    {
        float yaw, pitch, distance;
        glm::vec3 target{0.0f};
    };
    const View initialViews[3] = {{0.65f, 0.29f, 19}, {0.52f, 0.72f, 19}, {0.24f, 0.32f, 16}};
    View views[3] = {initialViews[0], initialViews[1], initialViews[2]};
    float times[3]{};
    bool paused = false, wire = false;

public:
    // 时间戳查询需要在 Driver 初始化之后创建。
    OpenSandbox::Render::StatsPanel stats;
};
