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

