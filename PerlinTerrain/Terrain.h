#pragma once
#include <glm/glm.hpp>
#include <cstdint>
#include <map>

// 坐标均为世界方块坐标，Y 向上。地形逻辑不依赖 OpenGL 和 ImGui。
enum class BlockType : uint8_t { Air, Grass, Dirt, Rock, Sand, Snow, Water, Wood, Leaves };
enum class Biome { Natural, Forest, Desert, Snow };

struct Ecosystem
{
    int seed = 42, height = 24, sea = 6, octaves = 4;
    float scale = 31.f, trees = 0.024f;
    bool island = true;
    Biome biome = Biome::Natural;
};

class Terrain
{
public:
    static constexpr int Size = 16, MinY = -16, MaxY = 79;
    struct Chunk
    {
        BlockType cells[Size][Size][MaxY-MinY+1]{}; // [Z][X][Y-MinY]
        bool dirty = true;
    };

    Terrain();
    // 创建新世界会清除旧编辑。关闭 infinite 后，未创建的区域为空。
    void CreateEcosystem(Ecosystem settings, bool infinite = true);
    // 以原点为中心创建一块独立地图，或从指定的最小 X/Z 角开始覆盖局部区域。
    // flatness 取 0~1，0 为全平，1 为最大起伏。局部覆盖会清空地表以上的旧方块。
    bool CreateTerrain(int width, int depth, float flatness = 1.f);
    bool CreateTerrain(glm::ivec3 origin, int width, int depth, float flatness = 0.f,
                       BlockType surface = BlockType::Grass);
    // 三维坐标指定树干第一格，二维坐标自动落在地面上。
    bool CreateTree(glm::ivec3 base);
    bool CreateTree(int x, int z);
    // 返回最高非空气格（包括水和树），空列返回 MinY-1。
    int GetHeight(int x, int z);
    BlockType GetBlock(glm::ivec3 pos);
    bool SetBlock(glm::ivec3 pos, BlockType type);
    bool RemoveBlock(glm::ivec3 pos);

    const Ecosystem& Settings() const;
    bool Infinite() const;
    Chunk& GetChunk(int cx, int cz);
    bool HasChunk(int cx, int cz) const;
    bool ConsumeChanges(bool& reset);

private:
    static int ChunkIndex(int n);
    Ecosystem config;
    bool infinite = true, changed = true, resetAll = true;
    glm::vec2 offset{};
    std::map<std::pair<int,int>,Chunk> chunks;
    float Noise(int x, int z) const;
    void GenerateChunk(Chunk& chunk, int cx, int cz);
    void MarkChanged(int cx, int cz);
};
