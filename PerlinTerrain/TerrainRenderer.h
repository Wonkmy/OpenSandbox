#pragma once
#include "Terrain.h"
#include "raylib.h"
#include <vector>

struct TerrainRenderer
{
    static constexpr unsigned pageMiB=16;
    struct Block { glm::vec4 position,color; };
    struct ChunkDraw
    {
        size_t page=0;
        uint32_t first=0,count=0,capacity=0;
        float minY=0,maxY=0;
    };
    struct Command { uint32_t Count,InstanceCount,FirstIndex,BaseVertex,BaseInstance; };
    struct Page
    {
        unsigned instances=0,indirect=0,used=0,visible=0;
        bool changed=false;
        std::vector<Command> commands;
    };
    Terrain& terrain;
    Shader shader{},sky{};
    std::map<std::pair<int,int>,ChunkDraw> chunks;
    std::vector<Page> pages;
    std::vector<size_t> activePages;
    glm::mat4 lastVP{0.f};
    unsigned blockCount=0,visibleChunks=0,drawCalls=0;
    bool mdi=false;
    float ambient=1,sunlight=5,azimuth=40,elevation=33,clouds=.45f;
    Vector3 skyColor{.24f,.53f,.88f};

    bool Init();
    void Clear();
    void UploadChunk(int cx,int cz,Terrain::Chunk& data,ChunkDraw& chunk);
    void UpdateVisibleChunks(const glm::mat4& vp);
    void Draw(Mesh cube,Camera3D camera,float farPlane,float distance,Vector3 selected);
};
