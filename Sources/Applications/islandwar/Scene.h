#pragma once
#include "Terrain.h"
#include "Player.h"
#include <glm/vec3.hpp>
#include <OpenSandboxRender/Environment.h>
#include <OpenSandboxRender/StatsPanel.h>
#include <OpenSandboxRender/Mesh.h>
#include <OpenSandbox/Buffers/ShaderStorageBuffer.h>
#include <OpenSandbox/Data/DrawElementsIndirectCommand.h>
#include <deque>
#include <filesystem>
#include <initializer_list>
#include <map>
#include <vector>

class Scene
{
public:
    Scene();
    Terrain terrain;
    Player player;
    void UpdatePlayer(GLFWwindow* window, float delta);
    // 两个入口都只记录位置，绘制时共用一个网格。
    void BuildCube(const glm::vec3& position);
    void BuildCube(std::initializer_list<glm::vec3> positions);
    void Panel();
    void Draw(int width, int height, float delta);
    void EndFrame();
    const OpenSandbox::Context::Driver::DrawStats& GetDrawStats() const;

private:
    // Driver 负责初始化 OpenGL，声明顺序要在所有渲染资源之前。
    OpenSandbox::Context::Driver driver{OpenSandbox::Settings::DriverSettings{}};
    OpenSandbox::Render::Environment environment;
    // 所有区块共用同一份立方体顶点和索引。
    OpenSandbox::Resources::ShaderProgram terrainShader;
    OpenSandbox::Buffers::VertexArray blockArray;
    OpenSandbox::Buffers::VertexBuffer blockVertices;
    OpenSandbox::Buffers::IndexBuffer blockIndices;
    // 原 TerrainSettings 已移至 Terrain.h 的 Ecosystem。
    static constexpr size_t pageMiB = 16;
    bool showTerrain = true;
    bool firstPerson = true;
    uint32_t blockCount = 0;
    float yaw = 0.72f, pitch = 0.56f, zoom = 112.f;
    float moveSpeed = 25.f, viewRange = 90.f;
    glm::vec3 focus{0};
    struct Block { glm::vec4 position, color; };
    // 原 chunks 存方块数组，每帧移动后都要重建 visibleBlocks。
    // std::map<std::pair<int,int>, std::vector<Block>> chunks;
    // std::vector<Block> visibleBlocks;
    struct ChunkDraw
    {
        size_t page = 0;
        uint32_t first = 0, count = 0, capacity = 0;
        float minY = 0, maxY = 0;
    };
    // 每个 Chunk 独占一段实例数据。同页的可见区块合并为一次绘制。
    struct ChunkPage
    {
        OpenSandbox::Buffers::ShaderStorageBuffer instances;
        OpenSandbox::Buffers::Buffer indirect{OpenSandbox::Settings::EBufferType::DRAW_INDIRECT};
        uint32_t used = 0;
        std::vector<OpenSandbox::Data::DrawElementsIndirectCommand> commands;
        bool changed = false;
        uint32_t visible = 0;
    };
    std::map<std::pair<int,int>, ChunkDraw> chunks;
    std::deque<ChunkPage> pages;
    std::vector<size_t> activePages;
    uint32_t visibleChunks = 0;
    glm::mat4 lastVP{0.f};
    // 原 GenerateChunk 的生成逻辑移入 Terrain，场景只上传需要刷新的区块。
    void UploadChunk(int cx, int cz, Terrain::Chunk& data, ChunkDraw& chunk);
    void UpdateVisibleChunks(const glm::mat4& vp);
    void TerrainPanel();
    void DrawTerrain(int width, int height);
    OpenSandbox::Resources::ShaderProgram cubeShader, materialShader;
    OpenSandbox::Render::Mesh cube, model;
    std::vector<glm::vec3> cubePositions;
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
