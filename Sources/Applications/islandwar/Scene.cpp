#include "Scene.h"
#include <OpenSandboxRender/Animation.h>
#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>
#include <iostream>

using namespace OpenSandbox;

static void BuildCube(Render::Mesh& cube)
{
    std::vector<Render::Vertex> vertices;
    std::vector<uint32_t> indices;

    // 每面独立四个顶点，让相邻面保持不同的法线和清晰的棱角。
    auto face = [&](glm::vec3 normal, glm::vec3 right, glm::vec3 up)
    {
        const auto i = static_cast<uint32_t>(vertices.size());
        vertices.push_back({(normal - right - up) * 0.5f, normal, {0, 0}});
        vertices.push_back({(normal + right - up) * 0.5f, normal, {1, 0}});
        vertices.push_back({(normal + right + up) * 0.5f, normal, {1, 1}});
        vertices.push_back({(normal - right + up) * 0.5f, normal, {0, 1}});
        indices.insert(indices.end(), {i, i+1, i+2, i, i+2, i+3});
    };
    const glm::vec3 x(-1, 0, 0), y(0, 1, 0), z(0, 0, 1);
    face( z,  x, y);
    face(-z, -x, y);
    face( x, -z, y);
    face(-x,  z, y);
    face( y,  x, -z);
    face(-y,  x,  z);
	cube.Upload(vertices, indices);// 将顶点和索引上传到 GPU
}

Scene::Scene()
{
    Render::LoadProgram(cubeShader, SHADER_DIR "Cube.vert", SHADER_DIR "Cube.frag");
    Render::LoadMaterialProgram(materialShader);
    environment.settings.azimuth = 40;
    BuildCube(cube);
    LoadShip();
    LoadModel();
}

void Scene::LoadShip()
{
    Render::LoadProgram(shipShader, SHADER_DIR "Ship.vert", SHADER_DIR "Ship.frag");
    try
    {
        // FBX 自带材质引用，贴图从模型旁的 Textures 目录自动加载。
        ship.LoadFBX(std::filesystem::path(ASSET_DIR) / "ship-pirate-medium.fbx");
        shipLoaded = ship.extent > 0;
        showShip = shipLoaded;
        if (!ship.warnings.empty())
        {
            std::cerr << ship.warnings << '\n';
        }
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
    }
}

void Scene::LoadModel()
{
    // 换自己的 FBX 或 OBJ 时，可省略第二个参数，自动读取材质贴图。
    const std::filesystem::path resources = RESOURCE_DIR;
    const auto file = resources / "Hero_01.fbx";
    if (!std::filesystem::exists(file))
    {
        return;
    }
    try
    {
        model.Load(file, {{"lambert4", "Hero_01_body.tga"}, {"chuizi1", "Hero_01_wq.tga"}});
        modelLoaded = model.extent > 0;
        if (!model.warnings.empty())
        {
            std::cerr << model.warnings << '\n';
        }

        // 优先演示外部动作，缺少动作文件时使用模型内置动画。
        if (auto* animation = model.GetAnimation())
        {
            const auto run = resources / "Hero_01@Run.fbx";
            const auto firstExternal = animation->Count();
            if (std::filesystem::exists(run) && animation->LoadExternal(run))
            {
                animation->Select(firstExternal);
            }
            if (animation->Count() > 0)
            {
                animation->Play();
            }
        }
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
    }
}

void Scene::Panel()
{
    ImGui::SetNextWindowSize({310, 0}, ImGuiCond_FirstUseEver);
    ImGui::Begin(APP_TITLE);
    ImGui::SliderFloat("视距", &distance, 2.5f, 10.0f);
    ImGui::SliderFloat("转速", &speed, -90, 90);
    ImGui::ColorEdit3("立方体", &cubeColor.x);
    if (shipLoaded)
    {
        ImGui::Checkbox("海盗船 FBX", &showShip);
        if (showShip)
        {
            if (!ship.warnings.empty())
            {
                ImGui::TextWrapped("%s", ship.warnings.c_str());
            }
            ImGui::SliderFloat("船头角度", &shipYaw, -180, 180, "%.0f");
            ImGui::SliderFloat("船体大小", &shipSize, 0.5f, 3.f);
        }
    }
    else
    {
        ImGui::TextDisabled("海盗船加载失败，请检查 Assets");
    }
    auto& sky = environment.settings;
    ImGui::Checkbox("天空盒", &sky.visible);
    ImGui::SliderFloat("环境光", &sky.ambient, 0, 3);
    ImGui::SliderFloat("阳光", &sky.sunlight, 0, 10);
    ImGui::SliderFloat("方位", &sky.azimuth, -180, 180);
    if (modelLoaded)
    {
        // 原“显示模型”专指带动画的角色。
        // ImGui::Checkbox("显示模型", &showModel);
        ImGui::Checkbox("显示角色", &showModel);
        auto* animation = model.GetAnimation();
        if (showModel && animation && animation->Count() > 0)
        {
            if (ImGui::Button(animation->Playing() ? "暂停" : "播放"))
            {
                if (animation->Playing())
                {
                    animation->Pause();
                }
                else
                {
                    animation->Play();
                }
            }
        }
    }
    else
    {
        ImGui::TextDisabled("未加载示例模型");
    }
    ImGui::End();
}

void Scene::Draw(int width, int height, float delta)
{
    using Stage = Render::StatsPanel;
    driver.SetViewport(0, 0, width, height);
	stats.Mark(Stage::Camera);// 记录相机计算耗时
    driver.Clear(true, true, false, glm::vec4(0.04f, 0.06f, 0.09f, 1));
    stats.Mark(Stage::Clear);
	auto state = driver.CreatePipelineState();// 创建一个新的渲染状态对象
	state.DepthTest = true;// 设置深度测试为启用
	state.Culling = false;// 设置剔除为禁用

	// 相机位置在 Y 轴上升高，Z 轴后退，始终看向原点。
    const glm::vec3 eye(0, distance * 0.32f, distance);
	const auto view = glm::lookAt(eye, glm::vec3(0), glm::vec3(0, 1, 0));// 看向原点，Y 轴为上方向
	const auto projection = glm::perspective(glm::radians(45.f), float(width) / height, 0.05f, 100.f);// 透视投影矩阵
	const auto vp = projection * view;// 先投影再视图，符合 OpenGL 的矩阵乘法顺序
	rotation += glm::radians(speed) * delta;// 旋转角度随时间累加
	stats.Mark(Stage::Camera);// 记录相机计算耗时

    // 显示模型时将立方体移至左侧。
    // 原双物体布局扩展为立方体、船、角色三列。
    const float spacing = showShip && showModel ? 1.85f : 1.1f;
	auto transform = glm::translate(glm::mat4(1), glm::vec3(showShip || showModel ? -spacing : 0.f, 0, 0));// 将立方体移至左侧，避免与船或角色重叠
	transform = glm::rotate(transform, rotation, glm::vec3(0, 1, 0));// 绕 Y 轴旋转
	cubeShader.Bind();// 绑定立方体着色器
	environment.Apply(cubeShader);// 将环境光和天空盒参数传入着色器
	cubeShader.SetUniform("vp", vp);// 将视图投影矩阵传入着色器
	cubeShader.SetUniform("model", transform);// 将模型矩阵传入着色器
	cubeShader.SetUniform("baseColor", cubeColor);// 将立方体颜色传入着色器
	cube.Draw(driver, state);// 绘制立方体
	cubeShader.Unbind();// 解绑立方体着色器
    if (showShip)
    {
        // 将船体中心移至局部原点，按最长边缩放后再旋转和摆放。
        auto world = glm::translate(glm::mat4(1), glm::vec3(showModel ? 0.f : 0.95f, 0, 0));
        world = glm::rotate(world, glm::radians(shipYaw), glm::vec3(0, 1, 0));
        world = glm::scale(world, glm::vec3(shipSize / ship.extent));
        world = glm::translate(world, -ship.center);
        shipShader.Bind();
        environment.Apply(shipShader);
        shipShader.SetUniform("vp", vp);
        shipShader.SetUniform("model", world);
        shipShader.SetUniform("eye", eye);
        // 传入 Shader，让 Mesh 按材质批次绑定贴图和颜色参数。
        ship.Draw(driver, state, &shipShader);
        shipShader.Unbind();
    }
	stats.Mark(Stage::Models);// 记录模型绘制耗时

    if (showModel)
    {
        model.UpdateAnimation(delta);
        stats.Mark(Stage::AnimationUpdate);
        // 先将模型居中，再按最长边统一尺寸，最后放到右侧。
        auto world = glm::translate(glm::mat4(1), glm::vec3(showShip ? spacing : 0.95f, 0, 0));
        world = glm::scale(world, glm::vec3(1.9f / model.extent));
        world = glm::translate(world, -model.center);
        materialShader.Bind();
        environment.Apply(materialShader);
        materialShader.SetUniform("vp", vp);
        materialShader.SetUniform("eye", eye);
        materialShader.SetUniform("model", world);
        model.Draw(driver, state, &materialShader);
        materialShader.Unbind();
        stats.Mark(Stage::Models);
    }
    environment.DrawSky(driver, view, projection);
    stats.Mark(Stage::Sky);
}
