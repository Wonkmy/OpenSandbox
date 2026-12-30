#include "MountainMesh.h"
#include "Landscape.h"
#include "TerrainCache.h"
#include "raymath.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstring>
#include <fstream>
#include <string>
#include <unordered_map>
#include <utility>

namespace
{
    struct Triangle
    {
        unsigned v[3];
        Vector3 normal;
    };
    struct Node
    {
        BoundingBox box;
        int first,count,next;
    };
    std::vector<Vector3> positions;
    std::vector<Vector3> importedNormals;
    std::vector<Triangle> faces;
    std::vector<Node> nodes;
    std::vector<DrawPart> chunks;

    void AddTriangle(unsigned a,unsigned b,unsigned c)
    {
        Vector3 n=Vector3CrossProduct(positions[b]-positions[a],positions[c]-positions[a]);
        if (Vector3LengthSqr(n)>1e-18f) { faces.push_back({{a,b,c},Vector3Normalize(n)}); }
    }

    // 沿面法线的主轴投影，再逐个切掉凸角。直接扇形连接会封住凹多边形的缺口。
    bool Triangulate(std::vector<unsigned>& polygon)
    {
        if (polygon.size()>3 && polygon.front()==polygon.back()) { polygon.pop_back(); }
        if (polygon.size()<3) { return false; }
        if (polygon.size()>3)
        {
            Vector3 n={},origin=positions[polygon[0]];
            for (size_t i=2;i<polygon.size();i++)
            {
                n+=Vector3CrossProduct(positions[polygon[i-1]]-origin,positions[polygon[i]]-origin);
            }
            if (Vector3LengthSqr(n)<1e-18f) { return true; }
            Vector3 axis={0,0,copysignf(1,n.z)};
            if (fabsf(n.x)>fabsf(n.z) && fabsf(n.x)>fabsf(n.y)) { axis={copysignf(1,n.x),0,0}; }
            else if (fabsf(n.y)>fabsf(n.z)) { axis={0,copysignf(1,n.y),0}; }
            auto turn=[&](unsigned a,unsigned b,unsigned c)
            {
                return Vector3DotProduct(axis,Vector3CrossProduct(positions[b]-positions[a],positions[c]-positions[a]));
            };
            while (polygon.size()>3)
            {
                size_t size=polygon.size();
                for (size_t i=0;i<size;i++)
                {
                    unsigned a=polygon[i],b=polygon[(i+1)%size],c=polygon[(i+2)%size];
                    if (turn(a,b,c)<=0) { continue; }
                    bool occupied=false;
                    for (unsigned p:polygon)
                    {
                        if (p!=a && p!=b && p!=c && turn(a,b,p)>=0 && turn(b,c,p)>=0 && turn(c,a,p)>=0)
                        {
                            occupied=true;
                            break;
                        }
                    }
                    if (occupied) { continue; }
                    AddTriangle(a,b,c);
                    polygon.erase(polygon.begin()+(i+1)%size);
                    break;
                }
                if (size==polygon.size()) { return false; }
            }
        }
        AddTriangle(polygon[0],polygon[1],polygon[2]);
        return true;
    }

    bool ReadGeometry(std::ifstream& file,int& lineNumber)
    {
        std::string line;
        std::vector<unsigned> polygon,vertexIds;
        std::vector<Vector3> objNormals;
        std::unordered_map<unsigned long long,unsigned> splitVertices;
        while (std::getline(file,line))
        {
            ++lineNumber;
            const char* p=line.data();
            const char* end=p+line.size();
            auto space=[&]() { while (p<end && *p<=' ') { ++p; } };
            space();
            bool normal=end-p>=3 && p[0]=='v' && p[1]=='n' && p[2]<=' ';
            if (!normal && (end-p<2 || p[1]>' ' || (*p!='v' && *p!='f'))) { continue; }
            if (*p++=='v')
            {
                if (normal) { ++p; }
                Vector3 v{};
                for (float* value:{&v.x,&v.y,&v.z})
                {
                    space();
                    if (p<end && *p=='+') { ++p; }
                    auto result=std::from_chars(p,end,*value);
                    if (result.ec!=std::errc{} || !std::isfinite(*value)) { return false; }
                    p=result.ptr;
                }
                if (normal) { objNormals.push_back(Vector3Normalize(v)); }
                else
                {
                    vertexIds.push_back(unsigned(positions.size()));
                    positions.push_back(v);
                    importedNormals.push_back({});
                }
                continue;
            }
            polygon.clear();
            space();
            while (p<end && *p!='#')
            {
                int index=0;
                auto result=std::from_chars(p,end,index);
                if (result.ec!=std::errc{} || !index) { return false; }
                index=index<0?int(vertexIds.size())+index:index-1;
                if (index<0 || size_t(index)>=vertexIds.size()) { return false; }
                unsigned id=vertexIds[index];
                p=result.ptr;
                // UV 沿用游戏世界坐标。保留 Blender 的分裂法线，硬边可共用位置但不能共用法线。
                if (p<end && *p=='/')
                {
                    ++p;
                    while (p<end && *p>' ' && *p!='/') { ++p; }
                    if (p<end && *p=='/')
                    {
                        int ni=0;
                        auto n=std::from_chars(p+1,end,ni);
                        if (n.ec!=std::errc{} || !ni) { return false; }
                        p=n.ptr;
                        ni=ni<0?int(objNormals.size())+ni:ni-1;
                        if (ni<0 || size_t(ni)>=objNormals.size()) { return false; }
                        if (Vector3LengthSqr(importedNormals[id])==0) { importedNormals[id]=objNormals[ni]; }
                        else if (!Vector3Equals(importedNormals[id],objNormals[ni]))
                        {
                            auto key=(static_cast<unsigned long long>(ni)<<32)|id;
                            auto [it,added]=splitVertices.emplace(key,unsigned(positions.size()));
                            if (added)
                            {
                                Vector3 pos=positions[id];
                                positions.push_back(pos);
                                importedNormals.push_back(objNormals[ni]);
                            }
                            id=it->second;
                        }
                    }
                }
                if (p<end && *p>' ' && *p!='#') { return false; }
                polygon.push_back(id);
                space();
            }
            if (!Triangulate(polygon)) { return false; }
        }
        return !file.bad() && !faces.empty();
    }

    // 一次空间划分同时提供视锥剔除块和碰撞 BVH。next 可直接跳过未命中的整棵子树。
    void Partition(int first,int count,bool makeChunk)
    {
        Vector3 p=positions[faces[first].v[0]];
        BoundingBox box{p,p};
        for (int i=first;i<first+count;i++)
        {
            for (unsigned v:faces[i].v) { IncludePoint(box,positions[v]); }
        }
        if (makeChunk && count<=384)
        {
            chunks.push_back({box,first*3,count*3});
            makeChunk=false;
        }
        int id=int(nodes.size());
        nodes.push_back({box,first,count,id+1});
        if (count<=12) { return; }
        nodes[id].count=0;
        Vector3 span=box.max-box.min;
        auto center=[&](const Triangle& t)
        {
            Vector3 sum=positions[t.v[0]]+positions[t.v[1]]+positions[t.v[2]];
            return span.y>span.x && span.y>span.z?sum.y:(span.x>span.z?sum.x:sum.z);
        };
        auto begin=faces.begin()+first;
        std::nth_element(begin,begin+count/2,begin+count,[&](const Triangle& a,const Triangle& b){ return center(a)<center(b); });
        Partition(first,count/2,makeChunk);
        Partition(first+count/2,count-count/2,makeChunk);
        nodes[id].next=int(nodes.size());
    }
}

#ifdef SNOW_TERRAIN_IO
bool TransferMountainMesh(TerrainIO& io)
{
    // 导入法线和分块已经合入绘制数据，行走查询只依赖这三张表。
    return io.List(positions) && io.List(faces) && io.List(nodes) &&
           !positions.empty() && !faces.empty() && !nodes.empty();
}
#endif

void ClearMountainMesh()
{
    std::vector<Vector3>().swap(positions);
    std::vector<Vector3>().swap(importedNormals);
    std::vector<Triangle>().swap(faces);
    std::vector<Node>().swap(nodes);
    std::vector<DrawPart>().swap(chunks);
}

bool LoadMountainMesh(const char* path)
{
    ClearMountainMesh();
    std::ifstream file(path,std::ios::binary);
    int line=0;
    if (!file || !ReadGeometry(file,line))
    {
        ClearMountainMesh();
        TraceLog(LOG_WARNING,"Missing or invalid OBJ %s (line %d), using procedural terrain",path,line);
        return false;
    }
    Partition(0,int(faces.size()),true);
    TraceLog(LOG_INFO,"Terrain: %s (%d vertices, %d triangles)",path,int(positions.size()),int(faces.size()));
    return true;
}

bool HasMountainMesh() { return !nodes.empty(); }
BoundingBox MountainMeshBounds() { return nodes.empty()?BoundingBox{}:nodes.front().box; }
unsigned MountainIndex(int index) { return faces[index/3].v[index%3]; }

Vector3 FindMeshSummit(Vector3 original)
{
    if (nodes.empty()) { return original; }
    Vector3 best{0,noGround,0};
    auto consider=[&](Vector3 p)
    {
        if (p.y<=best.y) { return; }
        Vector3 slope;
        float y;
        // 旗杆要在露天，峰顶还要留出可站立的位置，跳过孤立尖刺和洞内顶点。
        if (!MeshFloor(p.x,p.z,INFINITY,y,slope) || y<=best.y || fabsf(y-p.y)>.08f ||
            Vector3LengthSqr(slope)>2.25f || !MeshClear(p.x,p.z,y)) { return; }
        for (Vector2 d:{Vector2{.45f,0},Vector2{-.45f,0},Vector2{0,.45f},Vector2{0,-.45f}})
        {
            float h;
            if (!MeshFloor(p.x+d.x,p.z+d.y,INFINITY,h,slope) || fabsf(h-y)>.78f) { return; }
        }
        best={p.x,y,p.z};
    };
    consider(original);
    // 只检查主山 OBJ 的上表面，不把远景或未参与任何面的顶点当作峰顶。
    for (int i=0;i<int(nodes.size());)
    {
        const Node& node=nodes[i++];
        if (node.box.max.y<=best.y+.001f) { i=node.next; continue; }
        for (int j=node.first;j<node.first+node.count;j++)
        {
            const Triangle& t=faces[j];
            if (t.normal.y<.55f) { continue; }
            for (unsigned v:t.v) { consider(positions[v]); }
            consider((positions[t.v[0]]+positions[t.v[1]]+positions[t.v[2]])/3.f);
        }
    }
    return best.y==noGround?original:best;
}

Mesh BuildMountainMesh()
{
    Mesh m{};
    m.vertexCount=int(positions.size());
    m.triangleCount=int(faces.size());
    m.vertices=(float*)MemAlloc(m.vertexCount*12);
    m.normals=(float*)MemAlloc(m.vertexCount*12);
    m.texcoords=(float*)MemAlloc(m.vertexCount*8);
    memcpy(m.vertices,positions.data(),positions.size()*sizeof(Vector3));
    std::vector<Vector3> smooth(positions.size());
    std::vector<float> bend(positions.size());
    for (const Triangle& t:faces)
    {
        Vector3 a=positions[t.v[0]],b=positions[t.v[1]],c=positions[t.v[2]];
        Vector3 n=Vector3CrossProduct(b-a,c-a);
        for (unsigned i:t.v) { smooth[i]+=n; }
    }
    for (auto& n:smooth) { n=Vector3Normalize(n); }
    // 用相邻边相对于顶点切平面的抬升估计凹隙，洞顶和地面不会隔空互相影响。
    for (const Triangle& t:faces)
    {
        for (int j=0;j<3;j++)
        {
            unsigned i=t.v[j];
            Vector3 edge=positions[t.v[(j+1)%3]]-positions[i];
            bend[i]=fmaxf(bend[i],Vector3DotProduct(smooth[i],Vector3Normalize(edge)));
        }
    }
    for (int i=0;i<m.vertexCount;i++)
    {
        Vector3 p=positions[i];
        Vector3 normal=Vector3LengthSqr(importedNormals[i])>0?importedNormals[i]:smooth[i];
        memcpy(m.normals+3*i,&normal,12);
        m.texcoords[2*i]=p.x-Trail(p.z);
        m.texcoords[2*i+1]=mountain==4?IceTongue(p.x,p.z):.48f*Smooth(.08f,.72f,bend[i]);
    }
    // raylib 的 Mesh.indices 只有 16 位。合批时直接读取上面的 32 位索引。
    meshParts.emplace_back(std::move(chunks));
    std::vector<Vector3>().swap(importedNormals);
    return m;
}

bool MeshFloor(float x,float z,float maxY,float& height,Vector3& slope)
{
    constexpr float epsilon=.0001f;
    float best=-INFINITY;
    for (int i=0;i<int(nodes.size());)
    {
        const Node& node=nodes[i++];
        const BoundingBox& b=node.box;
        if (x<b.min.x-epsilon || x>b.max.x+epsilon || z<b.min.z-epsilon || z>b.max.z+epsilon ||
            b.min.y>maxY+epsilon || b.max.y<best-epsilon)
        {
            i=node.next;
            continue;
        }
        for (int j=node.first;j<node.first+node.count;j++)
        {
            const Triangle& t=faces[j];
            if (t.normal.y<=.00001f) { continue; }
            Vector3 a=positions[t.v[0]],u=positions[t.v[1]]-a,v=positions[t.v[2]]-a;
            float dx=x-a.x,dz=z-a.z,det=u.z*v.x-u.x*v.z;
            float s=dz*v.x-dx*v.z,r=u.z*dx-u.x*dz,margin=det*epsilon;
            if (s<-margin || r<-margin || s+r>det+margin) { continue; }
            float y=a.y+(u.y*s+v.y*r)/det;
            if (y>maxY || y<=best) { continue; }
            best=y;
            slope={-t.normal.x/t.normal.y,0,-t.normal.z/t.normal.y};
        }
    }
    if (!std::isfinite(best)) { return false; }
    height=best;
    return true;
}

// 将三角面裁到身体高度范围，再检查水平截面与圆柱的相交。竖直薄墙也能挡住玩家。
static int ClipHeight(const Vector3* src,int count,Vector3* dst,float y,bool above)
{
    int out=0;
    for (int i=0;i<count;i++)
    {
        Vector3 a=src[i],b=src[(i+1)%count];
        bool inA=above?a.y>=y:a.y<=y,inB=above?b.y>=y:b.y<=y;
        if (inA) { dst[out++]=a; }
        if (inA!=inB) { dst[out++]=Vector3Lerp(a,b,(y-a.y)/(b.y-a.y)); }
    }
    return out;
}

// 复用地形的空间索引做短距离视线检测，洞口和悬岩不能只查露天高度。
bool MeshBlocksSegment(Vector3 start,Vector3 end)
{
    Vector3 lo=Vector3Min(start,end),hi=Vector3Max(start,end);
    float length=Vector3Distance(start,end);
    Ray ray{start,Vector3Normalize(end-start)};
    for (int i=0;i<int(nodes.size());)
    {
        const Node& node=nodes[i++];
        if (!CheckCollisionBoxes({lo,hi},node.box)) { i=node.next; continue; }
        for (int j=node.first;j<node.first+node.count;++j)
        {
            const auto& v=faces[j].v;
            auto hit=GetRayCollisionTriangle(ray,positions[v[0]],positions[v[1]],positions[v[2]]);
            if (hit.hit && hit.distance<length) { return true; }
        }
    }
    return false;
}

bool MeshClear(float x,float z,float feet,float radius,float bodyHeight)
{
    // 脚踝留出正常爬坡所需的空间，头顶和两侧必须同时通过。
    float bottom=feet+fminf(bodyHeight*.45f,radius*1.65f+.035f),top=feet+bodyHeight;
    for (int i=0;i<int(nodes.size());)
    {
        const Node& node=nodes[i++];
        const BoundingBox& box=node.box;
        if (x+radius<box.min.x || x-radius>box.max.x || z+radius<box.min.z || z-radius>box.max.z ||
            bottom>box.max.y || top<box.min.y)
        {
            i=node.next;
            continue;
        }
        for (int j=node.first;j<node.first+node.count;j++)
        {
            const Triangle& t=faces[j];
            Vector3 p[6]={positions[t.v[0]],positions[t.v[1]],positions[t.v[2]]},tmp[6];
            int count=ClipHeight(p,3,tmp,bottom,true);
            count=ClipHeight(tmp,count,p,top,false);
            bool positive=false,negative=false;
            for (int k=0;k<count;k++)
            {
                Vector3 a=p[k],d=p[(k+1)%count]-a;
                float dx=x-a.x,dz=z-a.z,cross=d.x*dz-d.z*dx;
                positive|=cross>0;
                negative|=cross<0;
                float l=d.x*d.x+d.z*d.z;
                float f=l>0?Clamp((dx*d.x+dz*d.z)/l,0,1):0;
                dx-=d.x*f;
                dz-=d.z*f;
                if (dx*dx+dz*dz<radius*radius) { return false; }
            }
            if (count>=3 && positive!=negative) { return false; }
        }
    }
    return true;
}
