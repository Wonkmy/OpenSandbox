#include "TerrainRenderer.h"
#include "SceneShader.h"
#include "external/glad.h"
#include <algorithm>
#include <cstring>
#include <cmath>

bool TerrainRenderer::Init()
{
    shader=Program("Terrain");
    sky=Program("Sky");
    mdi=GLAD_GL_VERSION_4_3 && glMultiDrawElementsIndirect;
    return shader.id && sky.id && shader.id!=rlGetShaderIdDefault() && sky.id!=rlGetShaderIdDefault();
}

void TerrainRenderer::Clear()
{
    for (auto& page:pages)
    {
        glDeleteBuffers(1,&page.instances);
        glDeleteBuffers(1,&page.indirect);
    }
    chunks.clear();
    pages.clear();
    activePages.clear();
}

using glm::vec2;
using glm::vec3;
using B = BlockType;
static constexpr int chunkSize = Terrain::Size;

static vec3 BlockColor(B type, int y, const Ecosystem& settings, const B* column)
{
    switch (type)
    {
    case B::Grass:
        return glm::mix(vec3(0.21f,0.52f,0.075f),vec3(0.36f,0.64f,0.12f),
                        std::clamp(float(y+settings.sea)/settings.height,0.f,1.f));
    case B::Sand: return {0.91f,0.72f,0.37f};
    case B::Snow: return {0.9f,0.96f,1.f};
    case B::Rock: return {0.28f,0.27f,0.25f};
    case B::Leaves: return {0.033f,0.36f,0.093f};
    case B::Water:
    {
        int depth = 0;
        while (depth<5 && y-depth>Terrain::MinY && column[y-depth-1-Terrain::MinY]==B::Water)
        {
            ++depth;
        }
        return glm::mix(vec3(0.045f,0.65f,0.69f),vec3(0.012f,0.18f,0.42f),std::min(1.f,depth*0.22f));
    }
    default: return {0.34f,0.17f,0.074f};
    }
}

void TerrainRenderer::UploadChunk(int cx, int cz, Terrain::Chunk& data, ChunkDraw& chunk)
{
    // 只在刷新时读取四邻，有限地图之外按空气处理。
    auto neighbor = [&](int x,int z) -> const Terrain::Chunk&
    {
        static const Terrain::Chunk empty{};
        if (!terrain.Infinite() && !terrain.HasChunk(x,z))
        {
            return empty;
        }
        return terrain.GetChunk(x,z);
    };
    const auto& left = neighbor(cx-1,cz);
    const auto& right = neighbor(cx+1,cz);
    const auto& back = neighbor(cx,cz-1);
    const auto& front = neighbor(cx,cz+1);
    constexpr int last = chunkSize-1;
    constexpr int top = Terrain::MaxY-Terrain::MinY;
    std::vector<Block> blocks;
    blocks.reserve(std::max(512u,chunk.count));
    chunk.minY = Terrain::MaxY;
    chunk.maxY = Terrain::MinY;
    for (int z=0; z<chunkSize; ++z)
    {
        for (int x=0; x<chunkSize; ++x)
        {
            const auto& cells = data.cells;
            const B* column = cells[z][x];
            const B* west = x==0 ? left.cells[z][last] : cells[z][x-1];
            const B* east = x==last ? right.cells[z][0] : cells[z][x+1];
            const B* north = z==0 ? back.cells[last][x] : cells[z-1][x];
            const B* south = z==last ? front.cells[0][x] : cells[z+1][x];
            for (int k=0; k<=top; ++k)
            {
                // 地底封闭，内部方块留在 CPU，不占用 GPU 实例。
                if (column[k]==B::Air || (k<top && column[k+1]!=B::Air && (k==0 || column[k-1]!=B::Air)
                    && west[k]!=B::Air && east[k]!=B::Air && north[k]!=B::Air && south[k]!=B::Air))
                {
                    continue;
                }
                int y = k+Terrain::MinY;
                vec3 pos(cx*chunkSize+x,y,cz*chunkSize+z);
                vec3 color = BlockColor(column[k],y,terrain.Settings(),column);
                chunk.minY = std::min(chunk.minY,pos.y);
                chunk.maxY = std::max(chunk.maxY,pos.y);
                blocks.push_back({glm::vec4(pos,1),glm::vec4(color,1)});
            }
        }
    }

    data.dirty = false;
    chunk.count = static_cast<uint32_t>(blocks.size());
    if (chunk.count == 0)
    {
        return;
    }
    // 原版每次追加 page.used += chunk.count。编辑时优先复用原区间，扩容留出余量。
    if (chunk.count > chunk.capacity)
    {
        chunk.capacity = chunk.count + std::max(32u,chunk.count/4);
        constexpr uint32_t capacity = pageMiB * 1024 * 1024 / sizeof(Block);
        if (pages.empty() || pages.back().used + chunk.capacity > capacity)
        {
            pages.emplace_back();
            auto& page=pages.back();
            glGenBuffers(1,&page.instances);
            glBindBuffer(GL_ARRAY_BUFFER,page.instances);
            glBufferData(GL_ARRAY_BUFFER,capacity*sizeof(Block),nullptr,GL_DYNAMIC_DRAW);
            if (mdi) { glGenBuffers(1,&page.indirect); }
        }
        chunk.page = pages.size()-1;
        chunk.first = pages.back().used;
        pages.back().used += chunk.capacity;
    }
    glBindBuffer(GL_ARRAY_BUFFER,pages[chunk.page].instances);
    glBufferSubData(GL_ARRAY_BUFFER,chunk.first*sizeof(Block),blocks.size()*sizeof(Block),blocks.data());
    glBindBuffer(GL_ARRAY_BUFFER,0);
}

void TerrainRenderer::UpdateVisibleChunks(const glm::mat4& vp)
{
    bool reset = false;
    bool edited = terrain.ConsumeChanges(reset);
    if (reset)
    {
        Clear();
    }
    // 即使相机不动，编辑后也要刷新可见区块。
    if (!edited && vp == lastVP)
    {
        return;
    }
    lastVP = vp;
    // 仅重置上一帧可见的页，历史区块和 GPU 实例均保留。
    for (auto id : activePages)
    {
        pages[id].visible = 0;
    }
    activePages.clear();
    blockCount = 0;
    visibleChunks = 0;

    // 从裁剪空间的八个角取得候选区块范围，不遍历历史缓存。
    auto inverse = glm::inverse(vp);
    vec2 low(1e30f), high(-1e30f);
    for (int i = 0; i < 8; ++i)
    {
        auto corner = inverse * glm::vec4((i&1)?1:-1,(i&2)?1:-1,(i&4)?1:-1,1);
        vec2 p = vec2(corner.x,corner.z)/corner.w;
        low = glm::min(low,p);
        high = glm::max(high,p);
    }
    // 用六个视锥平面裁剪区块，跨过视野边缘的区块整体保留。
    auto row = glm::transpose(vp);
    const glm::vec4 planes[] = {row[3]+row[0],row[3]-row[0],row[3]+row[1],
                                row[3]-row[1],row[3]+row[2],row[3]-row[2]};
    auto inView = [&](float x,float y,float z,float radius,float halfHeight)
    {
        for (const auto& p : planes)
        {
            float extent = (fabsf(p.x)+fabsf(p.z))*radius + fabsf(p.y)*halfHeight;
            if (p.x*x+p.y*y+p.z*z+p.w < -extent)
            {
                return false;
            }
        }
        return true;
    };
    // 多留两格给跨区块的树冠。负坐标取下整，保证原点两侧连续。
    glm::ivec2 first(glm::floor((low-2.f)/float(chunkSize)));
    glm::ivec2 last(glm::floor((high+2.f)/float(chunkSize)));
    constexpr float centerY = (Terrain::MaxY+Terrain::MinY)*0.5f;
    constexpr float halfHeight = (Terrain::MaxY-Terrain::MinY+1)*0.5f;
    for (int z=first.y; z<=last.y; ++z)
    {
        for (int x=first.x; x<=last.x; ++x)
        {
            constexpr float half = chunkSize*0.5f;
            const float centerX = x*chunkSize+half-0.5f;
            const float centerZ = z*chunkSize+half-0.5f;
            if (!inView(centerX,centerY,centerZ,half,halfHeight) ||
                (!terrain.Infinite() && !terrain.HasChunk(x,z)))
            {
                continue;
            }
            auto [it, created] = chunks.try_emplace(std::make_pair(x,z));
            auto& data = terrain.GetChunk(x,z);
            if (created || data.dirty)
            {
                UploadChunk(x,z,data,it->second);
            }
            /* 旧版每次相机移动都逐方块裁剪并复制。
            for (const auto& block : it->second)
            {
                const auto& p = block.position;
                if (inView(p.x,p.y,p.z,0.5f,0.5f))
                {
                    visibleBlocks.push_back(block);
                }
            }
            */
            const auto& chunk = it->second;
            float midY = (chunk.minY+chunk.maxY)*0.5f;
            if (chunk.count==0 || !inView(centerX,midY,centerZ,half,chunk.maxY-midY+0.5f))
            {
                continue;
            }
            auto& page = pages[chunk.page];
            if (page.visible == 0)
            {
                activePages.push_back(chunk.page);
            }
            // 同页内首实例偏移唯一。可见列表未变时复用上一帧的命令。
            if (page.visible == page.commands.size())
            {
                page.commands.emplace_back();
                page.changed = true;
            }
            auto& cmd = page.commands[page.visible++];
            if (cmd.BaseInstance != chunk.first || cmd.InstanceCount != chunk.count || cmd.Count == 0)
            {
                cmd = {36,chunk.count,0,0,chunk.first};
                page.changed = true;
            }
            ++visibleChunks;
            blockCount += chunk.count;
        }
    }
    /* 旧版移动镜头时重新上传所有可见方块。
    blockCount = static_cast<uint32_t>(visibleBlocks.size());
    if (blockCount > 0)
    {
        instances.Allocate(visibleBlocks.size()*sizeof(Block));
        instances.Upload(visibleBlocks.data());
    }
    */
    for (auto id : activePages)
    {
        auto& page = pages[id];
        if (page.changed)
        {
            // 缓存与实际上传的命令等长，视野扩大时不会误用已截断的尾部。
            page.commands.resize(page.visible);
            if (mdi)
            {
                glBindBuffer(GL_DRAW_INDIRECT_BUFFER,page.indirect);
                glBufferData(GL_DRAW_INDIRECT_BUFFER,page.visible*sizeof(Command),page.commands.data(),GL_STREAM_DRAW);
                glBindBuffer(GL_DRAW_INDIRECT_BUFFER,0);
            }
            page.changed = false;
        }
    }
}


// 同一单位立方体跨所有区块复用。3.3 的回退路径只改属性偏移，不复制实例。
static void BindBlocks(unsigned first)
{
    for (unsigned i=0;i<2;++i)
    {
        size_t offset=first*sizeof(TerrainRenderer::Block)+i*sizeof(glm::vec4);
        glVertexAttribPointer(4+i,4,GL_FLOAT,GL_FALSE,sizeof(TerrainRenderer::Block),reinterpret_cast<void*>(offset));
    }
}

void TerrainRenderer::Draw(Mesh cube,Camera3D camera,float farPlane,float distance,Vector3 selected)
{
    Matrix vp=MatrixMultiply(rlGetMatrixModelview(),rlGetMatrixProjection());
    auto values=MatrixToFloatV(vp);
    glm::mat4 matrix;
    std::memcpy(&matrix[0][0],values.v,sizeof(values.v));
    UpdateVisibleChunks(matrix);

    float az=azimuth*DEG2RAD,el=elevation*DEG2RAD;
    Vector3 sun{sinf(az)*cosf(el),sinf(el),cosf(az)*cosf(el)};
    for (Shader s:{shader,sky})
    {
        SetShaderValue(s,GetShaderLocation(s,"sun"),&sun,SHADER_UNIFORM_VEC3);
        SetShaderValue(s,GetShaderLocation(s,"sky"),&skyColor,SHADER_UNIFORM_VEC3);
        Uniform(s,"ambient",ambient);
        Uniform(s,"sunlight",sunlight);
        Uniform(s,"clouds",clouds);
    }
    Vector2 fog{farPlane-distance*.48f,farPlane};
    SetShaderValueMatrix(shader,GetShaderLocation(shader,"vp"),vp);
    SetShaderValue(shader,GetShaderLocation(shader,"eye"),&camera.position,SHADER_UNIFORM_VEC3);
    SetShaderValue(shader,GetShaderLocation(shader,"selectedCell"),&selected,SHADER_UNIFORM_VEC3);
    SetShaderValue(shader,GetShaderLocation(shader,"fogRange"),&fog,SHADER_UNIFORM_VEC2);
    rlEnableShader(shader.id);
    rlEnableVertexArray(cube.vaoId);
    for (unsigned i=4;i<=5;++i)
    {
        glEnableVertexAttribArray(i);
        glVertexAttribDivisor(i,1);
    }
    drawCalls=0;
    for (auto id:activePages)
    {
        auto& page=pages[id];
        glBindBuffer(GL_ARRAY_BUFFER,page.instances);
        if (mdi)
        {
            BindBlocks(0);
            glBindBuffer(GL_DRAW_INDIRECT_BUFFER,page.indirect);
            glMultiDrawElementsIndirect(GL_TRIANGLES,GL_UNSIGNED_SHORT,nullptr,page.visible,0);
            ++drawCalls;
        }
        else
        {
            for (unsigned i=0;i<page.visible;++i)
            {
                auto& cmd=page.commands[i];
                BindBlocks(cmd.BaseInstance);
                glDrawElementsInstanced(GL_TRIANGLES,36,GL_UNSIGNED_SHORT,nullptr,cmd.InstanceCount);
                ++drawCalls;
            }
        }
    }
    if (mdi) { glBindBuffer(GL_DRAW_INDIRECT_BUFFER,0); }
    glBindBuffer(GL_ARRAY_BUFFER,0);
    glDisableVertexAttribArray(4);
    glDisableVertexAttribArray(5);
    rlDisableVertexArray();
    rlDisableShader();
    DrawSky(sky,cube.vaoId);
}
