#pragma once
#include "raylib.h"
#include "raymath.h"
#include <vector>
#include <cmath>
#include <algorithm>
#include <cstring>

static float Random01() { return GetRandomValue(0,10000)*.0001f; }
static float Smooth(float a,float b,float x)
{
    float t=Clamp((x-a)/(b-a),0,1);
    return t*t*(3-2*t);
}

static float Hash(int x,int z)
{
    unsigned n=unsigned(x)*1597334677u+unsigned(z)*3812015801u;
    n=(n^(n>>16))*2246822519u;
    return float(n^(n>>13))*(2.f/4294967295.f)-1;
}

static float Noise(float x,float z)
{
    int i=int(floorf(x)), j=int(floorf(z));
    float u=Smooth(0,1,x-i),v=Smooth(0,1,z-j);
    return Lerp(Lerp(Hash(i,j),Hash(i+1,j),u),Lerp(Hash(i,j+1),Hash(i+1,j+1),u),v);
}

static int mountain=0;
static constexpr float startZ=24;
// 路线纵深、场景高差、雪线比例、林木数量、林线比例、峰顶气温。
struct MountainProfile { float length,rise,snow; int trees; float woods,topTemp; };
static const MountainProfile profiles[]={
    {300,108,.69f,435,.58f,-9}, {375,151,.60f,166,.43f,-15},
    {450,195,.53f,265,.42f,-22}, {535,243,.46f,215,.35f,-30},
    {635,315,.37f,140,.26f,-40}
};
// 旧路线为 175 至 389 米。
// static float Stretch() { return 1.35f+.41f*mountain; }
static float Stretch() { return profiles[mountain].length/130.f; }
static float WorldZ(float z) { return startZ+(z-startZ)*Stretch(); }
// 各山的峰顶偏移和横向弯折不同。营地不移动，最后一段向侧峰收拢。
static constexpr float summitX[]={72,-86,103,-114,126};
static float MassifOffset(int id,float z)
{
    float t=Clamp((startZ-z-22)/(profiles[id].length-22),0,1);
    return summitX[id]*Smooth(0,1,t)+(14+id*2)*sinf(t*2*PI)*sinf(t*PI);
}
static float Trail(float z)
{
    float s=startZ-z;
    // 入口对齐广场，离开基地后才开始转弯。
    float path=3*sinf(z*.092f)+1.7f*sinf(z*.17f)+mountain*1.15f*sinf(z*.056f+mountain);
    if (mountain==0) { path=5*sinf(s*.071f)+2*sinf(s*.135f); }
    if (mountain==1) { path=10*sinf(s*.045f); }
    if (mountain==2) { path=3*sinf(s*.11f)+2*sinf(s*.055f); }
    if (mountain==3) { path=8*sinf(s*.068f)+2*cosf(s*.12f); }
    // return path*Smooth(13,44,s);
    return MassifOffset(mountain,z)+path*Smooth(13,44,s)*(1-Smooth(.78f,1,s/profiles[mountain].length));
}

// 横断山坡的岩壁和深沟。两端留出绕行坡面，侧沟会截断看似平缓的支路。
static float PassTerrain(float x,float s,float length)
{
    float p=s/length;
    if (p<.12f || p>.92f) { return 0; }
    float side=mountain%2?-1.f:1.f;
    float across=x-summitX[mountain]*p;
    float bend=3*sinf(x*.12f+mountain)+2*sinf(x*.24f);
    float relief=0;
    for (int i=0;i<3;i++)
    {
        float gate=.29f+i*.245f+.018f*sinf(mountain*2.f+i);
        float along=s-length*gate+bend;
        if (along<-32 || along>24) { continue; }
        float center=side*(i==1?-12.f:8.f);
        float wall=1-Smooth(18,35,fabsf(across-center));
        if (i==1)
        {
            // 中段裂谷：沿直线走会滑落，须绕到两侧的鞍部。
            relief-=(17+mountain)*wall*Smooth(-8,-3,along)*(1-Smooth(5,11,along));
        }
        else
        {
            relief+=(14+mountain)*wall*Smooth(-3,2,along)*(1-Smooth(4,21,along));
        }
        float branch=across+side*(i==0?57.f:-62.f);
        if (i==1)
        {
            // 侧谷入口开阔，越往里两侧岩壁越高，尽头封闭，需原路撤回。
            float banks=Smooth(5,10,fabsf(branch))*(1-Smooth(11,17,fabsf(branch)));
            float back=Smooth(-3,1,along)*(1-Smooth(11,17,fabsf(branch)));
            relief+=16*fmaxf(banks*Smooth(-30,-9,along),back)*(1-Smooth(2,17,along));
        }
        else
        {
            relief-=(18+mountain)*(1-Smooth(7,15,fabsf(branch)))*Smooth(-10,-5,along)*(1-Smooth(3,9,along));
        }
    }
    return relief;
}

// 从上游湿地沿溪谷流入林下池塘。地形、水面、动物和小地图使用相同的横断面。
struct WaterSection
{
    float x=0,level=0,width=0,marsh=0;
};
static constexpr float springDistance[]={72,83,92,99,106};
static WaterSection WaterAt(float z)
{
    float s=startZ-z,end=springDistance[mountain];
    if (s<12 || s>end+8) { return {}; }
    constexpr float ponds[]={5.4f,6.6f,3.8f,5.f,4.f},bogs[]={4.9f,6.f,3.f,6.8f,3.3f};
    constexpr float rise[]={7.4f,13.f,14.f,17.f,20.f};
    float side=mountain%2?-1.f:1.f;
    float x=MassifOffset(mountain,z)+side*(9+2.2f*sinf(.16f*s+mountain)+1.3f*sinf(.31f*s));
    float pond=1-Smooth(1,10,fabsf(s-30));
    float marsh=1-Smooth(2,10,fabsf(s-end+10));
    float width=1.35f+.28f*sinf(.54f*s+mountain)+ponds[mountain]*pond+bogs[mountain]*marsh;
    float level=2.15f+.47f*mountain+rise[mountain]*Smooth(39,end-18,s);
    return {x,level,width,marsh};
}
static bool InWater(float x,float z,float margin=0)
{
    WaterSection w=WaterAt(z);
    return w.width>0 && startZ-z>19 && startZ-z<springDistance[mountain] && fabsf(x-w.x)<w.width+margin;
}

// 开场雪坡、狭窄鞍部和终点平台。山脊两边快速下降到云层以下。
static float Height(float x,float z)
{
    float trail=Trail(z);
    // 保留各山原有剖面，把狭窄山脊展开成两侧均可探索的山坡。
    // float d=fabsf(x-trail);
    float lateral=fabsf(x-trail);
    float d=lateral*.115f;
    // 用路线坐标确定山势，世界坐标保留脚下积雪的细节密度。
    const auto& profile=profiles[mountain];
    float s=startZ-z;
    float t=Clamp((s-13)/(profile.length-13),0,1);
    // 原山脊高度只覆盖固定长度的短场景。
    // float crest=18*Smooth(-30,12,-z)+10*Smooth(22,53,-z)+6*Smooth(66,92,-z);
    /* 旧山势按同一剖面拉伸，各山缺乏区别。
    float route=startZ+(z-startZ)/Stretch();
    float crest=Stretch()*(.215f*(startZ-route)+16*Smooth(-23,12,-route)
        +10*Smooth(22,53,-route)+8*Smooth(66,92,-route)+4*Smooth(99,106,-route));
    if (route<-106) { crest=Stretch()*65.95f-(WorldZ(-106)-z)*1.55f; }
    float edge=fmaxf(0,d-4-2*sinf(z*.14f));
    float drop=edge*edge/(edge+9)*1.35f;
    */
    float shape=.55f*t+.45f*t*t;
    float edge=fmaxf(0,d-5-1.6f*sinf(s*.095f));
    float drop=edge*edge/(edge+9)*1.35f;
    float flank=Smooth(3,25,d)*(1-Smooth(.70f,.98f,t));
    switch (mountain)
    {
        case 0: // 杉林山谷，两侧圆缓的小丘
            drop=drop*.48f-flank*(10+7*sinf(s*.07f+x*.09f));
            break;
        case 1: // 宽阔的台地，中段有一片平缓草甸
            shape=.49f*t+.24f*Smooth(.11f,.35f,t)+.27f*Smooth(.64f,1,t);
            drop=drop*.65f*Smooth(13,46,d);
            break;
        case 2: // 两侧陡峭岩壁，出峡谷后转为开阔雪坡
            shape=.62f*t+.38f*Smooth(.32f,.83f,t);
            drop-=Smooth(5,13,d)*(1-Smooth(19,50,d))*(28+10*Noise(x*.08f,z*.06f))*(1-Smooth(.49f,.74f,t));
            break;
        case 3: // 左侧是岩壁，右侧是深谷
            shape=.7f*t+.3f*Smooth(.52f,.88f,t);
            drop=x<trail?drop*.36f-38*flank:drop*2.4f;
            break;
        case 4: // 逐渐收窄的刃脊和最后一段陡坡
            shape=.67f*t+.13f*Smooth(.25f,.48f,t)+.2f*Smooth(.76f,1,t);
            drop=drop*2.1f+Smooth(2,17,d)*t*15;
            break;
    }
    // 两侧缓坡、支脊和外缘陡壁，接近峰顶才收束。
    float rim=94+9*sinf(s*.037f+mountain)-36*Smooth(.79f,1,t);
    drop+=2.1f*fmaxf(0,lateral-rim)+lateral*.38f*Smooth(.76f,1,t);
    float crest=profile.rise*shape-fmaxf(0,s-profile.length)*1.55f;
    crest+=PassTerrain(x,s,profile.length);
    crest+=(7*Noise(x*.033f,s*.024f)+4*sinf(x*.11f+s*.028f))*Smooth(18,53,s)*(1-Smooth(.81f,1,t));
    // float rough=Smooth(2,16,d);
    float rough=.32f*Smooth(3,26,lateral);
    float y=crest-drop+(.52f+rough*3)*Noise(x*.19f,z*.16f)
        +.19f*Noise(x*.53f,z*.68f)+.065f*Noise(x*1.3f,z*1.6f)
        +.085f*sinf(z*3+.8f*x+Noise(x*.6f,z)*2);
    // 山脚步道平缓，越过林线逐步恢复原有岩雪起伏。
    float rugged=Smooth(profile.woods-.17f,profile.woods+.04f,shape);
    y=Lerp(crest-drop,y,.22f+.78f*fmaxf(rugged,Smooth(1,6,d)));
    // 旧远山过渡以固定坐标为中心，长路线会被远山覆盖。
    // y-=fmaxf(0,z-36)*.95f+fmaxf(0,-z-114)*1.15f;
    // float r=hypotf(x,z+40);
    float plaza=Smooth(12,23,hypotf(x,s));
    y=Lerp(.035f*Noise(x*.43f,z*.43f),y,plaza);
    y-=fmaxf(0,z-36)*.95f;
    WaterSection water=WaterAt(z);
    if (water.width>0)
    {
        float edge=fabsf(x-water.x)-water.width;
        if (edge<8)
        {
            // 河床两侧抬成缓岸，潭底可涉水，沼泽中夹杂露出水面的泥洲。
            float ends=Smooth(17,21,s)*(1-Smooth(springDistance[mountain]-3,springDistance[mountain]+2,s));
            float bed=.52f*Clamp(edge,-1.2f,1.2f)+.07f*Noise(x*1.4f,z*.95f);
            bed+=water.marsh*(.31f+.59f*Noise(x*.43f,z*.57f));
            float shore=water.level+Lerp(.65f,bed,ends);
            float blend=Smooth(12,18,s)*(1-Smooth(springDistance[mountain]+1,springDistance[mountain]+8,s));
            y=Lerp(y,shore,blend*(1-Smooth(1.65f,8,edge)));
        }
    }
    // 远山过渡随弯曲的山体移动，避免吞掉偏移后的峰顶。
    // float r=hypotf(x,fmaxf(0,fabsf(z-WorldZ(-40))-64*(Stretch()-1)));
    float r=hypotf(x-MassifOffset(mountain,z),fmaxf(0,fmaxf(-s,s-profile.length)));
    if (r<112) { return y; }

    // 远景用多尺度山脊噪声和错落的主峰，避免围成一圈等高的墙。
    float u=x+80*Noise(x/310,z/310)+mountain*35,v=z+95*Noise(z/370,x/370);
    float peaks=-235+135*Noise(u/440,v/440);
    for (Vector3 p : {Vector3{-390,235,-490},Vector3{320,145,-340},Vector3{76,312,-940},
                       Vector3{730,370,230},Vector3{-660,280,225},Vector3{35,180,650}})
    {
        peaks=fmaxf(peaks,p.y-.89f*hypotf(u-p.x,v-p.z));
    }
    // 远处网格较稀，滤掉小于网格间距的起伏，防止细节折叠成锯齿。
    float span=fmaxf(fabsf(x)-26,fabsf(z+40)-69);
    float spacing=.25f+.23f*powf(fmaxf(span,0.f),2.f/3.f);
    float detail=0;
    for (float s=280;s>6;s*=.49f)
    {
        // 旧版各层使用相同投影方向，容易形成连续直壁。
        // detail+=(.33f-fabsf(Noise(u/s,v/s)))*s*.78f;
        float weight=Smooth(.68f,1.8f,s/spacing);
        float ridge=Noise(u/s,v/s);
        detail+=(.33f-fabsf(ridge))*s*.78f*weight;
        float rotated=.8f*u-.6f*v;
        v=.6f*u+.8f*v;
        u=rotated;
    }
    return Lerp(y,peaks+detail+profile.rise*.52f,Smooth(112,305,r));
}

static float AltitudeFraction(float z)
{
    return Clamp(Height(Trail(z),z)/profiles[mountain].rise,0,1);
}

// 连续网格向外逐级放宽采样间距，近处保留风吹雪纹，远处延伸至数公里。
static float Axis(int i,int fine)
{
    float a=float(abs(i)),b=fmaxf(0,a-fine);
    return copysignf(a*.25f+b*b*b*.00046f,float(i));
}

// 加宽横向密集网格，避免偏移后的山峰仍使用远景稀疏三角面。
static float GroundX(int i)
{
    float outer=fmaxf(0,fabsf(float(i))-245);
    return Axis(i,245)*3.8f+copysignf(.0058f*outer*outer*outer,float(i));
}

// 营地和林带内用实际地形顶点插值，草根和动物脚掌都能贴合曲折的坡面。
static float forestGrid[553][491];
static float SurfaceAt(float x,float z,Vector3& slope)
{
    float dx=GroundX(1),dz=.25f*Stretch();
    float u=x/dx+245,v=(z-WorldZ(-40))/dz+276;
    if (u<0 || u>=490 || v<0 || v>=552) { slope={}; return Height(x,z); }
    int i=int(u),j=int(v),step=1;
    if (u-i+v-j>1) { i++; j++; step=-1; }
    float h=forestGrid[j][i];
    slope={(forestGrid[j][i+step]-h)/(step*dx),0,(forestGrid[j+step][i]-h)/(step*dz)};
    return h+(u-i)*dx*slope.x+(v-j)*dz*slope.z;
}

// 保留现有合批网格，只记录每块地形或物体在缓冲区中的连续范围。
struct DrawPart
{
    BoundingBox bounds;
    int first,count;
    int farFirst=-1,farCount=0;
    float farDistance=0;
};
static std::vector<std::vector<DrawPart>> meshParts;
static void IncludePoint(BoundingBox& box,Vector3 p)
{
    box.min=Vector3Min(box.min,p);
    box.max=Vector3Max(box.max,p);
}

// 与当前渲染目标使用同一个视图投影矩阵，兼容窗口比例、视场角及渲染缩放。
static Vector4 planes[6];
static void UpdateFrustum(Matrix m)
{
    Vector4 rows[]={{m.m0,m.m4,m.m8,m.m12},{m.m1,m.m5,m.m9,m.m13},{m.m2,m.m6,m.m10,m.m14}};
    for (int i=0;i<6;i++)
    {
        Vector4 r=rows[i/2];
        float sign=i%2?-1.f:1.f;
        planes[i]={m.m3+sign*r.x,m.m7+sign*r.y,m.m11+sign*r.z,m.m15+sign*r.w};
    }
}
static bool InFrustum(const BoundingBox& box)
{
    // 只有包围盒整体落在某个平面外才剔除，保留穿过画面边缘的物体。
    for (const auto& p:planes)
    {
        float d=p.x*(p.x>=0?box.max.x:box.min.x)+p.y*(p.y>=0?box.max.y:box.min.y)
               +p.z*(p.z>=0?box.max.z:box.min.z)+p.w;
        if (d<-.001f) { return false; }
    }
    return true;
}

// 远近两套索引共用同一张地形顶点表。
static constexpr int groundSide=221,groundTile=10;
static Mesh Ground(int ix,int iz)
{
    // constexpr int n=221;
    constexpr int n=groundSide;
    Mesh m={};
    m.vertexCount=n*n;
    m.triangleCount=(n-1)*(n-1)*2;
    m.vertices=(float*)MemAlloc(m.vertexCount*12);
    m.normals=(float*)MemAlloc(m.vertexCount*12);
    m.texcoords=(float*)MemAlloc(m.vertexCount*8);
    m.indices=(unsigned short*)MemAlloc(m.triangleCount*6);
    // 重用相邻点的高度，额外采样一圈来保持分块接缝处的法线相同。
    constexpr int stride=n+2;
    std::vector<float> elevations(stride*stride);
    for (int j=-1;j<=n;j++)
    {
        float z=WorldZ(Axis(iz+j,276)-40);
        for (int i=-1;i<=n;i++)
        {
            elevations[(j+1)*stride+i+1]=Height(GroundX(ix+i),z);
        }
    }
    int k=0;
    for (int j=0;j<n;j++)
    {
        for (int i=0;i<n;i++)
        {
            int a=ix+i,b=iz+j,h=j*n+i;
            // float x=Axis(a,105),z=WorldZ(Axis(b,276)-40);
            // float l=Axis(a-1,105),r=Axis(a+1,105),t=WorldZ(Axis(b-1,276)-40),f=WorldZ(Axis(b+1,276)-40);
            float x=GroundX(a),z=WorldZ(Axis(b,276)-40);
            float l=GroundX(a-1),r=GroundX(a+1),t=WorldZ(Axis(b-1,276)-40),f=WorldZ(Axis(b+1,276)-40);
            int c=(j+1)*stride+i+1;
            Vector3 pos{x,elevations[c],z};
            if (abs(a)<=245 && abs(b)<=276) { forestGrid[b+276][a+245]=pos.y; }
            // 有符号的横向距离用于绘制沿山势弯曲的步道。
            m.texcoords[h*2]=x-Trail(z);
            m.texcoords[h*2+1]=0;
            // Vector3 normal=Vector3Normalize({(Height(l,z)-Height(r,z))/(r-l),1,(Height(x,t)-Height(x,f))/(f-t)});
            Vector3 normal=Vector3Normalize({(elevations[c-1]-elevations[c+1])/(r-l),1,
                                            (elevations[c-stride]-elevations[c+stride])/(f-t)});
            memcpy(m.vertices+3*h,&pos,12);
            memcpy(m.normals+3*h,&normal,12);
            /* 原逐行索引改为按块连续排列，顶点和三角形形状不变。
            if (i<n-1 && j<n-1)
            {
                for (int index : {h,h+n,h+1,h+1,h+n,h+n+1}) { m.indices[k++]=(unsigned short)index; }
            }
            */
        }
    }
    // constexpr int tile=10;
    constexpr int tile=groundTile;
    static_assert((n-1)%tile==0);
    static_assert(groundTile%2==0);
    auto& parts=meshParts.emplace_back();
    for (int z=0;z<n-1;z+=tile)
    {
        for (int x=0;x<n-1;x+=tile)
        {
            int first=k;
            BoundingBox box{};
            for (int j=0;j<=tile;j++)
            {
                for (int i=0;i<=tile;i++)
                {
                    int h=(z+j)*n+x+i;
                    Vector3 p{m.vertices[3*h],m.vertices[3*h+1],m.vertices[3*h+2]};
                    if (!i && !j) { box={p,p}; }
                    else { IncludePoint(box,p); }
                    if (i==tile || j==tile) { continue; }
                    for (int index:{h,h+n,h+1,h+1,h+n,h+n+1}) { m.indices[k++]=(unsigned short)index; }
                }
            }
            parts.push_back({box,first,k-first});
        }
    }
    // UploadMesh(&m,false); // 全山统一上传，避免每块再占一份显存。
    return m;
}

struct Obstacle { float x,z,r; };
static std::vector<Obstacle> rocks;
// 地图复用实际生成坐标，避免把树、路标和建筑的碰撞体都画成石头。
static std::vector<Vector3> trees,posts;
static Vector3 mapCamp,mapHouse;
static size_t mapRockCount=0;
static std::vector<Rectangle> baseFootprints;
static std::vector<Vector3> points,normals;
static std::vector<Vector2> plantUV;
static std::vector<DrawPart> objectParts;
static void FinishObject()
{
    int start=objectParts.empty()?0:objectParts.back().first+objectParts.back().count;
    int end=int(points.size());
    if (start==end) { return; }
    BoundingBox box{points[start],points[start]};
    for (int i=start+1;i<end;i++) { IncludePoint(box,points[i]); }
    objectParts.push_back({box,start,end-start});
}

static void Face(Vector3 a,Vector3 b,Vector3 c)
{
    Vector3 normal=Vector3Normalize(Vector3CrossProduct(b-a,c-a));
    for (Vector3 p : {a,b,c}) { points.push_back(p); normals.push_back(normal); }
}

static Mesh FinishMesh()
{
    FinishObject();
    meshParts.emplace_back().swap(objectParts);
    Mesh m={};
    m.vertexCount=int(points.size());
    m.triangleCount=m.vertexCount/3;
    m.vertices=(float*)MemAlloc(m.vertexCount*12);
    m.normals=(float*)MemAlloc(m.vertexCount*12);
    memcpy(m.vertices,points.data(),m.vertexCount*12);
    memcpy(m.normals,normals.data(),m.vertexCount*12);
    if (!plantUV.empty())
    {
        m.texcoords=(float*)MemAlloc(m.vertexCount*sizeof(Vector2));
        memcpy(m.texcoords,plantUV.data(),m.vertexCount*sizeof(Vector2));
        plantUV.clear();
    }
    points.clear();
    normals.clear();
    // UploadMesh(&m,false); // 和地形共用缓冲区。
    return m;
}

// 水面延伸到岸内，由地形自然遮住边缘。UV 记录横向位置和湿地权重。
static Mesh Creek()
{
    for (int i=0;i<int(springDistance[mountain]-18)*2+2;i++)
    {
        float z=startZ-18-i*.5f;
        auto a=WaterAt(z),b=WaterAt(z-.5f);
        float r=a.width+1.25f,t=b.width+1.25f;
        Vector3 left{a.x-r,a.level,z},right{a.x+r,a.level,z};
        Vector3 nextL{b.x-t,b.level,z-.5f},nextR{b.x+t,b.level,z-.5f};
        Face(left,right,nextL); Face(right,nextR,nextL);
        float u=r/a.width,v=t/b.width;
        plantUV.insert(plantUV.end(),{{-u,a.marsh},{u,a.marsh},{-v,b.marsh},
                                      {u,a.marsh},{v,b.marsh},{-v,b.marsh}});
        if (i%10==9) { FinishObject(); }
    }
    return FinishMesh();
}

// 不规则断面、倾斜的顶层与埋入雪下的底部，成簇散布在路径两侧。
static void Boulder(float x,float z,float r)
{
    if (r>.55f && InWater(x,z,r*.75f)) { return; }
    float y=Height(x,z)-r*.15f, angle=Random01()*6.28f;
    float tall=r*(.45f+Random01()*1.16f),lean=Random01()*.53f-.26f;
    Vector3 ring[4][8];
    for (int i=0;i<8;i++)
    {
        float a=angle+(i+.36f*Random01())*PI/4;
        float dx=cosf(a)*r*(.77f+.36f*Random01()),dz=sinf(a)*r*.83f;
        for (int j=0;j<4;j++)
        {
            const float scale[]={.88f,1,.86f,.49f},level[]={-1.6f,.2f,.73f,1};
            float w=scale[j]*(.8f+.32f*Random01());
            ring[j][i]={x+dx*w+lean*r*level[j],y+level[j]*tall+lean*dx+Random01()*tall*.12f,z+dz*w};
        }
    }
    // 碎石沿用原有采样和随机序列，避免改变后续树石与动物栖息地的位置。
    int stride=r<.25f?2:1;
    // for (int i=0;i<8;i++)
    for (int i=0;i<8;i+=stride)
    {
        // int k=(i+1)%8;
        int k=(i+stride)%8;
        if (r<.5f)
        {
            Face(ring[0][i],ring[1][i],ring[0][k]);
            Face(ring[0][k],ring[1][i],ring[1][k]);
            Face(ring[1][k],ring[1][i],{x+lean*r,y+tall*1.12f,z});
            continue;
        }
        for (int j=0;j<3;j++)
        {
            Face(ring[j][i],ring[j+1][i],ring[j][k]);
            Face(ring[j][k],ring[j+1][i],ring[j+1][k]);
        }
        Face(ring[3][k],ring[3][i],{x+lean*r,y+tall*1.12f,z});
    }
    FinishObject();
    if (r>.26f) { rocks.push_back({x,z,r*.92f+.23f}); }
}

static Mesh Scree()
{
    for (int i=0;i<int(520*Stretch());i++)
    {
        float z=WorldZ(Random01()*158-118),side=Random01()<.5f?-1.f:1.f;
        // 打散山道两侧连续的石墙，留出横穿和绕行的空隙。
        // float d=3.5f+Random01()*19, x=Trail(z)+side*d;
        // float d=3.5f+Random01()*32, x=Trail(z)+side*d;
        float d=3.5f+Random01()*86, x=Trail(z)+side*d;
        if (z>startZ-20 && d<18) { continue; }
        if (startZ-z<profiles[mountain].length*.4f && Random01()<(mountain==2?.42f:.88f)) { continue; }
        // 弯道内侧留出可通行的雪道，避免岩石圆形碰撞区截断路线。
        float r=fminf((d-1.45f)*.65f,.42f+Random01()*3.6f);
        if (z<WorldZ(-91) && z>WorldZ(-106) && side>0 && d<10) { continue; }
        Boulder(x,z,r);
        for (int j=0;j<6;j++)
        {
            float px=x+(Random01()-.5f)*r*4,pz=z+(Random01()-.5f)*r*4;
            float size=r*(.035f+Random01()*.24f);
            if (fabsf(px-Trail(pz))>1.65f+size*1.5f) { Boulder(px,pz,size); }
        }
    }
    // 主脊上保留可左右绕开的独立岩块，避免整段形成笔直的无障碍通道。
    for (float z=startZ-40;z>WorldZ(-106)+18;z-=22+Random01()*23)
    {
        if (fabsf(z-WorldZ(-46))<6 || fabsf(z-WorldZ(-98))<6) { continue; }
        float level=AltitudeFraction(z);
        if (fabsf(level-profiles[mountain].snow)<.03f || fabsf(level-profiles[mountain].woods)<.03f) { continue; }
        Boulder(Trail(z)+Random01()*2-1,z,.48f+Random01()*.5f);
    }
    for (int i=0;i<690;i++)
    {
        float z=WorldZ(Random01()*144-110);
        if (z>startZ-17) { continue; }
        // Boulder(Trail(z)+Random01()*9-4.5f,z,.04f+Random01()*.15f);
        Boulder(Trail(z)+Random01()*156-78,z,.04f+Random01()*.15f);
    }
    return FinishMesh();
}
// 由下到上的两圈顶点，编号按 XZ 平面的正角度排列。
static void Block(Vector3 p,float w,float h,float d,float top=1)
{
    Vector3 a[4],b[4];
    for (int i=0;i<4;i++)
    {
        Vector3 offset{(i==0||i==3)?-w:w,0,i<2?-d:d};
        a[i]=p+offset;
        b[i]=p+offset*top+Vector3{0,h,0};
    }
    for (int i=0;i<4;i++)
    {
        int k=(i+1)%4;
        Face(a[i],b[i],a[k]); Face(a[k],b[i],b[k]);
    }
    Face(b[0],b[2],b[1]); Face(b[0],b[3],b[2]);
    FinishObject();
}

static void Landmarks(std::vector<Mesh>& meshes,std::vector<int>& kinds)
{
    mapRockCount=rocks.size();
    float hz=WorldZ(-98),x=Trail(hz)+4;
    Vector3 house{x,Height(x,hz)-.75f,hz};
    mapHouse=house;
    Block(house,2.56f,3.35f,1.95f);
    Block(house+Vector3{0,3.35f,0},2.94f,1.3f,2.32f,.4f);
    Block(house+Vector3{1.52f,3,-.65f},.24f,1.94f,.26f);
    rocks.push_back({x,hz,3.16f});
    meshes.push_back(FinishMesh()); kinds.push_back(1);

    Block(house+Vector3{-.83f,.4f,1.97f},.57f,2.31f,.05f);
    Block(house+Vector3{1.14f,1.42f,1.97f},.69f,1.05f,.05f);
    Vector3 camp{Trail(WorldZ(-46))-3.1f,0,WorldZ(-46)};
    camp.y=Height(camp.x,camp.z)-.34f;
    rocks.push_back({camp.x,camp.z,1.55f});
    posts.clear();
    mapCamp=camp;
    // 只在主脊首次越过林线、雪线处各留一面路旗。
    // for (int j=0;j<int(10*Stretch());j++)
    for (int j=0;j<2;j++)
    {
        // float z=17.f-12*j;
        // if (j==0) { continue; }
        float level=j?profiles[mountain].snow:profiles[mountain].woods;
        float z=startZ;
        while (z>WorldZ(-106) && AltitudeFraction(z)<level) { z-=.5f; }
        Vector3 p{Trail(z)+(j%2?1.85f:-1.85f),0,z};
        p.y=Height(p.x,z)-.24f;
        Block(p,.047f,1.96f,.047f);
        posts.push_back(p);
        rocks.push_back({p.x,p.z,.23f});
    }
    float end=WorldZ(-106);
    Vector3 summit{Trail(end),Height(Trail(end),end)-.3f,end};
    Block(summit,.07f,4,.07f);
    meshes.push_back(FinishMesh()); kinds.push_back(2);
    Block(summit+Vector3{.85f,2.8f,0},.85f,.86f,.035f);
    for (Vector3 p : posts)
    {
        Block(p+Vector3{.19f,1.58f,0},.25f,.18f,.055f);
        Block(p+Vector3{0,1.22f,0},.052f,.12f,.052f);
    }
    Block(camp,1.23f,.86f,1.57f,.83f);
    Block(camp+Vector3{0,.86f,0},1.02f,.89f,1.3f,.19f);
    meshes.push_back(FinishMesh()); kinds.push_back(3);
    for (int j=0;j<2;j++)
    {
        Block(house+Vector3{.85f+j*.58f,1.52f,2.04f},.25f,.84f,.02f);
    }
    meshes.push_back(FinishMesh()); kinds.push_back(4);
}

// 山脚游客站、登山门、长椅与木栏围出出发场地。
static void Trailhead(std::vector<Mesh>& meshes,std::vector<int>& kinds)
{
    baseFootprints.clear();
    auto wood=[](float x,float y,float z,float w,float h,float d)
    {
        Block({x,y,startZ+z},w,h,d);
        baseFootprints.push_back({x-w,startZ+z-d,2*w,2*d});
    };
    wood(-7,-.22f,-4,2.65f,3.2f,2.4f);
    rocks.push_back({-7,startZ-4,3.48f});
    for (float side:{-1.f,1.f})
    {
        wood(side*2.55f,-.18f,-10,.18f,3.85f,.18f);
        rocks.push_back({side*2.55f,startZ-10,.47f});
        for (int j=0;j<5;j++)
        {
            wood(side*3.05f,-.15f,-11-1.7f*j,.075f,1.08f,.075f);
        }
        for (float h:{.34f,.78f}) { wood(side*3.05f,h,-14.4f,.056f,.09f,3.45f); }
        float x=side*4.5f;
        for (float dz:{1.2f,2.8f})
        {
            wood(x,-.1f,dz,.25f,.57f,.08f);
            wood(x+side*.25f,0,dz,.055f,.96f,.07f);
            rocks.push_back({x,startZ+dz,.64f});
        }
        for (int j=0;j<3;j++) { wood(x+side*(j-1)*.19f,.46f,2,.084f,.065f,1.1f); }
        wood(x+side*.26f,.69f,2,.05f,.24f,1.1f);
    }
    wood(0,3.18f,-10,3.34f,.32f,.28f);
    wood(0,2.68f,-10,1.47f,.57f,.14f);
    wood(5.4f,0,-5,.1f,2.25f,.1f);
    wood(5.4f,1.1f,-5,1.15f,1.1f,.08f);
    rocks.push_back({5.4f,startZ-5,1.34f});
    meshes.push_back(FinishMesh()); kinds.push_back(2);
    Block({-7,2.97f,startZ-4},3.12f,1.56f,2.84f,.25f);
    wood(-7,.01f,-1.54f,.54f,2.22f,.07f);
    wood(0,3.53f,-10,3.49f,.16f,.44f);
    meshes.push_back(FinishMesh()); kinds.push_back(7);
    for (float x:{-8.65f,-5.35f}) { wood(x,1.12f,-1.56f,.57f,1.03f,.06f); }
    for (float z:{-5.1f,-3.1f}) { wood(-4.32f,1.1f,z,.045f,1,.58f); }
    meshes.push_back(FinishMesh()); kinds.push_back(4);
    // 入口横梁上以短条标记山峰序号。
    for (int j=0;j<=mountain;j++) { wood((j-mountain*.5f)*.34f,2.79f,-9.84f,.078f,.31f,.035f); }
    wood(5.4f,1.89f,-4.9f,1,.15f,.035f);
    for (int j=0;j<3;j++) { wood(5.2f,1.3f+j*.16f,-4.9f,.73f-j*.14f,.03f,.035f); }
    meshes.push_back(FinishMesh()); kinds.push_back(3);
}

// 叶片沿用双面网格。UV 的 X 是离根部的高度，Y 区分草叶、灌木、花瓣和枝干。
static void PlantFace(Vector3 a,Vector3 b,Vector3 c,float ground,float material)
{
    Face(a,b,c);
    Face(b,a,c);
    for (Vector3 v:{a,b,c,b,a,c}) { plantUV.push_back({fmaxf(0,v.y-ground),material}); }
}

static std::vector<Vector3> plantRoots;
static void Undergrowth(Vector3 p,bool bush,bool bloom,float height)
{
    plantRoots.push_back(p);
    float h=height*(.8f+.4f*Random01()),angle=Random01()*2*PI;
    Vector3 root=p-Vector3{0,.1f,0};
    for (int i=0;i<(bush?6:5);i++)
    {
        float a=angle+i*2.4f;
        Vector3 out{cosf(a),0,sinf(a)},side{-out.z,0,out.x};
        Vector3 tip=p+out*(h*(bush?.49f:.38f))+Vector3{0,h*(.53f+.47f*Random01()),0};
        Vector3 edge=side*(bush?.019f:.028f);
        PlantFace(root-edge,root+edge,tip,p.y,bush?3.f:0.f);
        if (bush)
        {
            // 侧枝上长出三层错开的宽叶，灌木中心保留空隙。
            for (int j=0;j<3;j++)
            {
                Vector3 stem=Vector3Lerp(p,tip,.27f+.24f*j);
                Vector3 mid=stem+(out*.105f+side*(j==1?-.135f:.135f)+Vector3{0,.12f,0})*h;
                Vector3 wing=(out-side*(j==1?-1.f:1.f))*(h*.097f);
                PlantFace(stem,mid-wing,mid+wing,p.y,1);
                PlantFace(mid-wing,mid+(mid-stem)*.86f-Vector3{0,.09f*h,0},mid+wing,p.y,1);
            }
        }
    }
    if (bloom)
    {
        Vector3 bud=p+Vector3{.07f,h*1.08f,.03f};
        Vector3 width{.012f,0,0};
        PlantFace(root-width,root+width,bud,p.y,3);
        for (int i=0;i<5;i++)
        {
            float a=angle+i*2*PI/5;
            Vector3 petal=bud+Vector3{cosf(a)*.066f,.029f,sinf(a)*.066f};
            Vector3 side{-sinf(a)*.036f,0,cosf(a)*.036f};
            PlantFace(bud,petal-side,petal+side,p.y,2);
        }
    }
}

struct GrazingPatch { Vector3 pos; float ready=0; };
static std::vector<GrazingPatch> pasture;

// 只保存每束草的根、地面坡度、高度和最远显示距离。叶片在顶点着色器中展开。
struct GrassSeed { Vector3 root,slope; float height,range; };
static std::vector<GrassSeed> grassSeeds;
static std::vector<DrawPart> grassTiles;

// 花色按小片分布，在草尖以上露出花瓣，保留大片纯草地。
static void MeadowFlowers(Vector3 center,float height)
{
    float material=6.f+int(Random01()*3.99f);
    for (int i=0;i<8;i++)
    {
        float x=center.x+(Random01()-.5f)*1.85f,z=center.z+(Random01()-.5f)*1.85f;
        Vector3 slope;
        float y=SurfaceAt(x,z,slope);
        if (InWater(x,z) || Vector3LengthSqr(slope)>1.15f || fabsf(y-center.y)>.65f) { continue; }
        if (hypotf(x,z-startZ)<6.8f || (startZ-z<19 && fabsf(x-Trail(z))<1.35f)) { continue; }
        Vector3 root{x,y-.055f,z},bud{x+.045f,y+height*(1.25f+.52f*Random01()),z};
        Vector3 stem{.013f,0,.008f};
        PlantFace(root-stem,root+stem,bud,y,3);
        for (int j=0;j<5;j++)
        {
            float a=i+j*2*PI/5;
            Vector3 petal=bud+Vector3{cosf(a)*.057f,.024f,sinf(a)*.057f};
            Vector3 edge{-sinf(a)*.031f,0,cosf(a)*.031f};
            PlantFace(bud,petal-edge,petal+edge,y,material);
        }
    }
    FinishObject();
}

// 保留原有花草、灌木和湿地植被，在林带下铺连续草甸。每四米一块参与视锥剔除。
static void GroundCover(float bladeHeight)
{
    pasture.clear();
    const auto& profile=profiles[mountain];
    /* 原先每块仅有几十束低草，每束三片三角叶，坡面留白过多。
    constexpr int density[]={44,52,32,41,28};
    for (float s=10;s<profile.length*(profile.woods+.2f);s+=4)
    {
        float center=MassifOffset(mountain,startZ-s);
        for (int cell=-21;cell<21;cell++)
        {
            float left=center+cell*4;
            float lush=.76f+.38f*Noise(left*.083f,s*.077f);
            int count=int(density[mountain]*lush);
            bool first=true;
            for (int i=0;i<count;i++)
            {
                float x=left+4*Random01(),z=startZ-s-4*Random01();
                if (z>startZ-19 && fabsf(x)<1.75f) { continue; }
                Vector3 slope;
                float y=SurfaceAt(x,z,slope);
                if (y<-7 || Vector3LengthSqr(slope)>1.26f || InWater(x,z)) { continue; }
                float growth=1-Smooth(profile.snow-.23f,profile.snow-.08f,y/profile.rise);
                if (Random01()>growth) { continue; }
                Vector3 root{x,y-.055f,z};
                if (first)
                {
                    pasture.push_back({{x,y,z}});
                    first=false;
                }
                if (i%5==0) { plantRoots.push_back(root); }
                float h=bladeHeight*(.66f+.85f*Random01())*(.6f+.5f*lush)*growth;
                float angle=Random01()*2*PI;
                for (int k=0;k<3;k++)
                {
                    float a=angle+k*2.1f;
                    Vector3 outward{cosf(a),0,sinf(a)},side{-outward.z*.043f,0,outward.x*.043f};
                    Vector3 tip=root+outward*h*(.29f+.17f*k)+Vector3{.025f,h*(1-.16f*k),0};
                    PlantFace(root-side,root+side,tip,y,0);
                }
            }
            if (first) { continue; }
            FinishObject();
            auto& box=objectParts.back().bounds;
            box.min-=Vector3{.85f,.4f,.85f}; box.max+=Vector3{.85f,0,.85f};
        }
    }
    */
    grassSeeds.clear();
    grassTiles.clear();
    constexpr int rows[]={18,21,15,18,14};
    int n=rows[mountain];
    // 分层抖动采样，压低纯随机分布造成的空洞。越过旧的纵深边界后仍按实际海拔生长。
    float length=profile.length*(profile.snow+.16f);
    grassSeeds.reserve(size_t((length+22)*11*n*n));
    for (float s=-22;s<length;s+=4)
    {
        float center=MassifOffset(mountain,startZ-s-2);
        for (int cell=-22;cell<22;cell++)
        {
            float left=center+cell*4;
            int first=int(grassSeeds.size());
            BoundingBox box{};
            int offset=int(Random01()*n*n);
            for (int i=0;i<n*n;i++)
            {
                // 同一块中远景仍均匀取样，不沿行列依次消失。
                int k=(i*137+offset)%(n*n);
                float x=left+4*(k%n+.08f+.84f*Random01())/n;
                float z=startZ-s-4*(k/n+.08f+.84f*Random01())/n;
                float fromCamp=hypotf(x,z-startZ);
                bool insideHut=x>-10.2f && x<-3.9f && z>startZ-7 && z<startZ-.8f;
                if (fromCamp<6.5f || insideHut || InWater(x,z,.05f)) { continue; }
                float verge=1;
                if (fromCamp<25)
                {
                    float path=fabsf(x-Trail(z))+.21f*Noise(x*.9f,z*.8f);
                    verge=Lerp(Smooth(.89f,1.73f,path),1,Smooth(15,25,fromCamp));
                    if (verge<.06f) { continue; }
                }
                Vector3 slope;
                float y=SurfaceAt(x,z,slope);
                if (y<-7 || Vector3LengthSqr(slope)>1.45f) { continue; }
                float growth=verge*(1-Smooth(profile.snow-.22f,profile.snow-.065f,y/profile.rise));
                // 侧坡、营地背面和高海拔过渡区逐渐稀疏，避免整齐的矩形边界。
                growth*=(1-Smooth(77,88,fabsf(x-center)))*Smooth(-22,-14,startZ-z);
                growth*=1-Smooth(length-12,length,startZ-z);
                if (growth<.04f || Random01()>growth) { continue; }
                float lush=Noise(x*.16f,z*.16f);
                float h=bladeHeight*(1.07f+.29f*lush)*(.73f+.57f*Random01())*(.45f+.55f*growth);
                Vector3 root{x,y-.028f,z};
                if (int(grassSeeds.size())==first)
                {
                    pasture.push_back({{x,y,z}});
                    box={root,root};
                }
                else { IncludePoint(box,root); }
                if (i%26==0) { plantRoots.push_back(root); }
                // 近、中、远三档保留同一批根的位置。每束单独渐隐，避免整块跳变。
                float range=i<n*n/7?68.f:i<n*n/2?39.f:20.f;
                grassSeeds.push_back({root,slope,h,range-4*Random01()});
            }
            int count=int(grassSeeds.size())-first;
            if (!count) { continue; }
            box.min-=Vector3{1,.5f,1}; box.max+=Vector3{1,1,1};
            grassTiles.push_back({box,first,count});
            if (count>n*n/2 && Random01()<(mountain==1?.32f:.14f))
            {
                MeadowFlowers(pasture.back().pos,bladeHeight);
            }
        }
    }
    // 湿地边缘长出成簇的香蒲。浅水中允许根部没入水下。
    for (int i=0;i<390;i++)
    {
        // 同一段河岸的几株香蒲放在一组，避免包围盒横跨整条河。
        float z=startZ-21-((i/6)+Random01())/65.f*(springDistance[mountain]-23);
        auto w=WaterAt(z);
        float x=w.x+((i/6)%2?1.f:-1.f)*(w.width+Random01()*1.65f-.58f);
        if (w.marsh>.45f && i%3==0) { x=w.x+Hash(i,53)*w.width; }
        Vector3 slope;
        float y=SurfaceAt(x,z,slope);
        if (y<w.level-.38f || y>w.level+.58f) { continue; }
        Vector3 root{x,y-.1f,z};
        plantRoots.push_back(root);
        float h=.61f+.52f*Random01()+w.marsh*.32f;
        for (int k=0;k<6;k++)
        {
            Vector3 dir{cosf(k*2.4f+i),0,sinf(k*2.4f+i)},side{-dir.z*.035f,0,dir.x*.035f};
            PlantFace(root-side,root+side,root+dir*.32f+Vector3{0,h*(.53f+.4f*Random01()),0},y,4);
        }
        Vector3 stem=root+Vector3{.07f,h,0},thin{.016f,0,.012f};
        PlantFace(root-thin,root+thin,stem,y,4);
        PlantFace(stem-thin*2,stem+thin*2,stem+Vector3{0,.22f,0},y,5);
        if (i%6==5)
        {
            FinishObject();
            auto& box=objectParts.back().bounds;
            box.min-=Vector3{1.45f,.65f,1.45f}; box.max+=Vector3{1.45f,0,1.45f};
        }
    }
    FinishObject();
}

static void Woodland(std::vector<Mesh>& meshes,std::vector<int>& kinds)
{
    plantRoots.clear();
    const auto& profile=profiles[mountain];
    trees.clear();
    std::vector<float> sizes;
    // 扩展林带，覆盖侧坡而非只在主脊两侧密集生成。
    // for (int i=0;i<profile.trees;i++)
    for (int i=0;i<profile.trees*2;i++)
    {
        float z=startZ+22-Random01()*(profile.length*.76f+22);
        // 基地外让树木自然散布，不再沿山道留出连续的空带。
        // float x=Trail(z)+(Random01()<.5f?-1:1)*(3.6f+Random01()*31);
        // float x=Trail(z)+(Random01()<.5f?-1:1)*((z>startZ-25?3.6f:0.f)+Random01()*31);
        float x=Trail(z)+(Random01()<.5f?-1:1)*((z>startZ-25?3.6f:0.f)+Random01()*87);
        if (!posts.empty() && hypotf(x-posts.front().x,z-posts.front().z)<2.5f) { continue; }
        float y=Height(x,z);
        if (hypotf(x,z-startZ)<13 || y/profile.rise>profile.woods || y<-13) { continue; }
        if (InWater(x,z,.6f)) { continue; }
        if (AltitudeFraction(z)>profile.woods+.12f) { continue; }
        if (fabsf(z-WorldZ(-46))<4 && fabsf(x-Trail(z)+3.1f)<3) { continue; }
        float h=(4.3f+Random01()*6.3f)*(1-.48f*Smooth(.1f,profile.woods,y/profile.rise));
        Vector3 p{x,y,z};
        trees.push_back(p); sizes.push_back(h);
        Block(p-Vector3{0,1.2f,0},h*.023f,h*.95f+1.2f,h*.023f,.35f);
        // 离开原有路线后也保留树干碰撞。
        // if (fabsf(x-Trail(z))<10) { rocks.push_back({x,z,h*.023f+.26f}); }
        rocks.push_back({x,z,h*.023f+.26f});
    }
    if (!trees.empty()) { meshes.push_back(FinishMesh()); kinds.push_back(2); }
    // 错开每一圈下垂的枝梢，避免整片树林呈规则圆锥。
    for (size_t i=0;i<trees.size();i++)
    {
        /* 原有树冠统一使用 7 层、每层 20 个点。按山脉区分树形并降低轮廓面数。
        float h=sizes[i],width=h*(mountain==0?.155f:.212f);
        for (int level=0;level<7;level++)
        {
            float u=level/7.f,r=width*(1-.83f*u);
            Vector3 p=trees[i]+Vector3{0,h*(.18f+.72f*u),0};
            Vector3 tip=p+Vector3{0,h*(.31f-.11f*u),0};
            Vector3 rim[20];
            for (int j=0;j<20;j++)
            {
                float a=j*PI*.1f+level*1.38f+i;
                float radius=r*(j%2?.56f:.9f+Random01()*.36f);
                rim[j]=p+Vector3{cosf(a)*radius,(j%2?.1f:-.13f*Random01())*r,sinf(a)*radius};
            }
            for (int j=0;j<20;j++)
            {
                Face(tip,rim[(j+1)%20],rim[j]);
                Face(p,rim[j],rim[(j+1)%20]);
            }
        }
        */
        constexpr float spread[]={.155f,.21f,.17f,.235f,.192f};
        constexpr int tiers[]={7,5,6,5,4};
        int levels=tiers[mountain],sides=mountain==0 || mountain==3?14:12;
        float h=sizes[i],width=h*spread[mountain];
        for (int level=0;level<levels;level++)
        {
            float u=float(level)/levels,r=width*(1-.84f*u);
            Vector3 p=trees[i]+Vector3{0,h*(.18f+.72f*u),0};
            Vector3 tip=p+Vector3{0,h*(.28f+.72f/levels-.19f*u),0};
            Vector3 rim[14];
            for (int j=0;j<sides;j++)
            {
                float a=j*(2*PI/sides)+level*1.38f+i;
                float radius=r*(j%2?.58f:.87f+Random01()*.36f);
                rim[j]=p+Vector3{cosf(a)*radius,(j%2?.1f:-.13f*Random01())*r,sinf(a)*radius};
            }
            for (int j=0;j<sides;j++)
            {
                Face(tip,rim[(j+1)%sides],rim[j]);
                Face(p,rim[j],rim[(j+1)%sides]);
            }
        }
        FinishObject();
    }
    if (!trees.empty()) { meshes.push_back(FinishMesh()); kinds.push_back(5); }

    /* 原有草束逐株散布，改为按生境成片生长，按片剔除。
    for (int i=0;i<5100;i++)
    {
        float z=startZ+9-Random01()*(profile.length*.67f+9);
        // float x=Trail(z)+(Random01()<.5f?-1:1)*(1.4f+Random01()*9);
        float x=Trail(z)+(Random01()<.5f?-1:1)*(1.4f+Random01()*74);
        float y=Height(x,z);
        if (y/profile.rise>profile.snow-.12f || hypotf(x,z-startZ)<7 || fabsf(x)<3.4f && z>startZ-19) { continue; }
        if (z>startZ-10 && x<-4) { continue; }
        Vector3 p{x,y-.075f,z};
        for (int j=0;j<4;j++)
        {
            float a=i+j*1.9f;
            Vector3 side{cosf(a)*.04f,0,sinf(a)*.04f};
            Vector3 top=p+side*3+Vector3{.04f,.18f+Random01()*.23f,0};
            Face(p-side,p+side,top); Face(p+side,p-side,top);
        }
        FinishObject();
    }
    */
    // 雾林多灌木、草甸多花、岩峡稀疏、秋林暖色、寒岭植株低矮。
    struct Growth { int patches; float grass,shrub,bushChance,bloomChance; };
    constexpr Growth plants[]={{1500,.32f,.79f,.25f,.2f},{1840,.42f,.58f,.07f,.54f},
        {1050,.28f,.6f,.18f,.17f},{1250,.34f,.72f,.28f,.21f},{970,.23f,.41f,.14f,.13f}};
    const Growth& g=plants[mountain];
    for (int i=0;i<g.patches;i++)
    {
        float s=Random01()*profile.length*(profile.woods+.18f);
        float x=MassifOffset(mountain,startZ-s)+(Random01()-.5f)*160;
        // 营地门口两侧留出草丛，让玩家离开广场就能遇到互动植被。
        if (i<78)
        {
            s=9+Random01()*24;
            x=(i%2?-1:1)*(1.7f+Random01()*7);
        }
        if (i<6)
        {
            s=21+Random01()*10;
            x=(i%2?-1:1)*(.52f+Random01()*.9f);
        }
        float z=startZ-s,y=Height(x,z);
        if (s<9 || y<-9 || y>profile.rise*(profile.snow-.1f)) { continue; }
        float scale=1-.45f*Smooth(profile.woods-.14f,profile.snow,y/profile.rise);
        bool flowerPatch=Random01()<g.bloomChance;
        size_t first=points.size();
        for (int j=0;j<5;j++)
        {
            float px=x+Random01()*2.2f-1.1f,pz=z+Random01()*2.2f-1.1f;
            if (pz>startZ-9 || (pz>startZ-18 && fabsf(px)<1.8f)) { continue; }
            Vector3 slope;
            float py=SurfaceAt(px,pz,slope);
            if (InWater(px,pz)) { continue; }
            if (fabsf(py-y)>.79f) { continue; }
            bool bush=j==0 && (i<2 || Random01()<g.bushChance) && (pz<startZ-18 || fabsf(px)>2.4f);
            Undergrowth({px,py,pz},bush,flowerPatch && j<3,(bush?g.shrub:g.grass)*scale);
        }
        if (first==points.size()) { continue; }
        FinishObject();
        // 包围盒覆盖风吹和玩家拨动后的最大叶尖范围，避免视野边缘闪烁。
        BoundingBox& box=objectParts.back().bounds;
        box.min=box.min-Vector3{.85f,.38f,.85f};
        box.max=box.max+Vector3{.85f,0,.85f};
    }
    GroundCover(g.grass);
    if (!points.empty()) { meshes.push_back(FinishMesh()); kinds.push_back(6); }
}
