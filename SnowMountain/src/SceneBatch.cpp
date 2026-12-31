#include "SceneBatch.h"
#include "Biomes.h"
#include "FieldCamp.h"
#include "Landscape.h"
#include "MountainMesh.h"
#include "RenderStats.h"
#include "Settings.h"
#include "raymath.h"
#include "rlgl.h"
#include "external/glad.h"
#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <cstddef>

// 静态物体只在出发时建一次索引。跨格的岩石登记在所有覆盖的格子里。
static std::unordered_map<unsigned,std::vector<int>> obstacleCells;
static unsigned CellKey(int x,int z)
{
    return (unsigned(x)<<16) | (unsigned(z)&65535u);
}
void IndexObstacles(bool useSavedHeight)
{
    obstacleCells.clear();
    for (int i=0;i<int(rocks.size());i++)
    {
        auto& r=rocks[i];
        if (!useSavedHeight) { r.base=Height(r.x,r.z); }
        if (r.base==noGround) { continue; }
        for (int z=int(floorf((r.z-r.r)/8));z<=int(floorf((r.z+r.r)/8));z++)
        {
            for (int x=int(floorf((r.x-r.r)/8));x<=int(floorf((r.x+r.r)/8));x++)
            {
                obstacleCells[CellKey(x,z)].push_back(i);
            }
        }
    }
}

// 交互只检查两点之间的短线，避免穿过洞壁、地面和树石。
bool ClearSight(Vector3 eye,Vector3 target)
{
    if (MeshBlocksSegment(eye,target)) { return false; }
    int steps=int(ceilf(Vector3Distance(eye,target)/.2f));
    for (int i=1;i<steps;++i)
    {
        Vector3 p=Vector3Lerp(eye,target,float(i)/steps);
        if (!CanWalk(p.x,p.z,p.y) || (!HasMountainMesh() && Height(p.x,p.z)>p.y)) { return false; }
    }
    return true;
}

// 选址查整块矩形，不能只查四角，细树干和路牌也不能穿过屋顶。
bool ClearFootprint(float x,float z,float w,float d)
{
    for (int j=int(floorf((z-d)/8));j<=int(floorf((z+d)/8));++j)
    for (int i=int(floorf((x-w)/8));i<=int(floorf((x+w)/8));++i)
    {
        auto cell=obstacleCells.find(CellKey(i,j));
        if (cell==obstacleCells.end()) { continue; }
        for (int k:cell->second)
        {
            const auto& r=rocks[k];
            if (fabsf(x-r.x)<w+r.r && fabsf(z-r.z)<d+r.r) { return false; }
        }
    }
    return true;
}

// 玩家、动物和露营点共用上方的碰撞索引。
bool CanWalk(float x,float z,float feet)
{
    if (ShelterBlocks(x,z,feet)) { return false; }
    // 去掉路线前后及两侧的空气墙，只保留场景实体碰撞。
    // if (z>32 || z<WorldZ(-106)-.3f || fabsf(x-Trail(z))>9) { return false; }
    // for (const auto& r:rocks) // 只查询当前格，动物和玩家共用同一套碰撞。
    auto cell=obstacleCells.find(CellKey(int(floorf(x/8)),int(floorf(z/8))));
    if (cell==obstacleCells.end()) { return true; }
    for (int i:cell->second)
    {
        const auto& r=rocks[i];
        // 角色只与身体高度范围内的树石相撞。动物沿用原来的露天平面检查。
        if (feet!=1e30f && (feet+1.85f<r.base || feet>r.base+r.height)) { continue; }
        float dx=x-r.x,dz=z-r.z;
        if (dx*dx+dz*dz<r.r*r.r) { return false; }
    }
    return true;
}

// 营地林下的接触阴影在上传地形时算一次，复用竹竿、树根和石块的碰撞范围。
static float GroveShade(float x,float z)
{
    float s=startZ-z;
    if (fabsf(x)>50 || s>76 || s<-16) { return 0; }
    float shade=0;
    for (int iz=int(floorf((z-1.1f)/8));iz<=int(floorf((z+1.1f)/8));iz++)
    {
        for (int ix=int(floorf((x-1.1f)/8));ix<=int(floorf((x+1.1f)/8));ix++)
        {
            auto cell=obstacleCells.find(CellKey(ix,iz));
            if (cell==obstacleCells.end()) { continue; }
            for (int index:cell->second)
            {
                const auto& r=rocks[index];
                float dx=x-r.x,dz=z-r.z,d2=dx*dx+dz*dz,reach=r.r+1.1f;
                if (d2<reach*reach) { shade=fmaxf(shade,1-Smooth(.39f*r.r*r.r,reach*reach,d2)); }
            }
        }
    }
    return shade*(1-Smooth(39,50,fabsf(x)))*(1-Smooth(63,76,s))*Smooth(-16,-9,s);
}

// 每座山一张顶点表，材质编号跟随顶点。32 位索引可跨越原来每张网格的 65535 限制。
// LandVertex 已移至 SceneBatch.h，开发缓存和上传共用布局。
LandscapeBatch landscapeBatch;
static unsigned meadowVao=0,meadowBuffer=0;
static std::vector<GrassSeed> visibleGrass;

void ReleaseLandscape()
{
    ClearMountainMesh();
    if (meadowVao)
    {
        rlUnloadVertexArray(meadowVao);
        rlUnloadVertexBuffer(meadowBuffer);
        meadowVao=meadowBuffer=0;
    }
    std::vector<GrassSeed>().swap(grassSeeds);
    std::vector<GrassSeed>().swap(visibleGrass);
    grassTiles.clear();
    if (landscapeBatch.vao)
    {
        rlUnloadVertexArray(landscapeBatch.vao);
        rlUnloadVertexBuffer(landscapeBatch.vertices);
        rlUnloadVertexBuffer(landscapeBatch.indices);
        landscapeBatch={};
    }
    obstacleCells.clear();
}

// 远处每 2×2 格合并为两面，块的四条外边仍逐点连接，邻块切换精度时不会开裂。
static void AppendDistantGround(DrawPart& part,const std::vector<LandVertex>& vertices,std::vector<unsigned>& indices)
{
    const unsigned origin=indices[part.first];
    part.farFirst=int(indices.size());
    part.farDistance=110.f;
    auto triangle=[&](unsigned a,unsigned b,unsigned c,bool splitAB,bool splitAC)
    {
        if (splitAB)
        {
            unsigned mid=(a+b)/2;
            indices.insert(indices.end(),{mid,b,c});
            b=mid;
        }
        if (splitAC)
        {
            unsigned mid=(a+c)/2;
            indices.insert(indices.end(),{a,b,mid,mid,b,c});
        }
        else { indices.insert(indices.end(),{a,b,c}); }
    };
    for (int z=0;z<groundTile;z+=2)
    {
        for (int x=0;x<groundTile;x+=2)
        {
            unsigned a=origin+z*groundSide+x,b=a+2*groundSide,c=a+2,d=b+2;
            triangle(a,b,c,x==0,z==0);
            triangle(d,c,b,x+2==groundTile,z+2==groundTile);
            // 陡崖上的细节落差大，推迟切换，减轻山脊轮廓跳变。
            float error=vertices[(b+c)/2].position.y-(vertices[b].position.y+vertices[c].position.y)*.5f;
            part.farDistance=fmaxf(part.farDistance,fabsf(error)*180.f);
        }
    }
    part.farCount=int(indices.size())-part.farFirst;
}

void PrepareLandscape(std::vector<Mesh>& meshes,const std::vector<int>& kinds,LandscapeBuffers& buffers)
{
    auto& vertices=buffers.vertices;
    auto& indices=buffers.indices;
    int vertexCount=0,indexCount=0;
    for (const Mesh& m:meshes)
    {
        vertexCount+=m.vertexCount;
        indexCount+=3*m.triangleCount;
    }
    vertices.reserve(vertexCount);
    // indices.reserve(indexCount);
    indices.reserve(indexCount+indexCount/2); // 预留远景索引，避免上传前重分配整张表。
    for (size_t i=0;i<meshes.size();i++)
    {
        Mesh& m=meshes[i];
        bool sculpted=i==0 && HasMountainMesh();
        unsigned base=unsigned(vertices.size());
        for (int j=0;j<m.vertexCount;j++)
        {
            const float* p=m.vertices+3*j;
            const float* n=m.normals+3*j;
            Vector2 uv=m.texcoords?Vector2{m.texcoords[j*2],m.texcoords[j*2+1]}:Vector2{};
            // 原 uv.y=GroveShade(p[0],p[2]) 会覆盖坡面自身的遮蔽。银脊山湖畔也保留根部接触阴影。
            if ((mountain==0 || mountain==1 || mountain==3) && kinds[i]==0)
            {
                uv.y=fmaxf(uv.y,GroveShade(p[0],p[2]));
            }
            // 在加载期烘焙岩顶遮挡。14 在顶点着色器中还原为地形材质，不增加绘制批次。
            int material=kinds[i];
            if (sculpted)
            {
                float roof;
                Vector3 slope;
                if (MeshFloor(p[0],p[2],INFINITY,roof,slope) && roof-p[1]>.6f) { material=14; }
            }
            vertices.push_back({{p[0],p[1],p[2]},{n[0],n[1],n[2]},uv,float(material)});
        }
        // 树石按相邻区域排列，减少可见片段之间的间断。地形本身已按块排列。
        auto& parts=meshParts[i];
        if (kinds[i]!=0)
        {
            auto cell=[](const DrawPart& part)
            {
                Vector3 p=part.bounds.min;
                return CellKey(int(floorf(p.x/12)),int(floorf(p.z/12)));
            };
            std::sort(parts.begin(),parts.end(),[&](const DrawPart& a,const DrawPart& b){ return cell(a)<cell(b); });
        }
        for (auto& part:parts)
        {
            int first=part.first;
            part.first=int(indices.size());
            // 树冠、老松树干和花丛的远景都取本块的前一段，排序后要换成全局索引。
            if (kinds[i]==11 || part.farFirst>=0) { part.farFirst=part.first; }
            for (int j=first;j<first+part.count;j++)
            {
                if (sculpted) { indices.push_back(base+MountainIndex(j)); }
                else { indices.push_back(base+(m.indices?m.indices[j]:j)); }
            }
        }
        if (kinds[i]==0) { landscapeBatch.groundCount=int(indices.size()); }
        // CPU 临时网格仅保留统计信息，重试复用已上传的场景。
        int count=m.vertexCount,faces=m.triangleCount;
        UnloadMesh(m);
        m={}; m.vertexCount=count; m.triangleCount=faces;
    }
    auto& batch=landscapeBatch;
    batch.count=int(indices.size());
    // 备用索引放在完整场景之后，阴影烘焙和 Scene 统计仍各算一份原始地形。
    for (size_t i=0;i<meshes.size();i++)
    {
        if (kinds[i]!=0) { continue; }
        // 自由拓扑和边缘被裁过的块不能按固定行宽重建远景索引。
        if (i==0 && HasMountainMesh()) { continue; }
        for (auto& part:meshParts[i])
        {
            if (part.count==groundTile*groundTile*6) { AppendDistantGround(part,vertices,indices); }
        }
    }
}

void UploadLandscape(const LandscapeBuffers& buffers)
{
    const auto& vertices=buffers.vertices;
    const auto& indices=buffers.indices;
    auto& batch=landscapeBatch;
    batch.vao=rlLoadVertexArray();
    rlEnableVertexArray(batch.vao);
    batch.vertices=rlLoadVertexBuffer(vertices.data(),int(vertices.size()*sizeof(LandVertex)),false);
    batch.indices=rlLoadVertexBufferElement(indices.data(),int(indices.size()*sizeof(unsigned)),false);
    auto attribute=[](int location,int components,int offset)
    {
        rlSetVertexAttribute(location,components,GL_FLOAT,false,sizeof(LandVertex),offset);
        rlEnableVertexAttribute(location);
    };
    attribute(0,3,offsetof(LandVertex,position));
    attribute(1,2,offsetof(LandVertex,uv));
    attribute(2,3,offsetof(LandVertex,normal));
    attribute(4,1,offsetof(LandVertex,kind));
    rlDisableVertexArray();
    rlDisableVertexBuffer();
}

void DrawShadowBatch(Shader depth,Matrix vp,int count)
{
    rlEnableShader(depth.id);
    rlSetUniformMatrix(depth.locs[SHADER_LOC_MATRIX_MVP],vp);
    rlEnableVertexArray(landscapeBatch.vao);
    glDrawElements(GL_TRIANGLES,count,GL_UNSIGNED_INT,nullptr);
    rlDisableVertexArray();
    rlDisableShader();
}

// 每束仍有五片叶，只上传视野内的根，顶点数与 land.vert 的叶片布局保持一致。
void DrawMeadow(Vector3 eye,int& triangles,int& vertexCount,int& meshCount)
{
    // constexpr int verticesPerTuft=5*9; // 原先每片叶子分三面。
    constexpr int verticesPerTuft=5*3;
    triangles+=int(grassSeeds.size())*(verticesPerTuft/3);
    if (!settings.grass || grassSeeds.empty()) { return; }
    visibleGrass.clear();
    for (const auto& tile:grassTiles)
    {
        if (!InFrustum(tile.bounds)) { continue; }
        Vector3 closest=Vector3Clamp(eye,tile.bounds.min,tile.bounds.max);
        float nearest=Vector3DistanceSqr(eye,closest);
        if (nearest>68*68) { continue; }
        for (int i=tile.first;i<tile.first+tile.count;i++)
        {
            const auto& seed=grassSeeds[i];
            // 草束按最远可见距离分组，后续组比当前组更近。
            if (nearest>(seed.range+4)*(seed.range+4)) { break; }
            if (Vector3DistanceSqr(seed.root,eye)<seed.range*seed.range) { visibleGrass.push_back(seed); }
        }
    }
    if (visibleGrass.empty()) { return; }
    if (!meadowVao)
    {
        meadowVao=rlLoadVertexArray();
        rlEnableVertexArray(meadowVao);
        meadowBuffer=rlLoadVertexBuffer(nullptr,sizeof(GrassSeed),true);
        auto attribute=[](int slot,int size,int offset)
        {
            rlSetVertexAttribute(slot,size,GL_FLOAT,false,sizeof(GrassSeed),offset);
            rlEnableVertexAttribute(slot);
            rlSetVertexAttributeDivisor(slot,1);
        };
        attribute(0,3,offsetof(GrassSeed,root));
        attribute(1,2,offsetof(GrassSeed,height));
        attribute(2,3,offsetof(GrassSeed,slope));
    }
    rlEnableVertexArray(meadowVao);
    rlEnableVertexBuffer(meadowBuffer);
    glBufferData(GL_ARRAY_BUFFER,visibleGrass.size()*sizeof(GrassSeed),visibleGrass.data(),GL_STREAM_DRAW);
    glVertexAttrib1f(4,9.f); // 沿用山体材质，编号 9 对应草甸实例。
    rlDisableBackfaceCulling();
    rlDrawVertexArrayInstanced(0,verticesPerTuft,int(visibleGrass.size()));
    rlEnableBackfaceCulling();
    rlDisableVertexArray();
    rlDisableVertexBuffer();
    int count=verticesPerTuft*int(visibleGrass.size());
    CountBatchDraw(count);
    vertexCount+=count;
    meshCount++;
}

/* 旧版每个 VAO 各调用一次，多网格提交改为 SceneBatch.cpp 统一处理。
// 静态网格均使用世界坐标。同一个 VAO 的可见片段合成一次 MultiDraw。
static bool DrawVisible(const Mesh& mesh,const std::vector<DrawPart>& parts)
{
    static std::vector<GLint> starts;
    static std::vector<GLsizei> counts;
    static std::vector<const void*> offsets;
    starts.clear(); counts.clear(); offsets.clear();
    int end=-1,total=0;
    for (const auto& part:parts)
    {
        if (!InFrustum(part.bounds)) { continue; }
        if (end==part.first) { counts.back()+=part.count; }
        else
        {
            counts.push_back(part.count);
            if (mesh.indices) { offsets.push_back(reinterpret_cast<const void*>(size_t(part.first)*sizeof(unsigned short))); }
            else { starts.push_back(part.first); }
        }
        end=part.first+part.count;
        total+=part.count;
    }
    if (!total) { return false; }
    rlEnableVertexArray(mesh.vaoId);
    if (mesh.indices)
    {
        glMultiDrawElements(GL_TRIANGLES,counts.data(),GL_UNSIGNED_SHORT,offsets.data(),int(counts.size()));
    }
    else { glMultiDrawArrays(GL_TRIANGLES,starts.data(),counts.data(),int(counts.size())); }
    rlDisableVertexArray();
    // 面板的普通 DrawArrays / DrawElements 计数不包含 MultiDraw。
    if (drawArraysGL) { CountDraw(GL_TRIANGLES,total); }
    return true;
}

*/

// 合并相邻可见索引，不复制顶点。优先绘制近景，让深度测试提前跳过被挡住的片元。
void DrawLandscape(Vector3 eye,const std::vector<Mesh>& meshes,const std::vector<int>& kinds,
                          int& triangles,int& vertexCount,int& meshCount)
{
    struct Span { int first,count,band; };
    static std::vector<Span> spans;
    static std::vector<GLsizei> counts;
    static std::vector<const void*> offsets;
    spans.clear(); counts.clear(); offsets.clear();
    visibleRanges=0;
    int total=0;
    triangles+=landscapeBatch.count/3;
    for (size_t i=0;i<meshes.size();i++)
    {
        // if (kinds[i]==6 && !settings.grass) { continue; }
        if ((kinds[i]==6 || kinds[i]==12) && !settings.grass) { continue; }
        int before=total;
        for (const auto& part:meshParts[i])
        {
            if (!InFrustum(part.bounds)) { continue; }
            Vector3 delta=(part.bounds.max+part.bounds.min)*.5f-eye;
            float d2=Vector3LengthSqr(delta);
            if (kinds[i]==6 && d2>75*75) { continue; }
            if (kinds[i]==12 && d2>48*48) { continue; }
            int band=d2<32*32?0:d2<95*95?1:d2<240*240?2:3;
            int first=part.first,count=part.count;
            if (part.farFirst>=0)
            {
                Vector3 closest=Vector3Clamp(eye,part.bounds.min,part.bounds.max);
                if (Vector3DistanceSqr(eye,closest)>part.farDistance*part.farDistance)
                {
                    first=part.farFirst;
                    count=part.farCount;
                    if (!count) { continue; } // 超出可见距离的小片落叶不再提交。
                }
            }
            /* 旧版所有距离均提交完整网格。
            if (!spans.empty() && spans.back().band==band && spans.back().first+spans.back().count==part.first)
            {
                spans.back().count+=part.count;
            }
            else { spans.push_back({part.first,part.count,band}); }
            total+=part.count;
            */
            if (!spans.empty() && spans.back().band==band && spans.back().first+spans.back().count==first)
            {
                spans.back().count+=count;
            }
            else { spans.push_back({first,count,band}); }
            total+=count;
        }
        if (total>before) { meshCount++; vertexCount+=meshes[i].vertexCount; }
    }
    if (!total) { return; }
    for (int band=0;band<=3;band++)
    {
        for (const auto& span:spans)
        {
            if (span.band!=band) { continue; }
            counts.push_back(span.count);
            offsets.push_back(reinterpret_cast<const void*>(size_t(span.first)*sizeof(unsigned)));
        }
    }
    rlEnableVertexArray(landscapeBatch.vao);
    visibleRanges=int(counts.size());
    glMultiDrawElements(GL_TRIANGLES,counts.data(),GL_UNSIGNED_INT,offsets.data(),int(counts.size()));
    rlDisableVertexArray();
    CountBatchDraw(total);
}
