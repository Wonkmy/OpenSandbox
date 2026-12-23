#include "Terrain.h"
#include <glm/gtc/noise.hpp>
#include <algorithm>
#include <cmath>
#include <climits>
#include <random>

using B = BlockType;
using glm::ivec3;
using glm::vec2;

void Terrain::CreateEcosystem(Ecosystem settings, bool endless)
{
    config = settings;
    config.trees = std::clamp(config.trees,0.f,0.1f);
    config.scale = std::max(1.f,config.scale);
    config.height = std::clamp(config.height,1,48);
    config.sea = std::clamp(config.sea,0,24);
    config.octaves = std::clamp(config.octaves,1,6);
    infinite = endless;
    std::mt19937 rng(config.seed);
    std::uniform_real_distribution<float> random(0.f,240.f);
    offset.x = random(rng);
    offset.y = random(rng);
    chunks.clear();
    changed = resetAll = true;
}

float Terrain::Noise(int x, int z) const
{
    const auto& t = config;
    vec2 p(x,z);
    float noise = 0, amplitude = 1;
    vec2 sample = p / t.scale + offset;
    for (int i = 0; i < t.octaves; ++i)
    {
        noise += glm::perlin(sample) * amplitude;
        sample *= 2.f;
        amplitude *= 0.5f;
    }
    float h = 0.46f + 0.51f * noise;
    if (t.island)
    {
        float coast = glm::perlin(p / 93.f + vec2(offset.y,offset.x));
        h -= 0.46f * glm::smoothstep(0.02f, 0.52f, coast);
    }
    return std::clamp(h,0.f,1.f);
}

static void FillColumn(B* column, int y, B surface)
{
    const int i = y - Terrain::MinY;
    std::fill_n(column,std::max(0,i-2),B::Rock);
    std::fill(column+std::max(0,i-2),column+i,B::Dirt);
    column[i] = surface;
}

// 自然树和手动种树复用同一个树形。
static const ivec3 tree[] = {
    {0,0,0},{0,1,0},
    {-1,2,-1},{0,2,-1},{1,2,-1},{-1,2,0},{0,2,0},{1,2,0},
    {-1,2,1},{0,2,1},{1,2,1},{0,3,0}
};

void Terrain::GenerateChunk(Chunk& chunk, int cx, int cz)
{
    const int x0 = cx*Size, z0 = cz*Size;
    // 多算一格边界树根，树冠可跨区块且不依赖区块生成顺序。
    for (int z=-1; z<=Size; ++z)
    {
        for (int x=-1; x<=Size; ++x)
        {
            // 最远区块的外侧一格超出整数坐标范围。
            if ((x0==INT_MIN && x<0) || (z0==INT_MIN && z<0) ||
                (x0>INT_MAX-Size && x==Size) || (z0>INT_MAX-Size && z==Size))
            {
                continue;
            }
            int wx=x0+x, wz=z0+z;
            bool inside = x>=0 && z>=0 && x<Size && z<Size;
            bool root = wx%3 == 0 && wz%3 == 0;
            if (!inside && !root)
            {
                continue;
            }
            int h = int(Noise(wx,wz)*config.height);
            int y = h-config.sea;
            B surface = B::Grass;
            if (config.biome == Biome::Snow || h >= config.height*0.82f)
            {
                surface = B::Snow;
            }
            else if (h >= config.height*0.69f)
            {
                surface = B::Rock;
            }
            if (config.biome == Biome::Desert || y <= 1)
            {
                surface = B::Sand;
            }
            if (inside)
            {
                auto* column = chunk.cells[z][x];
                // 原版只生成可见外壳。现在保留地下方块，挖开表面后可继续向下挖。
                int level = std::max(MinY,y);
                FillColumn(column,level,surface);
                for (int k=level+1; k<=0; ++k)
                {
                    column[k-MinY] = B::Water;
                }
            }
            if (!root || surface != B::Grass)
            {
                continue;
            }
            // 以世界坐标决定树木分布，两个区块对边界树的判断相同。
            uint32_t hash = uint32_t(config.seed) ^ (uint32_t(wx)*73856093u) ^ (uint32_t(wz)*19349663u);
            hash = (hash ^ (hash>>16))*0x7feb352du;
            float density = config.trees * (config.biome == Biome::Forest ? 3.f : 1.f);
            if ((hash>>8) >= density*9.f*16777216.f)
            {
                continue;
            }
            for (auto d : tree)
            {
                int a=x+d.x, b=z+d.z;
                if (a>=0 && a<Size && b>=0 && b<Size)
                {
                    auto& cell = chunk.cells[b][a][y+1+d.y-MinY];
                    if (cell == B::Air)
                    {
                        cell = d.y<2 ? B::Wood : B::Leaves;
                    }
                }
            }
        }
    }
}

bool Terrain::CreateTree(int x,int z)
{
    int y=GetHeight(x,z);
    B ground = GetBlock({x,y,z});
    if (ground==B::Air || ground==B::Water || ground==B::Leaves || ground==B::Wood)
    {
        return false;
    }
    return CreateTree({x,y+1,z});
}

bool Terrain::CreateTree(ivec3 base)
{
    if (base.y<MinY || base.y>MaxY-3 || base.x==INT_MIN || base.x==INT_MAX ||
        base.z==INT_MIN || base.z==INT_MAX)
    {
        return false;
    }
    // 先检查整棵树，避免覆盖已有建筑或只生成半棵树。
    for (auto d : tree)
    {
        if (GetBlock(base+d)!=B::Air)
        {
            return false;
        }
    }
    for (auto d : tree)
    {
        SetBlock(base+d,d.y<2 ? B::Wood : B::Leaves);
    }
    return true;
}

bool Terrain::CreateTerrain(int width,int depth,float flatness)
{
    if (width<=0 || depth<=0 || !(flatness>=0 && flatness<=1))
    {
        return false;
    }
    CreateEcosystem(config,false);
    B surface = config.biome == Biome::Desert ? B::Sand : B::Grass;
    if (config.biome == Biome::Snow)
    {
        surface = B::Snow;
    }
    return CreateTerrain({-width/2,0,-depth/2},width,depth,flatness,surface);
}

bool Terrain::CreateTerrain(ivec3 origin,int width,int depth,float flatness,B surface)
{
    if (width<=0 || depth<=0 || origin.y<MinY || origin.y>MaxY ||
        !(flatness>=0 && flatness<=1) || surface==B::Air ||
        origin.x==INT_MIN || origin.z==INT_MIN || origin.x>INT_MAX-width || origin.z>INT_MAX-depth)
    {
        return false;
    }
    for (int z=origin.z; z<origin.z+depth; ++z)
    {
        for (int x=origin.x; x<origin.x+width; ++x)
        {
            int cx=ChunkIndex(x), cz=ChunkIndex(z);
            // 0 为等高平地，1 为完整噪声起伏，矩形外的编辑保持原样。
            int rise = flatness==0 ? 0 : int(Noise(x,z)*config.height*flatness);
            auto* column = GetChunk(cx,cz).cells[z-cz*Size][x-cx*Size];
            int y = std::min(MaxY,origin.y+rise);
            FillColumn(column,y,surface);
            std::fill(column+(y-MinY+1),column+(MaxY-MinY+1),B::Air);
        }
    }
    for (int z=ChunkIndex(origin.z-1); z<=ChunkIndex(origin.z+depth); ++z)
    {
        for (int x=ChunkIndex(origin.x-1); x<=ChunkIndex(origin.x+width); ++x)
        {
            MarkChanged(x,z);
        }
    }
    return true;
}

/* 旧版仅从高度图生成显示外壳，无法查询和挖掘地下方块。保留原逻辑供对照。
int Scene::TerrainHeight(vec2 p) const
{
    const auto& t = terrain;
    vec2 offset = noiseOffset;
    float noise = 0, amplitude = 1;
    vec2 sample = p / t.scale + offset;
    for (int i = 0; i < t.octaves; ++i)
    {
        noise += glm::perlin(sample) * amplitude;
        sample *= 2.f;
        amplitude *= 0.5f;
    }
    float h = 0.46f + 0.51f * noise;
    if (t.island)
    {
        // 原单岛按到原点距离衰减，改为低频噪声分布的连续群岛。
        // h -= 0.79f * glm::smoothstep(0.42f, 1.04f, glm::length(p) * 2.f / size);
        float coast = glm::perlin(p / 93.f + vec2(offset.y,offset.x));
        h -= 0.46f * glm::smoothstep(0.02f, 0.52f, coast);
    }
    return int(std::clamp(h, 0.f, 1.f)*t.height);
}

void Scene::GenerateChunk(int cx, int cz, Chunk& chunk)
{
    std::vector<Block> blocks;
    chunk.minY = float(terrain.height);
    const auto& t = terrain;
    // 每侧多采样一格，跨区块也能正确判断台阶侧壁。
    constexpr int size = chunkSize + 2;
    const int startX = cx * chunkSize - 1, startZ = cz * chunkSize - 1;
    std::mt19937 rng(t.seed);
    std::uniform_real_distribution<float> random(0.f, 1.f);
    std::vector<int> heights(size * size);

    // 先算整张高度图。叠加频率递增、振幅递减的 Perlin 噪声。
    for (int z = 0; z < size; ++z)
    {
        for (int x = 0; x < size; ++x)
        {
            vec2 p(startX+x, startZ+z);
            heights[z*size+x] = TerrainHeight(p);
        }
    }

    // 植被随机序列取决于种子和区块坐标，与探索顺序无关。
    rng.seed(uint32_t(t.seed) ^ (uint32_t(cx)*73856093u) ^ (uint32_t(cz)*19349663u));
    blocks.reserve(chunkSize*chunkSize*2);
    auto add = [&](vec3 pos, vec3 color)
    {
        chunk.minY = std::min(chunk.minY,pos.y);
        chunk.maxY = std::max(chunk.maxY,pos.y);
        blocks.push_back({glm::vec4(pos,1), glm::vec4(color,1)});
    };
    auto top = [&](int x, int z)
    {
        return std::max(t.sea, heights[z*size+x]);
    };
    for (int z = 1; z <= chunkSize; ++z)
    {
        for (int x = 1; x <= chunkSize; ++x)
        {
            int h = heights[z*size+x], y = top(x,z);
            int bottom = std::min({y, top(x-1,z)+1, top(x+1,z)+1, top(x,z-1)+1, top(x,z+1)+1});
            vec3 p(startX+x, y-t.sea, startZ+z);
            const vec3 rock(0.28f,0.27f,0.25f), dirt(0.34f,0.17f,0.074f);
            vec3 color(0.21f,0.52f,0.075f);
            bool grass = false;
            if (h < t.sea)
            {
                color = glm::mix(vec3(0.045f,0.65f,0.69f),vec3(0.012f,0.18f,0.42f),
                                 std::min(1.f,(t.sea-h-1)*0.22f));
            }
            else if (h <= t.sea+1)
            {
                color = vec3(0.91f,0.72f,0.37f);
            }
            else if (h >= t.height*0.82f)
            {
                color = vec3(0.9f,0.96f,1.f);
            }
            else if (h >= t.height*0.69f)
            {
                color = rock;
            }
            else
            {
                grass = true;
                color = glm::mix(color,vec3(0.36f,0.64f,0.12f),float(h)/t.height);
            }
            add(p,color);
            for (int layer = y-1; layer >= bottom; --layer)
            {
                vec3 side = layer < h-2 ? rock : dirt;
                add(p-vec3(0,y-layer,0), layer > h ? color : side);
            }

            // 只在草地放树，间隔采样避免相邻树冠重叠。
            if (grass && (startX+x)%3 == 0 && (startZ+z)%3 == 0 && random(rng) < t.trees*9.f)
            {
                add(p+vec3(0,1,0),dirt);
                add(p+vec3(0,2,0),dirt);
                const vec3 leaves(0.033f,0.28f+random(rng)*0.12f,0.093f);
                for (int dx=-1; dx<=1; ++dx)
                {
                    for (int dz=-1; dz<=1; ++dz)
                    {
                        add(p+vec3(dx,3,dz),leaves);
                    }
                }
                add(p+vec3(0,4,0),leaves*1.25f);
            }
        }
    }
}
*/
