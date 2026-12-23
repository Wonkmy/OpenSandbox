#include "Scene.h"
#include <OpenSandboxRender/Animation.h>
#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <algorithm>
#include <cmath>
#include <iostream>

using namespace OpenSandbox;

// 所有立方体共用同一份顶点和索引，只上传一次。
static void BuildCubeMesh(Render::Mesh& cube, Buffers::VertexArray& array, Buffers::VertexBuffer& buffer,
                          Buffers::IndexBuffer& indexBuffer)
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
    //旧版展开 36 个顶点，新版间接绘制复用 24 个顶点和 36 个索引。
    
	buffer.Allocate(vertices.size() * sizeof(Render::Vertex));// 为顶点缓冲区分配内存
	buffer.Upload(vertices.data());// 将顶点数据上传到 GPU
	indexBuffer.Allocate(indices.size() * sizeof(uint32_t));// 为索引缓冲区分配内存
	indexBuffer.Upload(indices.data());// 将索引数据上传到 GPU
	// 顶点属性布局：位置 3 个 float，法线 3 个 float，纹理坐标 2 个 float
    const Data::VertexAttribute layout[] = {
        {Settings::EDataType::FLOAT, 3}, {Settings::EDataType::FLOAT, 3}, {Settings::EDataType::FLOAT, 2}
    };
	array.SetLayout(layout, buffer, indexBuffer);// 设置顶点数组对象的布局，绑定顶点缓冲区和索引缓冲区
}

void Scene::BuildCube(const glm::vec3& position)
{
    cubePositions.push_back(position);
}

void Scene::BuildCube(std::initializer_list<glm::vec3> positions)
{
    cubePositions.insert(cubePositions.end(), positions.begin(), positions.end());
}

Scene::Scene()
{
    Render::LoadProgram(cubeShader, SHADER_DIR "Cube.vert", SHADER_DIR "Cube.frag");
    Render::LoadMaterialProgram(materialShader);
    environment.settings.azimuth = 40;
    // 原 BuildCube(cube) 只创建网格，现在单独指定各立方体的世界坐标。
    // BuildCubeMesh(cube); // 同时初始化实例化使用的方块顶点
    BuildCubeMesh(cube, blockArray, blockVertices, blockIndices);
    Render::LoadProgram(terrainShader, SHADER_DIR "Terrain.vert", SHADER_DIR "Terrain.frag");
    // 原 GenerateTerrain() 一次生成整张地图，现在根据相机视野按需生成。
    player.Spawn(terrain);
    // 旧版初始化示例。现在由 Player::Interact 在游戏中调用这些接口。
    // Ecosystem forest;
    // forest.biome = Biome::Forest;
    // terrain.CreateEcosystem(forest);
    // terrain.CreateTerrain(64, 48, 0.3f);           // 可选，改为独立有限地图
    // terrain.CreateTerrain({-8, 4, -8}, 16, 16, 0.f);
    // terrain.CreateTree(0, 0);
    // terrain.SetBlock({3, 5, 0}, BlockType::Rock);
    // terrain.RemoveBlock({3, 5, 0});
    //BuildCube(glm::vec3(-1.5f, 0.f, 0.f));
    // 批量添加两个立方体，坐标为各自的中心点。
    BuildCube({{-1.5f, 1.25f, 0.f}, {-1.5f, -1.25f, 0.f}});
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

void Scene::UpdatePlayer(GLFWwindow* window, float delta)
{
    if (!glfwGetWindowAttrib(window,GLFW_FOCUSED))
    {
        if (player.Captured())
        {
            player.Capture(window,false);
        }
        return;
    }
    if (showTerrain && ImGui::IsKeyPressed(ImGuiKey_F4,false))
    {
        firstPerson = !firstPerson;
        focus = player.Eye();
        focus.y = 0;
        player.Capture(window,firstPerson);
        return;
    }
    if (!showTerrain || !firstPerson)
    {
        return;
    }
    if (ImGui::IsKeyPressed(ImGuiKey_Escape,false))
    {
        player.Capture(window,!player.Captured());
        return;
    }
    player.Update(window,terrain,delta);
}

// 只显示准星和操作提示，所有编辑由 Player 在世界中执行。
static void DrawPlayerHUD(const Player& player)
{
    auto* draw = ImGui::GetForegroundDrawList();
    const auto size = ImGui::GetIO().DisplaySize;
    float x = size.x*0.5f, y = size.y*0.5f;
    for (int pass=0; pass<2; ++pass)
    {
        auto color = pass ? IM_COL32_WHITE : IM_COL32_BLACK;
        float thickness = pass ? 2.f : 4.f;
        draw->AddLine({x-7,y},{x+7,y},color,thickness);
        draw->AddLine({x,y-7},{x,y+7},color,thickness);
    }
    const char* labels[] = {"1 草地","2 岩石","3 泥土","4 沙子","5 木头"};
    for (int i=0; i<IM_ARRAYSIZE(labels); ++i)
    {
        float left = x-200+i*80;
        bool active = player.Selected()==i;
        draw->AddRectFilled({left,size.y-76},{left+76,size.y-40},
            active ? IM_COL32(255,220,135,245) : IM_COL32(18,26,34,205),5);
        draw->AddText({left+12,size.y-67},active ? IM_COL32_BLACK : IM_COL32_WHITE,labels[i]);
    }
    const char* hint = "左键挖掘   右键放置   T 种树   F 整平   G 起伏   F4 俯瞰   Esc 释放鼠标";
    float left = x-ImGui::CalcTextSize(hint).x*0.5f;
    draw->AddRectFilled({left-10,size.y-34},{size.x-left+10,size.y-6},IM_COL32(18,26,34,195),5);
    draw->AddText({left,size.y-29},IM_COL32_WHITE,hint);
}

void Scene::TerrainPanel()
{
    using glm::vec3;
    // 原 auto t = terrain.Settings() 由玩家在游戏内直接操作取代。
    // 手动输入也限制范围，避免地图过大或噪声采样除零。
    constexpr auto limit = ImGuiSliderFlags_AlwaysClamp;
    // 原地图边长改为相机目标点以外的可视距离。
    ImGui::SliderFloat("视野距离",&viewRange,32,160,"%.0f",limit);
    if (firstPerson)
    {
        ImGui::TextUnformatted("Esc 回到游戏    F4 俯瞰");
        ImGui::TextDisabled("Ctrl+F8 平地 / Ctrl+F9 森林");
        ImGui::TextDisabled("两种重建都会清空世界编辑");
        return;
    }
    ImGui::TextUnformatted("F4 返回第一人称");
    ImGui::SliderFloat("移动速度",&moveSpeed,5,80,"%.0f",limit);
    /* 旧版面板编辑入口已停用，保留代码供对照。实际编辑从玩家准星触发。
    ImGui::TextDisabled("修改生态参数将重建无限地图");
    int biome = static_cast<int>(t.biome);
    const char* biomes[] = {"自然", "森林", "沙漠", "雪地"};
    bool changed = ImGui::Combo("生态", &biome, biomes, IM_ARRAYSIZE(biomes));
    t.biome = static_cast<Biome>(biome);
    changed |= ImGui::SliderInt("种子",&t.seed,0,9999,"%d",limit);
    if (ImGui::Button("换个种子"))
    {
        t.seed = (t.seed+1)%10000;
        changed = true;
    }
    ImGui::SameLine();
    changed |= ImGui::Checkbox("群岛",&t.island);
    changed |= ImGui::SliderFloat("山体宽度",&t.scale,6,80,"%.1f",limit);
    changed |= ImGui::SliderInt("山高",&t.height,4,48,"%d",limit);
    changed |= ImGui::SliderInt("噪声层数",&t.octaves,1,6,"%d",limit);
    changed |= ImGui::SliderInt("海平面",&t.sea,0,24,"%d",limit);
    changed |= ImGui::SliderFloat("树木密度",&t.trees,0,0.1f,"%.3f",limit);
    if (ImGui::Button("重置地形"))
    {
        t = {};
        changed = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("重置视角"))
    {
        yaw = 0.72f;
        pitch = 0.56f;
        zoom = 112.f;
        focus = vec3(0);
    }
    if (changed)
    {
        // 只有世界参数改变才重建，移动、旋转、缩放都保留原区块。
        terrain.CreateEcosystem(t);
    }
    if (ImGui::CollapsingHeader("地形编辑"))
    {
        static int size[] = {32,32};
        static int pos[] = {0,4,0};
        static float flatness = 0.f;
        static const char* result = "";
        ImGui::SliderInt2("宽 / 深", size, 1, 256, "%d", limit);
        ImGui::SliderFloat("平坦度", &flatness, 0.f, 1.f, "%.2f", limit);
        ImGui::TextDisabled("0 为平地，新建地图会清空旧世界");
        if (ImGui::Button("新建有限地图"))
        {
            terrain.CreateTerrain(size[0],size[1],flatness);
            focus = vec3(0);
            result = "已重建";
        }
        ImGui::InputInt3("起点 XYZ",pos);
        if (ImGui::Button("取视点地表"))
        {
            pos[0] = int(std::round(focus.x));
            pos[2] = int(std::round(focus.z));
            pos[1] = std::max(Terrain::MinY,terrain.GetHeight(pos[0],pos[2]));
        }
        glm::ivec3 point(pos[0],pos[1],pos[2]);
        ImGui::SameLine();
        if (ImGui::Button("覆盖区域"))
        {
            result = terrain.CreateTerrain(point,size[0],size[1],flatness) ? "已覆盖" : "坐标无效";
        }
        if (ImGui::Button("种树 XZ"))
        {
            result = terrain.CreateTree(point.x,point.z) ? "已种树" : "无地面或空间不足";
        }
        ImGui::SameLine();
        if (ImGui::Button("放石块"))
        {
            result = terrain.SetBlock(point,BlockType::Rock) ? "已放置" : "无变化";
        }
        ImGui::SameLine();
        if (ImGui::Button("挖方块"))
        {
            result = terrain.RemoveBlock(point) ? "已移除" : "无变化";
        }
        ImGui::TextDisabled("%s",result);
    }
    */
    ImGui::Text("可见区块 %u / %zu",visibleChunks,chunks.size());
    ImGui::Text("提交方块 %u    绘制 %zu 次",blockCount,activePages.size());
    ImGui::Text("实例缓冲 %zu MiB",pages.size()*pageMiB);
    ImGui::TextDisabled("WASD 平移    X %.0f  Z %.0f",focus.x,focus.z);
    ImGui::TextDisabled("左键旋转  右键平移  滚轮缩放");
    ImGui::SliderFloat("环境光",&environment.settings.ambient,0,3);
    ImGui::SliderFloat("阳光",&environment.settings.sunlight,0,10);
    ImGui::SliderFloat("方位",&environment.settings.azimuth,-180,180);

    const auto& io = ImGui::GetIO();
    if (!io.WantCaptureMouse)
    {
        if (ImGui::IsMouseDown(0))
        {
            yaw -= io.MouseDelta.x * 0.008f;
            pitch = std::clamp(pitch+io.MouseDelta.y*0.008f,0.12f,1.55f);
        }
        zoom = std::clamp(zoom*powf(0.87f,io.MouseWheel),8.f,220.f);
        if (ImGui::IsMouseDown(1))
        {
            vec3 right(cosf(yaw),0,-sinf(yaw)), back(sinf(yaw),0,cosf(yaw));
            focus += (back*(-io.MouseDelta.y) - right*io.MouseDelta.x) * (zoom/io.DisplaySize.y);
        }
    }
    if (!io.WantCaptureKeyboard)
    {
        const vec3 right(cosf(yaw),0,-sinf(yaw)), forward(-sinf(yaw),0,-cosf(yaw));
        auto key = [](ImGuiKey k){ return ImGui::IsKeyDown(k) ? 1.f : 0.f; };
        vec3 move = forward*(key(ImGuiKey_W)-key(ImGuiKey_S)) + right*(key(ImGuiKey_D)-key(ImGuiKey_A));
        if (glm::dot(move,move)>0)
        {
            focus += glm::normalize(move)*moveSpeed*std::min(io.DeltaTime,0.1f);
        }
    }
}

void Scene::Panel()
{
    if (player.Captured())
    {
        DrawPlayerHUD(player);
        return;
    }
    ImGui::SetNextWindowSize({310, 0}, ImGuiCond_FirstUseEver);
    ImGui::Begin(APP_TITLE);
    ImGui::Checkbox("Perlin 方块地形", &showTerrain);
    if (showTerrain)
    {
        TerrainPanel();
        ImGui::End();
        return;
    }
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
    if (showTerrain)
    {
        DrawTerrain(width, height);
        return;
    }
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

    // 船和角色沿用原布局，立方体由传入的世界坐标定位。
    const float spacing = showShip && showModel ? 1.85f : 1.1f;
    // auto transform = glm::translate(glm::mat4(1), glm::vec3(showShip || showModel ? -spacing : 0.f, 0, 0));
	cubeShader.Bind();// 绑定立方体着色器
	environment.Apply(cubeShader);// 将环境光和天空盒参数传入着色器
	cubeShader.SetUniform("vp", vp);// 将视图投影矩阵传入着色器
	cubeShader.SetUniform("baseColor", cubeColor);// 将立方体颜色传入着色器
    for (const auto& position : cubePositions)
    {
        // 每个立方体绕自己的中心旋转。
        auto transform = glm::translate(glm::mat4(1), position);
        transform = glm::rotate(transform, rotation, glm::vec3(0, 1, 0));
        cubeShader.SetUniform("model", transform);
        cube.Draw(driver, state);
    }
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

void Scene::EndFrame()
{
    driver.OnFrameCompleted();
}

const OpenSandbox::Context::Driver::DrawStats& Scene::GetDrawStats() const
{
    return driver.GetDrawStats();
}
