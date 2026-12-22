#pragma once
#include <OpenSandboxRender/Environment.h>
#include <OpenSandboxRender/StatsPanel.h>
#include <OpenSandboxRender/Mesh.h>
#include <filesystem>

class Scene
{
public:
    Scene();
    void Panel();
    void Draw(int width, int height, float delta);
    void EndFrame() { driver.OnFrameCompleted(); }
    const auto& GetDrawStats() const { return driver.GetDrawStats(); }

private:
    // Driver 负责初始化 OpenGL，声明顺序要在所有渲染资源之前。
    OpenSandbox::Context::Driver driver{OpenSandbox::Settings::DriverSettings{}};
    OpenSandbox::Render::Environment environment;
    OpenSandbox::Resources::ShaderProgram cubeShader, materialShader;
    OpenSandbox::Render::Mesh cube, model;
    OpenSandbox::Resources::ShaderProgram shipShader;
    OpenSandbox::Render::Mesh ship;
    bool shipLoaded = false, showShip = false;
    float shipYaw = 58.f, shipSize = 2.f;
    void LoadShip();

    glm::vec3 cubeColor{0.05f, 0.48f, 0.85f};
    float rotation = 0, speed = 30, distance = 5;
    bool modelLoaded = false, showModel = false;
    void LoadModel();

public:
    // 时间戳查询需要在 Driver 初始化之后创建。
    OpenSandbox::Render::StatsPanel stats;
};
