#include "Terrain.h"

using B = BlockType;
using glm::ivec3;

// C++ 负数除法向零截断，世界坐标需要向下取整。
int Terrain::ChunkIndex(int n)
{
    return n / Terrain::Size - (n % Terrain::Size < 0);
}

Terrain::Terrain()
{
    CreateEcosystem({});
}

const Ecosystem& Terrain::Settings() const { return config; }
bool Terrain::Infinite() const { return infinite; }

bool Terrain::HasChunk(int cx,int cz) const
{
    return chunks.contains({cx,cz});
}

Terrain::Chunk& Terrain::GetChunk(int cx,int cz)
{
    auto [it,created] = chunks.try_emplace(std::make_pair(cx,cz));
    if (created && infinite)
    {
        GenerateChunk(it->second,cx,cz);
    }
    return it->second;
}

void Terrain::MarkChanged(int cx,int cz)
{
    changed = true;
    auto it = chunks.find({cx,cz});
    if (it != chunks.end())
    {
        it->second.dirty = true;
    }
}

bool Terrain::ConsumeChanges(bool& reset)
{
    reset = resetAll;
    bool result = changed;
    changed = resetAll = false;
    return result;
}

B Terrain::GetBlock(ivec3 p)
{
    int cx=ChunkIndex(p.x), cz=ChunkIndex(p.z);
    if (p.y<MinY || p.y>MaxY || (!infinite && !HasChunk(cx,cz)))
    {
        return B::Air;
    }
    return GetChunk(cx,cz).cells[p.z-cz*Size][p.x-cx*Size][p.y-MinY];
}

int Terrain::GetHeight(int x,int z)
{
    int cx=ChunkIndex(x), cz=ChunkIndex(z);
    if (!infinite && !HasChunk(cx,cz))
    {
        return MinY-1;
    }
    auto* column=GetChunk(cx,cz).cells[z-cz*Size][x-cx*Size];
    for (int y=MaxY; y>=MinY; --y)
    {
        if (column[y-MinY]!=B::Air)
        {
            return y;
        }
    }
    return MinY-1;
}

bool Terrain::SetBlock(ivec3 p,B type)
{
    if (p.y<MinY || p.y>MaxY || GetBlock(p)==type)
    {
        return false;
    }
    int cx=ChunkIndex(p.x), cz=ChunkIndex(p.z);
    int x=p.x-cx*Size, z=p.z-cz*Size;
    GetChunk(cx,cz).cells[z][x][p.y-MinY]=type;
    MarkChanged(cx,cz);
    // 边界增删还会改变相邻区块的可见面。
    if (x==0 || x==Size-1)
    {
        MarkChanged(cx+(x==0 ? -1 : 1),cz);
    }
    if (z==0 || z==Size-1)
    {
        MarkChanged(cx,cz+(z==0 ? -1 : 1));
    }
    return true;
}

bool Terrain::RemoveBlock(ivec3 p)
{
    return SetBlock(p,B::Air);
}
