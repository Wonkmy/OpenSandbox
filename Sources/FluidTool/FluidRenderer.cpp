#include <OpenSandboxRender/Mesh.h>
#include "FluidTool.h"
#include <OpenSandboxRender/Animation.h>
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <stdexcept>

using namespace OpenSandbox;

static const glm::vec4 stonesInfo[] = {
    {-2.6f, -0.14f, 1.3f, 0.88f}, {-1.5f, -0.10f, 1.8f, 0.43f},
    {-3.2f, -0.12f, 0.4f, 0.52f}, {2.2f, -0.09f, -1.2f, 0.67f},
    {2.95f, -0.13f, -0.55f, 0.36f}
};

// 保留原来的球面扰动，只在初始化时生成一次局部网格。
static void BuildRock(Render::Mesh& mesh, float seed)
{
    std::vector<Render::Vertex> vertices;
    std::vector<uint32_t> indices;
    const glm::vec3 radii(1.12f, 0.86f, 0.9f);
    for (uint32_t y = 0; y <= 24; ++y)
    {
        for (uint32_t x = 0; x <= 48; ++x)
        {
            glm::vec2 uv(x / 48.f, y / 24.f);
            float u = uv.x * 6.283185f, v = (uv.y - 0.5f) * 3.141593f;
            glm::vec3 n(cosf(u)*cosf(v), sinf(v), sinf(u)*cosf(v));
            float bump = 1.f + 0.065f*sinf(4*u+seed)*cosf(v)*cosf(5*v) + 0.04f*sinf(7*n.z+4*n.y);
            vertices.push_back({n * radii * bump, glm::normalize(n / radii), uv});
            if (x < 48 && y < 24)
            {
                uint32_t i = y * 49 + x;
                indices.insert(indices.end(), {i, i+49, i+1, i+1, i+49, i+50});
            }
        }
    }
    mesh.Upload(vertices, indices);
}

FluidTool::FluidTool()
{
    Render::LoadProgram(meshShader, FLUID_PATH "Mesh.vert", FLUID_PATH "Mesh.frag");
    Render::LoadMaterialProgram(materialShader);
    for (int i = 0; i < 5; ++i)
    {
        BuildRock(stones[i], stonesInfo[i].x);
    }
    // 原共享波面保留在 Surface.vert / Surface.frag 中供对照。
    // Render::LoadProgram(surfaceShader, FLUID_PATH "Surface.vert", FLUID_PATH "Surface.frag");
    Render::LoadProgram(lavaShader, FLUID_PATH "Lava.vert", FLUID_PATH "Lava.frag");
    Render::LoadProgram(airShader, FLUID_PATH "Air.vert", FLUID_PATH "Air.frag");
    Render::LoadProgram(waterShader, FLUID_PATH "Water.vert", FLUID_PATH "Water.frag");

    // 在这里逐行添加模型，参数依次为路径、位置、XYZ 旋转角度、XYZ 缩放倍数。
    /*const auto resources = (std::filesystem::path(FLUID_PATH) / "../../../Res").lexically_normal();
    AddModel(resources / "Hero_01.fbx", {2, 0.3f, 1}, {0, -45, 0}, {1, 1, 1}, {
        {"lambert4", "Hero_01_body.tga"},
        {"chuizi1", "Hero_01_wq.tga"}
    });*/

    // 外部动作路径可相对模型目录填写，索引从 0 开始。
    // AddAnimation(0, u8"Actions/Idle.fbx");
    // AddAnimation(0, u8"Actions/Run.fbx");

    // 保留旧版单模型配置，按最长边长度设置尺寸。
    const std::filesystem::path modelPath = u8"";
    if (!modelPath.empty())
    {
        // 参数依次为路径、包围盒中心位置、最长边长度、绕 Y 轴的角度。
        ImportOBJ(modelPath, glm::vec3(0.0f, 0.0f, 0.0f), 3.0f, 0.0f);
    }
}

void FluidTool::ImportOBJ(const std::filesystem::path& path, glm::vec3 position, float size, float yawDegrees)
{
    if (AddModel(path, position, {0, yawDegrees, 0}))
    {
        models.back().scale = glm::vec3(size / models.back().mesh->extent);
    }
}

bool FluidTool::AddModel(const std::filesystem::path& path, glm::vec3 position, glm::vec3 rotation,
                         glm::vec3 scale, const Render::DiffuseOverrides& overrides)
{
    mode = 0;
    try
    {
        // 重复放置同一文件时共享网格和材质，位置、角度和缩放仍独立。
        std::shared_ptr<Render::Mesh> mesh;
        for (const auto& item : models)
        {
            // 同模型使用不同贴图时不能复用已有材质。
            // 原来所有实例共享顶点缓冲。CPU 蒙皮会改写顶点，只复用静态模型。
            // if (item.path == path && item.overrides == overrides)
            if (item.path == path && item.overrides == overrides && !item.mesh->GetAnimation())
            {
                mesh = item.mesh;
                break;
            }
        }
        if (!mesh)
        {
            mesh = std::make_shared<Render::Mesh>();
            // 原 mesh->LoadOBJ(path) 改为按文件扩展名选择加载器。
            mesh->Load(path, overrides);
            if (!(mesh->extent > 0))
            {
                throw std::runtime_error("模型尺寸无效");
            }
        }
        /* 旧逻辑只保留最后一次加载的模型。
        imported = std::move(mesh);
        meshPosition = position;
        meshSize = size;
        meshYaw = yawDegrees;
        importError = imported->warnings;
        */
        models.push_back({path, mesh, position, rotation, scale, overrides});
        return true;
    }
    catch (const std::exception& error)
    {
        // 单个文件出错时保留其余模型，按文件名列出错误。
        auto name = path.filename().u8string();
        importError += std::string(name.begin(), name.end()) + " " + error.what() + "\n";
        return false;
    }
}

bool FluidTool::AddAnimation(size_t modelIndex, const std::filesystem::path& path)
{
    if (modelIndex >= models.size() || !models[modelIndex].mesh->GetAnimation())
    {
        importError += "目标模型不存在或没有可用的 FBX 骨架。\n";
        return false;
    }
    const auto& item = models[modelIndex];
    return item.mesh->GetAnimation()->LoadExternal(item.path.parent_path() / path);
}

void FluidTool::DrawMeshes(const glm::mat4& vp, const glm::vec3& eye, const Data::PipelineState& state)
{
    meshShader.Bind();
    environment.Apply(meshShader);
    meshShader.SetUniform("vp", vp);
    meshShader.SetUniform("eye", eye);
    if (water.rocks)
    {
        for (int i = 0; i < 5; ++i)
        {
            const auto& r = stonesInfo[i];
            auto model = glm::translate(glm::mat4(1), glm::vec3(r));
            meshShader.SetUniform("model", glm::scale(model, glm::vec3(r.w * water.rockSize)));
            stones[i].Draw(driver, state);
        }
    }
    for (const auto& item : models)
    {
        const auto& imported = item.mesh;
        // 零缩放会使法线矩阵不可逆。
        if (item.scale.x == 0 || item.scale.y == 0 || item.scale.z == 0)
        {
            continue;
        }
        /* 旧版只支持 Y 轴旋转和统一缩放。
        auto model = glm::translate(glm::mat4(1), meshPosition);
        model = glm::rotate(model, glm::radians(meshYaw), glm::vec3(0,1,0));
        model = glm::scale(model, glm::vec3(meshSize / imported->extent));
        */
        auto model = glm::translate(glm::mat4(1), item.position);
        auto angles = glm::radians(item.rotation);
        model = glm::rotate(model, angles.z, glm::vec3(0,0,1));
        model = glm::rotate(model, angles.y, glm::vec3(0,1,0));
        model = glm::rotate(model, angles.x, glm::vec3(1,0,0));
        model = glm::scale(model, item.scale);
        model = glm::translate(model, -imported->center);
        if (imported->HasMaterials())
        {
            materialShader.Bind();
            environment.Apply(materialShader);
            materialShader.SetUniform("vp", vp);
            materialShader.SetUniform("eye", eye);
            materialShader.SetUniform("model", model);
            imported->Draw(driver, state, &materialShader);
            materialShader.Unbind();
        }
        else
        {
            // 无材质库的模型保留原有岩石外观。
            meshShader.Bind();
            meshShader.SetUniform("model", model);
            imported->Draw(driver, state);
        }
    }
    meshShader.Unbind();
}

void FluidTool::Draw(int width, int height, int left)
{
    const Surface& s = surfaces[mode];
    const auto& [yaw, pitch, distance, target] = views[mode];
    const float time = times[mode];
    auto state = driver.CreatePipelineState();
    state.Culling = false;
    state.DepthTest = true;
    const int viewWidth = std::max(1, width - left);
    driver.SetViewport(left, 0, viewWidth, height);
    glm::vec4 background(0.045f, 0.063f, 0.095f, 1);
    if (mode == 1)
    {
        background = {0.065f, 0.032f, 0.04f, 1};
    }
    using Stage = Render::StatsPanel;
    stats.Mark(Stage::Camera);
    driver.Clear(true, true, false, background);
    stats.Mark(Stage::Clear);
    glm::vec3 eye = distance * glm::vec3(cosf(pitch)*sinf(yaw), sinf(pitch), cosf(pitch)*cosf(yaw));
    // 原来固定看向原点，平移后视点和观察中心同步移动。
    // glm::mat4 view = glm::lookAt(eye, glm::vec3(0), glm::vec3(0, 1, 0));
    eye += target;
    glm::mat4 view = glm::lookAt(eye, target, glm::vec3(0, 1, 0));
    constexpr float nearPlane = 0.05f, farPlane = 80.f;
    glm::mat4 projection = glm::perspective(glm::radians(45.f), float(viewWidth)/height, nearPlane, farPlane);
    stats.Mark(Stage::Camera);
    if (mode == 0)
    {
        // 只截取右侧视口，不把水面、天空和 UI 写进场景深度。
        DrawMeshes(projection * view, eye, state);
        stats.Mark(Stage::Models);
        sceneDepth.Capture(left, 0, viewWidth, height);
        sceneDepth.Texture().Bind(0);
        stats.Mark(Stage::Depth);
    }
    auto& shader = mode == 0 ? waterShader : (mode == 1 ? lavaShader : airShader);
    shader.Bind();
    shader.SetUniform("vp", projection * view);
    shader.SetUniform("eye", eye);
    shader.SetUniform("grid", grid);
    if (mode == 0)
    {
        // 云层跟随当前水面的流向与模拟时间，暂停时反射和天空同步静止。
        float angle = glm::radians(s.direction);
        environment.settings.cloudOffset = glm::vec2(cosf(angle), sinf(angle)) * (time * 0.016f);
        environment.Apply(shader);
        shader.SetUniform("environment", int(environment.settings.visible));
        shader.SetUniform("roughness", water.roughness);
        shader.SetUniform("steepness", water.steepness);
        shader.SetUniform("ripples", water.ripples);
        shader.SetUniform("scale", water.scale);
        shader.SetUniform("depth", water.depth);
        shader.SetUniform("absorption", water.absorption);
        shader.SetUniform("ior", water.refraction);
        shader.SetUniform("reflection", water.reflection);
        shader.SetUniform("caustics", water.caustics);
        shader.SetUniform("foam", water.foam);
        shader.SetUniform("threshold", water.threshold);
        shader.SetUniform("foamScale", water.foamScale);
        shader.SetUniform("shore", water.shore);
        shader.SetUniform("viewportLeft", left);
        shader.SetUniform("clipPlanes", glm::vec2(nearPlane, farPlane));
        shader.SetUniform("pixelFocal", 0.5f * height * projection[1][1]);
        /* 旧版水面依赖五个椭球，改用场景深度后不再传入石头信息。
        shader.SetUniform("rocks", int(water.rocks));
        shader.SetUniform("rockSize", water.rockSize);
        // xyz 为中心，w 为半径。石头网格、水下折射和岸边泡沫共用。
        shader.SetUniform("stone[0]", glm::vec4(-2.6f, -0.14f, 1.3f, 0.88f));
        shader.SetUniform("stone[1]", glm::vec4(-1.5f, -0.10f, 1.8f, 0.43f));
        shader.SetUniform("stone[2]", glm::vec4(-3.2f, -0.12f, 0.4f, 0.52f));
        shader.SetUniform("stone[3]", glm::vec4(2.2f, -0.09f, -1.2f, 0.67f));
        shader.SetUniform("stone[4]", glm::vec4(2.95f, -0.13f, -0.55f, 0.36f));
        shader.SetUniform("rockPass", 0);
        */
    }
    else if (mode == 1)
    {
        shader.SetUniform("cooling", lava.cooling);
        shader.SetUniform("fissure", lava.fissure);
        shader.SetUniform("heat", lava.heat);
        shader.SetUniform("shear", lava.shear);
        shader.SetUniform("sparkPass", 0);
        shader.SetUniform("cameraRight", glm::vec3(view[0][0], view[1][0], view[2][0]));
        shader.SetUniform("cameraUp", glm::vec3(view[0][1], view[1][1], view[2][1]));
    }
    else
    {
        shader.SetUniform("swirl", air.swirl);
        shader.SetUniform("spread", air.spread);
        shader.SetUniform("trail", air.trail);
        shader.SetUniform("widthScale", air.width);
        shader.SetUniform("mist", air.mist);
    }
    shader.SetUniform("time", time);
    shader.SetUniform("amplitude", s.height);
    shader.SetUniform("wavelength", s.length);
    shader.SetUniform("angle", glm::radians(s.direction));
    shader.SetUniform("detail", s.detail);
    shader.SetUniform("base", s.base);
    shader.SetUniform("crest", s.crest);
    state.RasterizationMode = wire ? Settings::ERasterizationMode::LINE : Settings::ERasterizationMode::FILL;
    if (mode == 2)
    {
        // 每条流线由 96 段组成，叠加散射亮度，交叠处不互相遮挡。
        state.Blending = true;
        state.BlendingDestFactor = Settings::EBlendingFactor::ONE;
        state.DepthWriting = false;
        driver.Draw(state, vao, Settings::EPrimitiveMode::TRIANGLES, 96 * 6, air.streams);
    }
    else
    {
        driver.Draw(state, vao, Settings::EPrimitiveMode::TRIANGLES, grid * grid * 6);
        if (mode == 1 && lava.sparks > 0 && !wire)
        {
            shader.SetUniform("sparkPass", 1);
            state.Blending = true;
            state.BlendingDestFactor = Settings::EBlendingFactor::ONE;
            state.DepthWriting = false;
            driver.Draw(state, vao, Settings::EPrimitiveMode::TRIANGLES, 6, lava.sparks);
        }
    }
    /* 石头已在水面之前通过通用 Mesh 绘制，原实例绘制保留备查。
    if (mode == 0 && water.rocks)
    {
        // 五块石头共用球面网格，深度测试保留露出水面的部分。
        shader.SetUniform("rockPass", 1);
        driver.Draw(state, vao, Settings::EPrimitiveMode::TRIANGLES, 48 * 24 * 6, 5);
    }
    */
    shader.Unbind();
    stats.Mark(Stage::Surface);
    if (mode == 0)
    {
        sceneDepth.Texture().Unbind(0);
        environment.DrawSky(driver, view, projection);
        stats.Mark(Stage::Sky);
    }
}
