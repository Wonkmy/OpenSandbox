#include "Landscape.h"
#include "MountainMesh.h"
#include "TerrainCache.h"
#include "Trial.h"
#include "raymath.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>

float Random01() { return GetRandomValue(0,10000)*.0001f; }
float Smooth(float a,float b,float x)
{
    float t=Clamp((x-a)/(b-a),0,1);
    return t*t*(3-2*t);
}

float Hash(int x,int z)
{
    unsigned n=unsigned(x)*1597334677u+unsigned(z)*3812015801u;
    n=(n^(n>>16))*2246822519u;
    return float(n^(n>>13))*(2.f/4294967295.f)-1;
}

float Noise(float x,float z)
{
    int i=int(floorf(x)), j=int(floorf(z));
    float u=Smooth(0,1,x-i),v=Smooth(0,1,z-j);
    return Lerp(Lerp(Hash(i,j),Hash(i+1,j),u),Lerp(Hash(i,j+1),Hash(i+1,j+1),u),v);
}

int mountain=0;
// 雾杉峰从门外起步，转身仍能回到游客站。
float CampZ() { return startZ+(mountain==0?11.2f:0.f); }
const MountainProfile profiles[]={
    {300,108,.69f,435,.58f,-9}, {375,151,.60f,166,.43f,-15},
    {450,195,.53f,265,.42f,-22}, {535,243,.46f,215,.35f,-30},
    {635,315,.37f,140,.26f,-40}
};
// 旧路线为 175 至 389 米。
// static float Stretch() { return 1.35f+.41f*mountain; }
float Stretch() { return profiles[mountain].length/130.f; }
float WorldZ(float z) { return startZ+(z-startZ)*Stretch(); }
float MassifOffset(int id,float z)
{
    float t=Clamp((startZ-z-22)/(profiles[id].length-22),0,1);
    // 仅供溪流、地物和峰旗定位，山体本身不再沿这条线生成。
    float offset=Lerp(oldSummitX[id],summitX[id],Smooth(springDistance[id]+9,profiles[id].length,startZ-z));
    return offset*Smooth(0,1,t)+(14+id*2)*sinf(t*2*PI)*sinf(t*PI);
}
float Trail(float z,int id)
{
    float s=startZ-z;
    // 入口对齐广场，离开基地后才开始转弯。
    float path=3*sinf(z*.092f)+1.7f*sinf(z*.17f)+id*1.15f*sinf(z*.056f+id);
    if (id==0) { path=5*sinf(s*.071f)+2*sinf(s*.135f); }
    if (id==1) { path=10*sinf(s*.045f); }
    if (id==2) { path=3*sinf(s*.11f)+2*sinf(s*.055f); }
    if (id==3) { path=8*sinf(s*.068f)+2*cosf(s*.12f); }
    // return path*Smooth(13,44,s);
    float center=MassifOffset(id,z)+path*Smooth(13,44,s)*(1-Smooth(.78f,1,s/profiles[id].length));
    // 林道先绕过溪潭，再与原有山谷衔接。只有入口一小段铺石。
    if (id==0 && s<45)
    {
        float lane=.67f*Smooth(0,9,s)-4.4f*Smooth(8,24,s);
        return Lerp(lane,center,Smooth(27,45,s));
    }
    return center;
}

#if 0 // 旧的定距横墙和裂谷，改为沿岩层、湖盆与冰流自然形成的高差。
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
#endif

// 冰塔高度、冰面材质与植被边界共用一条冰舌轮廓。
float IceTongue(float x,float z,int id)
{
    float s=startZ-z;
    if (id!=4 || s<=65 || s>=184 || x<=12 || x>=86) { return 0; }
    float edge=1-Smooth(13,28,fabsf(x-47+7*sinf(s*.063f)+3*Noise(x*.065f,s*.046f)));
    return edge*Smooth(65,88,s)*(1-Smooth(131,184,s));
}

// 以山体轴线为基准。把山嘴和沟槽直接做进高度场，让行走、坠落和标记共用同一地形。
static float AlpineRelief(float x,float s,float side,float t,int id)
{
    if (s<14 || t>.96f || fabsf(side)>115) { return 0; }
    float warp=Noise(x*.065f,s*.046f);
    float fade=Smooth(14,32,s)*(1-Smooth(.78f,.96f,t));
    if (id==2)
    {
        // 成组的残余岩柱，宽基座之间是可绕行的碎石坡，溪谷顺岩层节理向上游分叉。
        float pillars=0;
        // 横向偏移、离营地的距离、高度、半径
        constexpr Vector4 stacks[]={{-18,39,29,8},{-28,48,43,10},{24,55,39,9},{29,69,31,7},
            {-43,89,52,14},{-14,106,35,9},{34,129,61,15},{13,141,34,8},{-36,164,46,12},
            {-24,172,28,8},{-57,202,54,16},{15,224,39,11},{48,245,57,14},{-14,284,39,13}};
        for (auto p:stacks)
        {
            if (fabsf(s-p.y)>p.w*2) { continue; }
            float d=hypotf(side-p.x+.19f*(s-p.y),.84f*(s-p.y))/p.w+.16f*warp;
            pillars=fmaxf(pillars,p.z*(1-.19f*Smooth(.06f,.7f,d)-.65f*Smooth(.64f,.96f,d)-.16f*Smooth(.94f,1.55f,d)));
        }
        float gorge=side-11-14*sinf((s-91)*.04f)-3*warp;
        float cut=(1-Smooth(2,11,fabsf(gorge)))*Smooth(94,150,s);
        float fork=(1-Smooth(1,9,fabsf(gorge+.48f*(s-174))))*Smooth(174,206,s)*(1-Smooth(255,302,s));
        return fade*(pillars-fmaxf(19*cut,14*fork));
    }
    if (id==3)
    {
        // 冰湖上方的悬谷朝湖口敞开。沿谷底或两侧山肩都可以绕到后方的鞍部。
        float axis=side+16+13*sinf(s*.036f)+4*warp;
        float bowl=hypotf(axis/35,(s-168)/79);
        float hollow=Smooth(72,137,s)*(1-Smooth(.81f,1.15f,bowl));
        float spur=Smooth(.96f,1.36f,bowl)*(1-Smooth(1.36f,2,bowl))*Smooth(39,112,s);
        float ravine=1-Smooth(3,15,fabsf(side-28+17*sinf(s*.037f)+3*warp));
        return fade*(spur*16-hollow*20-ravine*27*Smooth(185,298,s));
    }
    // 冰舌两侧挤出的冰碛垄，张裂带斜向错开，裂口向两端收窄。
    float axis=side-12*sinf(s*.031f)-4*warp;
    float moraine=1-Smooth(3,18,fabsf(fabsf(axis)-38));
    float relief=moraine*(17+6*warp)-8*(1-Smooth(8,37,fabsf(axis)));
    // 融池后侧的悬冰川。两组斜交裂缝把冰舌分成大小不同的冰塔。
    float tongue=IceTongue(x,startZ-s,id);
    if (tongue>0)
    {
        float cracks=fminf(fabsf(sinf(.28f*x+.09f*s+warp)),fabsf(sinf(.21f*s-.074f*x+.55f*warp)));
        relief+=tongue*(17+15*Smooth(.06f,.57f,cracks)+7*warp);
    }
    constexpr Vector3 faults[]={{-17,137,27},{23,211,30},{-31,258,37},{4,344,29},{38,392,26},{-13,459,33}};
    for (auto f:faults)
    {
        float along=side-f.x;
        if (fabsf(along)>f.z) { continue; }
        float d=fabsf(s-f.y+along*(f.x<0?.57f:-.42f)+4*warp);
        relief+=(3*(1-Smooth(4,13,d))-23*(1-Smooth(1.4f,5.3f,d)))*(1-Smooth(.54f,1,fabsf(along)/f.z));
    }
    return fade*relief;
}

WaterSection OriginalWaterAt(float z,int id)
{
    float s=startZ-z,end=springDistance[id];
    if (s<12 || s>end+8) { return {}; }
    if (id==0)
    {
        // 营地右侧的深潭向上游收窄，主瀑和上游短跌水都由同一条河床切出。
        float pool=1-Smooth(4,15,fabsf(s-34));
        float falls=1-Smooth(2,8,fabsf(s-48));
        float marsh=Smooth(63,75,s);
        float x=8.8f+2.7f*sinf(s*.103f)+.8f*sinf(s*.32f)+.25f*MassifOffset(0,z);
        float level=.32f+.032f*(s-22)+10.6f*Smooth(46.5f,49,s)+2.4f*Smooth(60,62,s);
        return {x,level,1.68f+4.65f*pool+1.42f*falls+marsh*3.6f,marsh};
    }
    if (id==1)
    {
        // 冰斗湖的主湖面保持水平，北岸冰溪盘入山间。西岸留给冷杉，东岸留出草坡。
        float lake=Smooth(19,41,s)*(1-Smooth(60,82,s));
        float x=-9-8.2f*lake+1.5f*sinf(s*.13f)+.36f*MassifOffset(1,z);
        float level=-.28f+29.f*Smooth(74,114,s);
        return {x,level,1.48f+lake*(15.6f+.93f*sinf(s*.31f)),.08f*Smooth(84,108,s)};
    }
    if (id==2)
    {
        float pool=1-Smooth(3,13,fabsf(s-45));
        float level=.17f*(s-20)+3.6f*Smooth(50,54,s)+4.2f*Smooth(71,75,s);
        return {10+3*sinf(s*.117f)+.58f*MassifOffset(2,z),level,1.7f+.38f*sinf(s*.45f)+2.8f*pool,.04f};
    }
    if (id==3)
    {
        float lake=Smooth(19,42,s)*(1-Smooth(55,78,s));
        float marsh=Smooth(73,85,s)*(1-Smooth(91,99,s));
        float cx=-9-6*lake+2.4f*sinf(s*.14f)+.41f*MassifOffset(3,z);
        // 两级短跌水之间留下平坦的芦苇沼泽。
        float level=-.36f+12*Smooth(70,81,s)+.19f*Smooth(81,94,s)+10*Smooth(94,104,s);
        return {cx,level,1.7f+lake*(18+1.4f*sinf(s*.29f))+5*marsh,marsh};
    }
    // 冰舌前缘的乳蓝融水。近岸狭窄，上游是一片由冰碛围住的融池。
    float pool=1-Smooth(6,24,fabsf(s-67));
    float cx=11+4*sinf(s*.099f)+.62f*MassifOffset(4,z);
    return {cx,.1f+9*Smooth(19,54,s)+15*Smooth(77,108,s),2.4f+9*pool+.5f*sinf(s*.3f),0};
#if 0 // 旧版共用池塘和沼泽轮廓。
    constexpr float ponds[]={5.4f,6.6f,3.8f,5.f,4.f},bogs[]={4.9f,6.f,3.f,6.8f,3.3f};
    constexpr float rise[]={7.4f,13.f,14.f,17.f,20.f};
    float side=mountain%2?-1.f:1.f;
    float x=MassifOffset(mountain,z)+side*(9+2.2f*sinf(.16f*s+mountain)+1.3f*sinf(.31f*s));
    float pond=1-Smooth(1,10,fabsf(s-30));
    float marsh=1-Smooth(2,10,fabsf(s-end+10));
    float width=1.35f+.28f*sinf(.54f*s+mountain)+ponds[mountain]*pond+bogs[mountain]*marsh;
    float level=2.15f+.47f*mountain+rise[mountain]*Smooth(39,end-18,s);
    return {x,level,width,marsh};
#endif
}
bool InWater(float x,float z,float margin)
{
    WaterSection w=WaterAt(z);
    return w.width>0 && startZ-z>19 && startZ-z<springDistance[mountain] && fabsf(x-w.x)<w.width+margin;
}

// 从溪流源头向上游延伸谷地。谷壁、支脊和绕行空间由同一个高度场产生。
static float ValleyDepth(float x,float s,int id)
{
    float source=springDistance[id];
    float up=s-source;
    if (up<=0 || s>=profiles[id].length) { return 0; }
    float fromStream=x-OriginalWaterAt(startZ-source,id).x;
    if (id==0)
    {
        // 雨林两条冲沟汇入湿地。山嘴之间的沟槽窄而深，分水岭上有相对平缓的坡肩。
        float channel=fromStream-.25f*up-6*sinf(up*.054f)-3*Noise(x*.053f,s*.031f);
        float fork=channel+.47f*fmaxf(0,up-32)+3*sinf(up*.092f);
        float span=12+4*Noise(s*.039f,x*.016f);
        float mainCut=(1-Smooth(1,span,fabsf(channel)))*(1-Smooth(131,196,up));
        float branch=(1-Smooth(1,span*.75f,fabsf(fork)))*Smooth(26,54,up)*(1-Smooth(88,133,up));
        return Smooth(0,59,up)*fmaxf(17*mainCut,12*branch);
    }

    // 冰川谷向湖口敞开，谷底较宽。上游积雪盆地收拢成陡峭的弧形后壁。
    float axis=fromStream+.32f*up-7*sinf(up*.036f);
    float side=axis/(34+6*Noise(x*.017f,s*.024f));
    float head=fmaxf(0,up-82+9*Noise(x*.04f,s*.016f))/93;
    float bowl=side*side+head*head;
    return 26*Smooth(0,116,up)*(1-Smooth(.54f,1.08f,bowl));
}

#if 0 // 旧的固定半宽会把整座山限制在一条弯曲的长带上。
float MountainRim(int id,float x,float s,float t)
{
    float rim=94+9*sinf(s*.037f+id)-36*Smooth(.79f,1,t);
    return rim+17*Noise(x*.014f,s*.023f);
}
#endif

// 每个山头独立定义东西位置、南北位置、横向半宽、南坡、北坡、山脊斜向和相对高度。
// 水平尺寸按本山纵深折算。每组首项为主峰，峰位和峰旗共用 summitX。
struct Spur { float x,s,width,south,north,lean,height; };
static constexpr Spur spurs[5][7]={
    {   // 雾杉峰：东侧主峰，西侧分水岭分出两个山嘴，南面是起伏的低山。
        {0,1,.51f,.75f,.32f,.29f,1}, {-.26f,.78f,.38f,.54f,.41f,.42f,.74f},
        {-.55f,.47f,.32f,.23f,.26f,.17f,.42f}, {-.32f,.11f,.25f,.34f,.38f,-.31f,.32f},
        {.55f,.52f,.34f,.48f,.24f,-.42f,.46f}, {.20f,.14f,.30f,.44f,.43f,.55f,.21f},
        {-.03f,.31f,.43f,.49f,.44f,-.14f,.32f}
    },
    {   // 银脊山：两条长短不等的角峰山脊围成冰斗，向南敞开。
        {0,1,.40f,.75f,.31f,-.31f,1}, {-.55f,.51f,.29f,.65f,.39f,.20f,.61f},
        {-.07f,1.08f,.48f,.54f,.32f,-.51f,.81f}, {.42f,.85f,.33f,.76f,.40f,.20f,.89f},
        {.47f,.35f,.34f,.38f,.43f,-.47f,.45f}, {.03f,.55f,.50f,.68f,.43f,-.36f,.46f},
        {-.13f,.09f,.43f,.31f,.36f,-.61f,.14f}
    },
    {   // 星落峰：岩柱高地向多个方向伸出狭长的台地，深切峡谷分隔各臂。
        {0,1,.34f,.74f,.44f,.32f,1}, {-.43f,.91f,.32f,.43f,.27f,-1.05f,.76f},
        {.55f,.82f,.27f,.39f,.26f,1.03f,.71f}, {-.43f,.38f,.47f,.21f,.21f,.88f,.45f},
        {.39f,.30f,.27f,.50f,.42f,-.70f,.43f}, {-.18f,.12f,.21f,.48f,.44f,.65f,.28f},
        {.03f,.42f,.39f,.57f,.49f,-.14f,.39f}
    },
    {   // 沉月岭：山岭环抱低洼湖盆，西南侧长尾与东北高地之间留出谷口。
        {0,1,.52f,.54f,.29f,.65f,1}, {-.55f,.61f,.30f,.55f,.38f,.08f,.72f},
        {-.43f,.13f,.36f,.45f,.44f,-.62f,.49f}, {-.02f,-.05f,.44f,.23f,.41f,-.43f,.19f},
        {.30f,.98f,.46f,.42f,.34f,-.36f,.78f}, {.61f,.69f,.29f,.41f,.36f,-.51f,.54f},
        {.02f,.43f,.54f,.54f,.57f,.08f,.34f}
    },
    {   // 天穹峰：交错的冰刃横跨冰原，西北副峰和东南冰碛之间有宽鞍部。
        {0,1,.43f,.82f,.44f,.58f,1}, {-.06f,.83f,.37f,.55f,.44f,-.85f,.84f},
        {-.45f,1.03f,.31f,.53f,.29f,.58f,.82f}, {-.48f,.40f,.28f,.42f,.52f,-.75f,.50f},
        {.50f,.39f,.32f,.48f,.41f,-.61f,.54f}, {.05f,.39f,.48f,.72f,.38f,.55f,.32f},
        {.07f,.68f,.60f,.55f,.49f,.70f,.62f}
    }
};

// 取所有斜向山头的包围范围，预留地表侵蚀的偏移量。返回世界 x、z 坐标。
Rectangle MountainBounds(int id)
{
    float length=profiles[id].length;
    float west=0,east=0,south=0,north=0;
    for (const auto& p:spurs[id])
    {
        float x=p.height==1?summitX[id]/length:p.x;
        float w=hypotf(p.width,p.lean*(p.lean>0?p.south:p.north));
        float e=hypotf(p.width,p.lean*(p.lean>0?p.north:p.south));
        west=fminf(west,x-w); east=fmaxf(east,x+e);
        south=fminf(south,p.s-p.south); north=fmaxf(north,p.s+p.north);
    }
    west=floorf((west-.06f)*length); east=ceilf((east+.06f)*length);
    south=floorf((south-.06f)*length); north=ceilf((north+.06f)*length);
    return {west,startZ-north,east-west,north-south};
}

Rectangle SurfaceBounds()
{
    if (!HasMountainMesh()) { return MountainBounds(mountain); }
    BoundingBox b=MountainMeshBounds();
    return {b.min.x,b.min.z,b.max.x-b.min.x,b.max.z-b.min.z};
}

bool OnMountain(float x,float z,float margin)
{
    if (!HasMountainMesh()) { return MountainInset(mountain,x,startZ-z)>=margin; }
    float y;
    Vector3 slope;
    return MeshFloor(x,z,INFINITY,y,slope);
}

// 营地周边单独补足密度，其余候选点散布到整个山群，再由当地坡度和生境筛选。
Vector2 MountainSite(float u,float v,bool foothills)
{
    if (foothills)
    {
        float radius=119*sqrtf(v);
        return {radius*cosf(2*PI*u),startZ-58+radius*sinf(2*PI*u)};
    }
    Rectangle region=SurfaceBounds();
    return {region.x+region.width*u,region.y+region.height*v};
}

float MountainInset(int id,float x,float s,float* elevation)
{
    const auto& profile=profiles[id];
    float length=profile.length;
    float east=x/length,north=s/length;
    float peak=summitX[id]/length;
    // 低频侵蚀同时影响分水岭和外缘，峰旗周围保留确切的峰位。
    float distance=hypotf(east-peak,north-1);
    float warp=Smooth(.025f,.24f,distance);
    float a=east*6+id*4,b=north*6;
    east+=warp*(.042f*Noise(a,b)+.012f*Noise(a*3,b*3));
    north+=warp*(.039f*Noise(b-15,a)+.013f*Noise(b*3,a*3+7));
    float inset=-100,high=0;
    for (const auto& p:spurs[id])
    {
        float dy=north-p.s,dx=east-(p.height==1?peak:p.x)-dy*p.lean;
        float reach=dy<0?p.south:p.north;
        float u=dx/p.width,v=dy/reach;
        float radius=sqrtf(u*u+v*v);
        inset=fmaxf(inset,(1-radius)*fminf(p.width,fminf(p.south,p.north)));
        if (!elevation || radius>=1) { continue; }
        float slope=1-radius;
        if (id==0 || id==3) { slope*=1+.62f*radius; } // 湿润山地的圆顶
        if (id==2 && p.height<1) { slope=1-Smooth(.24f,1,radius); } // 侵蚀台地
        if (id==4) { slope*=1-.29f*fabsf(u); } // 冰蚀刃脊
        // 相交山坡在鞍部逐渐过渡，不在相接处产生折缝。
        float h=p.height*slope;
        float blend=fmaxf(0,.09f-fabsf(high-h));
        high=fmaxf(high,h)+blend*blend*(.25f/.09f)*Smooth(0,.1f,fminf(high,h));
    }
    if (elevation) { *elevation=profile.rise*high; }
    return inset*length;
}

// 只在基地周围使用原来的局部坡形，保持湖岸、观景点和雨林石径相接。
static float EntranceHeight(float x,float z,float trail,float lateral,float t,int id)
{
    // 保留各山原有剖面，把狭窄山脊展开成两侧均可探索的山坡。
    // float d=fabsf(x-trail);
    // float lateral=fabsf(x-trail); // 新场景的山坡不再跟着导航参考线左右摇摆。
    // float lateral=fabsf(x-(mountain<2?MassifOffset(mountain,z):trail));
    float d=lateral*.115f;
    const auto& profile=profiles[id];
    float s=startZ-z;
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
    switch (id)
    {
        case 0: // 雨林沟谷，两侧错开的石壁在瀑布前围出开口。
        {
            drop=drop*.48f-flank*(10+7*sinf(s*.07f+x*.09f));
            float corridor=fabsf(x-7-4*sinf(s*.066f));
            float walls=Smooth(12,30,corridor)*(1-Smooth(42,83,corridor));
            drop-=walls*(14+6*Noise(x*.11f,s*.088f))*Smooth(22,48,s)*(1-Smooth(94,154,s));
            drop-=10*Smooth(45,50,s)*(1-Smooth(51,75,s))*(1-Smooth(6,19,corridor));
            break;
        }
        case 1: // 宽阔的台地，中段有一片平缓草甸
            shape=.49f*t+.24f*Smooth(.11f,.35f,t)+.27f*Smooth(.64f,1,t);
            drop=drop*.65f*Smooth(13,46,d);
            drop-=Smooth(31,84,lateral)*(17+8*sinf(.061f*s+.035f*x))*(1-Smooth(.40f,.74f,t));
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
#if 0 // 原来全图都随单条纵剖面爬升，越过终点立即陡降，无法形成独立的侧峰和背坡。
    // 两侧缓坡、支脊和外缘陡壁，接近峰顶才收束。
    // float rim=94+9*sinf(s*.037f+mountain)-36*Smooth(.79f,1,t);
    float rim=MountainRim(id,x,s,t);
    // if (mountain<2) // 五座山共用不规则外坡。
    {
        // 外坡有缓肩也有断崖，避免整座山的两侧出现等距、等陡的边界。
        // float spur=Noise(x*.014f,s*.023f);
        // rim+=17*spur; // 已并入 MountainRim，保持原来的不规则外缘。
        float outer=fmaxf(0,lateral-rim);
        drop+=(1.48f+.78f*Noise(x*.023f,s*.017f))*outer*Smooth(0,16,outer);
        drop+=lateral*.38f*Smooth(.76f,1,t);
    }
    // else { drop+=2.1f*fmaxf(0,lateral-rim)+lateral*.38f*Smooth(.76f,1,t); }
    float crest=profile.rise*shape-fmaxf(0,s-profile.length)*1.55f;
#endif
    return profile.rise*shape-drop;
}

// 地表网格与平面图共用同一片二维山群。纵向坐标不再决定全山的海拔。
float Height(float x,float z,int id)
{
    const auto& profile=profiles[id];
    float s=startZ-z;
    float land=0;
    float inset=MountainInset(id,x,s,&land);
    float fromBase=hypotf(x,s);
    float oldBase=(1-Smooth(45,springDistance[id]+30,fromBase))*Smooth(-50,0,s);
    float side=x-MassifOffset(id,z),lateral=fabsf(side);
    float t=Clamp((s-13)/(profile.length-13),0,1);
    float trail=oldBase>0?Trail(z,id):0;
    // 让山麓向基地自然下降，背坡不在广场边缘突然抬高。
    float foothill=fmaxf(0,fromBase-14)*(.54f+.11f*Noise(x*.021f,s*.021f));
    land=Lerp(fminf(land,foothill),land,Smooth(64,148,fromBase));
    float crest=land;
    if (oldBase>0) { crest=Lerp(land,EntranceHeight(x,z,trail,lateral,t,id),oldBase); }
    float summitDistance=hypotf(x-summitX[id],s-profile.length);
    float relief=Smooth(8,47,summitDistance)*(1-oldBase)*Smooth(-8,28,inset);
    // 随地层侵蚀的沟壑穿过不同山头。谷底可横穿，窄沟与陡坎仍由实际坡度决定通行。
    float grain=Noise(x*.023f,s*.019f);
    float east=x/profile.length,north=s/profile.length;
    float cut=0;
    if (id==0)
    {
        float ravine=x+.39f*s-19+10*sinf(.044f*s)+4*grain;
        cut=14*(1-Smooth(1,16,fabsf(ravine)))*Smooth(50,136,s);
    }
    else if (id==1)
    {
        float valley=east-.15f+.21f*sinf(north*4)+.023f*grain;
        cut=32*(1-Smooth(.034f,.18f,fabsf(valley)))*Smooth(.18f,.54f,north)*(1-Smooth(.79f,1.06f,north));
    }
    else if (id==2)
    {
        float slot=s-.28f*x-213+14*sinf(.035f*x)+6*grain;
        cut=29*(1-Smooth(2,12,fabsf(slot)))*Smooth(28,86,fabsf(x));
    }
    else if (id==3)
    {
        float basin=hypotf((east-.12f)*1.35f,north-.46f)+.019f*grain;
        cut=49*(1-Smooth(.10f,.32f,basin));
    }
    else
    {
        float glacier=x+.57f*s-265+16*sinf(.023f*s)+7*grain;
        cut=46*(1-Smooth(12,61,fabsf(glacier)))*Smooth(.28f,.63f,north);
    }
    // 大尺度分水岭逐级分出斜向支沟。岩层和冰脊更尖，雨林和湖岸的起伏较缓。
    if (relief>0)
    {
        constexpr float erosion[]={.066f,.081f,.071f,.052f,.084f};
        float a=east*7+grain*.42f,b=north*7+id*7;
        float spur=.34f-fabsf(Noise(.84f*a-.54f*b,.54f*a+.84f*b));
        spur+=.43f*(.34f-fabsf(Noise(1.2f*a+1.9f*b,1.9f*a-1.2f*b)));
        float worn=profile.rise*erosion[id]*spur*Smooth(.03f,.38f,land/profile.rise);
        crest+=relief*(worn+(5+id)*grain-fminf(cut,land*.76f));
    }
    if (id<2) { crest-=ValleyDepth(x,s,id); }
    // else { crest+=PassTerrain(x,s,profile.length); }
    else { crest+=AlpineRelief(x,s,side,t,id); }
    // 旧的波状起伏只在原有溪谷内保留，避免山坡出现重复的平行褶皱。
    crest+=(7*Noise(x*.033f,s*.024f)+4*sinf(x*.11f+s*.028f))*Smooth(18,53,s)*oldBase;
    // 过渡到外坡，边缘不设空气墙。
    float outer=fmaxf(0,-inset);
    float drop=(1.48f+.78f*Noise(x*.023f,s*.017f))*outer*Smooth(0,16,outer);
    // float rough=Smooth(2,16,d);
    // float rough=.32f*Smooth(3,26,lateral); // 原纵轴两侧会出现一条平滑带。
    float rough=.32f*Lerp(Smooth(3,26,lateral),Smooth(1,9,summitDistance),1-oldBase);
    float y=crest-drop+(.52f+rough*3)*Noise(x*.19f,z*.16f)
        +.19f*Noise(x*.53f,z*.68f)+.065f*Noise(x*1.3f,z*1.6f)
        +.085f*sinf(z*3+.8f*x+Noise(x*.6f,z)*2);
    // 山脚步道平缓，越过林线逐步恢复原有岩雪起伏。
    float rugged=Smooth(profile.woods-.17f,profile.woods+.04f,crest/profile.rise);
    y=Lerp(crest-drop,y,.22f+.78f*fmaxf(rugged,Lerp(Smooth(1,6,lateral*.115f),1,1-oldBase)));
    // 旧远山过渡以固定坐标为中心，长路线会被远山覆盖。
    // y-=fmaxf(0,z-36)*.95f+fmaxf(0,-z-114)*1.15f;
    // float r=hypotf(x,z+40);
    float plaza=Smooth(12,23,fromBase);
    y=Lerp(.035f*Noise(x*.43f,z*.43f),y,plaza);
    if (id==0 && s>0 && s<44)
    {
        // 石径缓升，湿润的林床从路肩向两侧起伏，近处不再是一整块平场。
        float offset=fabsf(x-trail);
        float verge=Smooth(1,5,offset);
        float shoulder=verge*(.63f+1.25f*Noise(x*.17f,s*.13f)+.22f*Noise(x*.56f,s*.45f));
        float floor=.032f*s+.13f*sinf(s*.34f)+shoulder;
        float blend=Smooth(0,5,s)*(1-Smooth(24,44,s))*(1-Smooth(7,15,offset));
        y=Lerp(y,floor,blend);
    }
    // y-=fmaxf(0,z-36)*.95f; // 营地后方也有真实的丘陵和山麓。
    if (id==1 && s>12 && s<103)
    {
        // 把原本遮住湖面的第一道高坡缓慢压低，保留两侧高地与原有绕行路线。
        float shore=Smooth(12,20,s)*(1-Smooth(69,103,s))*(1-Smooth(22,58,fabsf(x+13)));
        float meadow=.37f+.006f*(s-18)+.54f*Noise(x*.087f,s*.055f)+.012f*fabsf(x+12);
        y=Lerp(y,meadow,shore);
    }
    WaterSection water=OriginalWaterAt(z,id);
    if (id==3 && s>12 && s<114)
    {
        float shore=Smooth(12,21,s)*(1-Smooth(68,114,s))*(1-Smooth(24,52,fabsf(x+13)));
        float bank=.45f+.71f*Noise(x*.079f,s*.061f)+.0028f*(x+13)*(x+13);
        y=Lerp(y,bank,shore);
    }
    if (water.width>0)
    {
        float edge=fabsf(x-water.x)-water.width;
        if (edge<8)
        {
            // 河床两侧抬成缓岸，潭底可涉水，沼泽中夹杂露出水面的泥洲。
            float ends=Smooth(17,21,s)*(1-Smooth(springDistance[id]-3,springDistance[id]+2,s));
            float bed=.52f*Clamp(edge,-1.2f,1.2f)+.07f*Noise(x*1.4f,z*.95f);
            bed+=water.marsh*(.31f+.59f*Noise(x*.43f,z*.57f));
            float shore=water.level+Lerp(.65f,bed,ends);
            float blend=Smooth(12,18,s)*(1-Smooth(springDistance[id]+1,springDistance[id]+8,s));
            y=Lerp(y,shore,blend*(1-Smooth(1.65f,8,edge)));
        }
    }
    // 远山过渡随弯曲的山体移动，避免吞掉偏移后的峰顶。
    // float r=hypotf(x,fmaxf(0,fabsf(z-WorldZ(-40))-64*(Stretch()-1)));
    // float r=hypotf(x-MassifOffset(id,z),fmaxf(0,fmaxf(-s,s-profile.length)));
    if (inset>=0) { return y; }
    float r=112+outer;

    // 远景用多尺度山脊噪声和错落的主峰，避免围成一圈等高的墙。
    float u=x+80*Noise(x/310,z/310)+id*35,v=z+95*Noise(z/370,x/370);
    float peaks=-235+135*Noise(u/440,v/440);
    for (Vector3 p : {Vector3{-390,235,-490},Vector3{320,145,-340},Vector3{76,312,-940},
                       Vector3{730,370,230},Vector3{-660,280,225},Vector3{35,180,650}})
    {
        peaks=fmaxf(peaks,p.y-.89f*hypotf(u-p.x,v-p.z));
    }
    if (id==1)
    {
        // 斜向山脊与偏心角峰，湖岸望去从左到右有明显高低层次。
        for (Vector3 horn:{Vector3{-265,226,-263},Vector3{61,342,-553},Vector3{246,201,-229}})
        {
            float dx=x-horn.x,dz=z-horn.z;
            float crestLine=fabsf(dx+dz*.39f)+.46f*fabsf(dz-dx*.32f);
            float wall=horn.y-.81f*crestLine-.54f*fabsf(dx-.37f*dz);
            peaks=fmaxf(peaks,wall);
        }
    }
    if (id==2)
    {
        float rimrock=63+40*Noise(x*.009f,z*.012f)+84*Smooth(.18f,.51f,Noise(u/82,v/114));
        peaks=fmaxf(peaks,rimrock-170*Smooth(220,480,r));
    }
    if (id>=3)
    {
        // 冰湖背后的扇形山脊和冰川两侧的尖角峰。
        for (Vector3 peak:{Vector3{-247,266,-215},Vector3{312,323,-392},Vector3{-354,427,-697}})
        {
            float dx=u-peak.x,dz=v-peak.z;
            float ridge=fabsf(dx+.47f*dz)+.62f*fabsf(dz-.21f*dx);
            peaks=fmaxf(peaks,peak.y-(id==4?1.56f:1.03f)*ridge);
        }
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
    if (id==1) { return Lerp(y,peaks+detail*.91f+profile.rise*.52f,Smooth(112,210,r)); }
    if (id==2) { return Lerp(y,peaks+detail*.37f,Smooth(112,203,r)); }
    if (id==3) { return Lerp(y,peaks+detail*.71f+63,Smooth(112,239,r)); }
    if (id==0)
    {
        float ridges=38+51*Noise(x*.013f,z*.011f)+20*Noise(x*.034f,z*.027f);
        peaks=fmaxf(peaks,ridges-115*Smooth(230,510,r));
    }
    return Lerp(y,peaks+detail+profile.rise*.52f,Smooth(112,305,r));
}

float AltitudeFraction(float z)
{
    return Clamp(Height(Trail(z),z)/profiles[mountain].rise,0,1);
}

#if 0 // 旧网格在两侧 233 米和峰旗后就进入远景，无法承载完整的山群。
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
#endif
// 仍使用原来的 12 块地形。营地和山谷保留密集采样，外圈逐渐过渡到远山。
static constexpr int gridX=282,gridZ=380,innerX=84;
static constexpr float innerStep=.95f;
// 规则网格仅保留外围远景。掩码覆盖全部 3×4 块，模型扩到原边界以外时也裁掉背景。
static constexpr int extentX=330,extentZ=440;
static float forestGrid[2*extentZ+1][2*extentX+1];
static unsigned char coverage[2*extentZ+1][2*extentX+1];
#ifdef SNOW_TERRAIN_IO
bool TransferGround(TerrainIO& io)
{
    return io.Field(forestGrid) && io.Field(coverage);
}
#endif
static float OuterStep()
{
    return (profiles[mountain].length*1.07f-innerX*innerStep)/(gridX-innerX);
}
static float GroundX(int i)
{
    float a=float(abs(i)),b=fmaxf(0,a-gridX);
    float x=fminf(a,innerX)*innerStep+fmaxf(0,a-innerX)*OuterStep();
    return copysignf(x+.044f*b*b*b,float(i));
}
static float GroundZ(int i)
{
    float b=fmaxf(0,float(abs(i))-gridZ);
    return startZ+profiles[mountain].length*(float(i)/gridZ-.5f)+copysignf(.022f*b*b*b,float(i));
}

// 外围远景的非等距网格。主山体查询不经过这个转换。
static Vector2 GroundCell(float x,float z)
{
    float beyond=fabsf(x)-innerX*innerStep;
    float dx=beyond>0?OuterStep():innerStep;
    Vector2 cell={extentX+copysignf(innerX+beyond/dx,x),(z-startZ)*gridZ/profiles[mountain].length+gridZ*.5f+extentZ};
    auto outer=[](float value,int extent,float (*axis)(int))
    {
        int left=-extent,right=extent;
        while (right-left>1)
        {
            int mid=left+(right-left)/2;
            if (axis(mid)<=value) { left=mid; }
            else { right=mid; }
        }
        return float(extent+left)+(value-axis(left))/(axis(right)-axis(left));
    };
    if (fabsf(cell.x-extentX)>=gridX) { cell.x=outer(x,extentX,GroundX); }
    if (fabsf(cell.y-extentZ)>=gridZ) { cell.y=outer(z,extentZ,GroundZ); }
    return cell;
}

std::string MountainSurfacePath()
{
    constexpr const char* paths[]={"Mountains/01_WushanFeng.obj","Mountains/02_YinjiShan.obj",
        "Mountains/03_XingluoFeng.obj","Mountains/04_ChenyueLing.obj","Mountains/05_TianqiongFeng.obj"};
#if 0
    // 旧版只允许逐点改高度，会把山洞、悬挑和重新拓扑的面全部丢掉。
    constexpr int vertices[]={207605,245965,208685,242493,242489};
    auto clear=[]() {
        for (auto& row:forestGrid) { std::fill_n(row,2*gridX+1,std::numeric_limits<float>::quiet_NaN()); }
    };
    clear();
    std::ifstream file(paths[mountain],std::ios::binary);
    std::string line;
    int count=0;
    bool valid=true;
    // OBJ 为 Y 向上，X/Z 固定。只读顶点高度，沿用原三角面、分块剔除和远景简化索引。
    while (std::getline(file,line))
    {
        if (line.size()<2 || line[0]!='v' || (line[1]!=' ' && line[1]!='\t')) { continue; }
        const char* p=line.data()+1;
        const char* end=line.data()+line.size();
        float xyz[3]{};
        for (float& value:xyz)
        {
            while (p<end && (*p==' ' || *p=='\t')) { ++p; }
            auto result=std::from_chars(p,end,value);
            if (result.ec!=std::errc{} || !std::isfinite(value) || fabsf(value)>5000) { valid=false; break; }
            p=result.ptr;
        }
        if (!valid) { break; }
        Vector2 cell=GroundCell(xyz[0],xyz[2]);
        int i=int(roundf(cell.x)),j=int(roundf(cell.y));
        if (i<0 || i>2*gridX || j<0 || j>2*gridZ || fabsf(cell.x-i)>.002f || fabsf(cell.y-j)>.002f ||
            std::isfinite(forestGrid[j][i]))
        {
            valid=false;
            break;
        }
        forestGrid[j][i]=xyz[1];
        ++count;
    }
    // 避免误用轴向、比例不符的模型，资源丢失时仍能正常进入原场景。
    if (!valid || count!=vertices[mountain] || file.bad())
    {
        clear();
        TraceLog(LOG_WARNING,"Invalid or missing terrain grid: %s, using procedural terrain",paths[mountain]);
    }
    else { TraceLog(LOG_INFO,"Terrain: %s (%d vertices)",paths[mountain],count); }
#endif
    // VS 默认输出目录下，直接使用最近编辑的那份 OBJ。独立分发时只依赖 exe 旁的 Data。
    std::string path=paths[mountain];
#ifdef SNOW_DEV_TERRAIN_CACHE
    // 发布工具固定从项目 Data 读取，绝不选取运行目录或旧缓存里的副本。
    // 原根目录的工程文件现与 Data 同级。Debug 的工作目录和模型优先级保持不变。
    if (FileExists("../../../../../../SnowMountain/SnowMountain.vcxproj"))
    {
        std::string source="../../../../../../SnowMountain/Data/"+path;
        std::error_code error;
        auto edited=std::filesystem::last_write_time(source,error);
        if (!error)
        {
            auto bundled=std::filesystem::last_write_time(path,error);
            if (error || edited>bundled) { path=source; }
        }
    }
#endif
    return path;
}

void LoadMountainSurface(const char* path)
{
    for (auto& row:forestGrid) { std::fill_n(row,2*extentX+1,std::numeric_limits<float>::quiet_NaN()); }
    memset(coverage,0,sizeof(coverage));
    if (!LoadMountainMesh(path)) { return; }

    // 只用外层采样接合远景。由四周向内搜索，封闭的竖井和镂空处不补回旧地形。
    constexpr int width=2*extentX+1,depth=2*extentZ+1;
    std::vector<int> pending;
    auto visit=[&](int i,int j)
    {
        if (i<0 || j<0 || i>=width || j>=depth || coverage[j][i]) { return; }
        coverage[j][i]=2;
        pending.push_back(j*width+i);
    };
    for (int j=0;j<depth;j++)
    {
        for (int i=0;i<width;i++)
        {
            Vector3 slope;
            if (MeshFloor(GroundX(i-extentX),GroundZ(j-extentZ),INFINITY,forestGrid[j][i],slope))
            {
                coverage[j][i]=1;
            }
            else if (!i || !j || i==width-1 || j==depth-1) { visit(i,j); }
        }
    }
    while (!pending.empty())
    {
        int index=pending.back();
        pending.pop_back();
        int i=index%width,j=index/width;
        visit(i-1,j); visit(i+1,j); visit(i,j-1); visit(i,j+1);
    }
}

static bool BackgroundFace(int i,int j,int step)
{
    return !HasMountainMesh() || coverage[j][i]==2 || coverage[j][i+step]==2 || coverage[j+step][i]==2;
}

bool FloorAt(float x,float z,float maxY,float& height,Vector3& slope)
{
    if (HasMountainMesh() && MeshFloor(x,z,maxY,height,slope)) { return true; }
    /* 旧版只支持固定间距的中央区域。
    float dx=GroundX(1),dz=.25f*Stretch();
    float u=x/dx+245,v=(z-WorldZ(-40))/dz+276;
    if (u<0 || u>=490 || v<0 || v>=552) { slope={}; return Height(x,z); }
    */
    Vector2 cell=GroundCell(x,z);
    float u=cell.x,v=cell.y;
    if (u<0 || u>=2*extentX || v<0 || v>=2*extentZ) { return false; }
    int i=int(u),j=int(v),step=1;
    float dx=GroundX(i+1-extentX)-GroundX(i-extentX);
    float dz=GroundZ(j+1-extentZ)-GroundZ(j-extentZ);
    if (u-i+v-j>1) { i++; j++; step=-1; }
    if (!BackgroundFace(i,j,step)) { return false; }
    float h=forestGrid[j][i];
    slope={(forestGrid[j][i+step]-h)/(step*dx),0,(forestGrid[j+step][i]-h)/(step*dz)};
    height=h+(u-i)*dx*slope.x+(v-j)*dz*slope.z;
    return height<=maxY;
}

float SurfaceAt(float x,float z,Vector3& slope)
{
    float h;
    if (FloorAt(x,z,INFINITY,h,slope)) { return h; }
    slope={1000,0,0};
    return noGround;
}

float LayerHeight(float x,float z,float feet)
{
    Vector3 slope;
    float h;
    return FloorAt(x,z,feet+1.f,h,slope)?h:noGround;
}

float Height(float x,float z)
{
    Vector3 slope;
    return SurfaceAt(x,z,slope);
}

std::vector<std::vector<DrawPart>> meshParts;
void IncludePoint(BoundingBox& box,Vector3 p)
{
    box.min=Vector3Min(box.min,p);
    box.max=Vector3Max(box.max,p);
}

// 与当前渲染目标使用同一个视图投影矩阵，兼容窗口比例、视场角及渲染缩放。
static Vector4 planes[6];
void UpdateFrustum(Matrix m)
{
    Vector4 rows[]={{m.m0,m.m4,m.m8,m.m12},{m.m1,m.m5,m.m9,m.m13},{m.m2,m.m6,m.m10,m.m14}};
    for (int i=0;i<6;i++)
    {
        Vector4 r=rows[i/2];
        float sign=i%2?-1.f:1.f;
        planes[i]={m.m3+sign*r.x,m.m7+sign*r.y,m.m11+sign*r.z,m.m15+sign*r.w};
    }
}
bool InFrustum(const BoundingBox& box)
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

Mesh Ground(int ix,int iz)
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
        // float z=WorldZ(Axis(iz+j,276)-40); // 旧版纵向范围。
        float z=GroundZ(iz+j);
        for (int i=-1;i<=n;i++)
        {
            // 先取主山体 OBJ，未覆盖的山脚外侧和远景保留原始算法。
            int a=ix+i,b=iz+j;
            float h=std::numeric_limits<float>::quiet_NaN();
            if (abs(a)<=extentX && abs(b)<=extentZ) { h=forestGrid[b+extentZ][a+extentX]; }
            elevations[(j+1)*stride+i+1]=std::isfinite(h)?h:Height(GroundX(a),z,mountain);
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
            float x=GroundX(a),z=GroundZ(b);
            float l=GroundX(a-1),r=GroundX(a+1),t=GroundZ(b-1),f=GroundZ(b+1);
            int c=(j+1)*stride+i+1;
            Vector3 pos{x,elevations[c],z};
            // if (abs(a)<=245 && abs(b)<=276) { forestGrid[b+276][a+245]=pos.y; }
            forestGrid[b+extentZ][a+extentX]=pos.y;
            // 有符号的横向距离用于绘制沿山势弯曲的步道。
            m.texcoords[h*2]=x-Trail(z);
            // 天穹峰用空闲的第二纹理坐标传递冰舌覆盖率。
            m.texcoords[h*2+1]=IceTongue(x,z);
            if (mountain!=4 && abs(a)<gridX && abs(b)<gridZ)
            {
                // 两侧坡度的差值区分内凹石缝和凸脊。只在建网格时计算，画面移动时不会游动。
                float bendX=(elevations[c-1]-pos.y)/(x-l)+(elevations[c+1]-pos.y)/(r-x);
                float bendZ=(elevations[c-stride]-pos.y)/(z-t)+(elevations[c+stride]-pos.y)/(f-z);
                m.texcoords[h*2+1]=.48f*Smooth(.16f,1.58f,bendX+bendZ);
            }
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
                    // 与 FloorAt 使用同一套外围三角形，避免在主山体下方生成隐形地板。
                    int a=ix+x+i+extentX,b=iz+z+j+extentZ;
                    if (BackgroundFace(a,b,1))
                    {
                        for (int index:{h,h+n,h+1}) { m.indices[k++]=(unsigned short)index; }
                    }
                    if (BackgroundFace(a+1,b+1,-1))
                    {
                        for (int index:{h+1,h+n,h+n+1}) { m.indices[k++]=(unsigned short)index; }
                    }
                }
            }
            if (k>first) { parts.push_back({box,first,k-first}); }
        }
    }
    m.triangleCount=k/3;
    // UploadMesh(&m,false); // 全山统一上传，避免每块再占一份显存。
    return m;
}

std::vector<Obstacle> rocks;
// 地图复用实际生成坐标，避免把树、路标和建筑的碰撞体都画成石头。
std::vector<Vector3> trees,posts;
Vector3 mapCamp,mapHouse;
Vector3 lakeHut{7,0,startZ-55};
bool NearChalet(float x,float z)
{
    return mountain==1 && lakeHut.y!=noGround && fabsf(x-lakeHut.x)<4 && fabsf(z-lakeHut.z)<3.7f;
}
std::size_t mapRockCount=0;
std::vector<Rectangle> baseFootprints;
std::vector<Vector3> points,normals;
std::vector<Vector2> plantUV;
std::vector<DrawPart> objectParts;
void FinishObject()
{
    int start=objectParts.empty()?0:objectParts.back().first+objectParts.back().count;
    int end=int(points.size());
    if (start==end) { return; }
    BoundingBox box{points[start],points[start]};
    for (int i=start+1;i<end;i++) { IncludePoint(box,points[i]); }
    objectParts.push_back({box,start,end-start});
}

void Face(Vector3 a,Vector3 b,Vector3 c)
{
    Vector3 normal=Vector3Normalize(Vector3CrossProduct(b-a,c-a));
    for (Vector3 p : {a,b,c}) { points.push_back(p); normals.push_back(normal); }
}

Mesh FinishMesh()
{
    FinishObject();
    meshParts.emplace_back().swap(objectParts);
    Mesh m={};
    m.vertexCount=int(points.size());
    m.triangleCount=m.vertexCount/3;
    if (!m.vertexCount) { return m; } // 改模后可能整段河谷干涸。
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
Mesh Creek()
{
    // 陡瀑处水面与地形共用纵向采样行，避免两张网格交错而切断水流。
    // float dz=mountain<2?.25f*Stretch():.5f;
    // float dz=.25f*Stretch(); // 自由地形没有固定的网格行，改用实测断面的间距。
    float dz=waterStep;
    float begin=startZ-18;
    // begin=WorldZ(-40)+ceilf((begin-WorldZ(-40))/dz)*dz;
    // for (int i=0;i<int(springDistance[mountain]-18)*2+2;i++)
    for (int i=0;i<int((springDistance[mountain]-18)/dz);i++)
    {
        // float z=startZ-18-i*.5f;
        // auto a=WaterAt(z),b=WaterAt(z-.5f);
        float z=begin-i*dz;
        auto a=WaterAt(z),b=WaterAt(z-dz);
        if (!a.width || !b.width) { continue; }
        float r=a.width+.25f,t=b.width+.25f;
        Vector3 left{a.x-r,a.level,z},right{a.x+r,a.level,z};
        // Vector3 nextL{b.x-t,b.level,z-.5f},nextR{b.x+t,b.level,z-.5f};
        Vector3 nextL{b.x-t,b.level,z-dz},nextR{b.x+t,b.level,z-dz};
        Face(left,right,nextL); Face(right,nextR,nextL);
        float u=r/a.width,v=t/b.width;
        plantUV.insert(plantUV.end(),{{-u,a.marsh},{u,a.marsh},{-v,b.marsh},
                                      {u,a.marsh},{v,b.marsh},{-v,b.marsh}});
        if (i%10==9) { FinishObject(); }
    }
    return FinishMesh();
}

// 不规则断面、倾斜的顶层与埋入雪下的底部，成簇散布在路径两侧。
static void Boulder(float x,float z,float r,bool bank=false)
{
    if (InWater(x,z,r*.82f) || NearChalet(x,z) || NearBuilding(x,z,r) ||
        hypotf(x-summitPoint.x,z-summitPoint.z)<3.5f+r) { return; }
    if (r>.55f && InWater(x,z,r*.75f)) { return; }
    // float y=Height(x,z)-r*.15f, angle=Random01()*6.28f;
    // 在沟沿直接贴合渲染出的地表，避免小石块悬在坡面上方。
    Vector3 slope{};
    float y=SurfaceAt(x,z,slope)-r*.15f, angle=Random01()*6.28f;
    if (y<=noGround || Vector3LengthSqr(slope)>4.f) { return; }
    if (r>.26f)
    {
        // 大石块不能只靠一个中心点悬在洞口上，检查岩石底座是否跨过断崖。
        for (Vector2 d:{Vector2{1,0},Vector2{-1,0},Vector2{0,1},Vector2{0,-1}})
        {
            float support=Height(x+d.x*r*.65f,z+d.y*r*.65f);
            if (fabsf(support-y)>r*1.25f+.12f) { return; }
        }
    }
    float tall=r*(.45f+Random01()*1.16f),lean=Random01()*.53f-.26f;
    bool streamStone=mountain==0 && y<16;
    if (streamStone) { tall=.34f*r+.32f*tall; lean*=.46f; }
    // 银脊山与星落峰沿层理剥落，冰川有尖棱，湖畔岩石更圆钝。小石子贴地。
    bool slab=bank || ((mountain==1 || mountain==2) && r>.72f && Noise(x*.085f,z*.072f)>-.18f);
    if (slab) { tall=tall*.37f+r*(mountain==2?.55f:.29f); lean*=.42f; }
    if (mountain==3 && InWater(x,z,5)) { tall*=.61f; lean*=.48f; }
    if (r<.25f) { tall*=.51f; }
    Vector3 ring[4][8];
    Vector3 lip[8],recess[8];
    for (int i=0;i<8;i++)
    {
        float a=angle+(i+.36f*Random01())*PI/4;
        float dx=cosf(a)*r*(.77f+.36f*Random01()),dz=sinf(a)*r*.83f;
        for (int j=0;j<4;j++)
        {
            const float scale[]={.88f,1,.86f,.49f},level[]={-1.6f,.2f,.73f,1};
            float w=scale[j]*(.8f+.32f*Random01());
            if (slab && j>=2) { w*=j==2?1.06f:1.57f; }
            if (mountain==4 && j>=2) { w*=j==2?.87f:.62f; }
            ring[j][i]={x+dx*w+lean*r*level[j],y+level[j]*tall+lean*dx+Random01()*tall*.12f,z+dz*w};
            if (slab) { ring[j][i].y+=-.17f*dx-.08f*dz; }
        }
        if (slab)
        {
            // 断口伸出一层薄檐，下一层向内退。共用边缘顶点避免裂开。
            Vector3 offset{dx,0,dz};
            lip[i]=Vector3Lerp(ring[1][i],ring[2][i],.51f)+offset*.08f;
            recess[i]=Vector3Lerp(ring[1][i],ring[2][i],.68f)-offset*.12f;
        }
    }
    // 在随机取样后跳过遮住观景口的大石块，避免改变后续碎石的分布。
    if (r>.26f && TrialLookout(x,z,r)) { return; }
    // 碎石沿用原有采样和随机序列，避免改变后续树石与动物栖息地的位置。
    size_t firstPoint=points.size();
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
            if (slab && j==1)
            {
                Face(ring[1][i],lip[i],ring[1][k]); Face(ring[1][k],lip[i],lip[k]);
                Face(lip[i],recess[i],lip[k]); Face(lip[k],recess[i],recess[k]);
                Face(recess[i],ring[2][i],recess[k]); Face(recess[k],ring[2][i],ring[2][k]);
                continue;
            }
            Face(ring[j][i],ring[j+1][i],ring[j][k]);
            Face(ring[j][k],ring[j+1][i],ring[j+1][k]);
        }
        Face(ring[3][k],ring[3][i],{x+lean*r,y+tall*1.12f,z});
    }
    // 河谷岩块保留断面，适当柔化棱角，避免硬边把苔藓法线切成三角块。
    if (r>.26f)
    {
        for (size_t i=firstPoint;i<points.size();i++)
        {
            Vector3 p=points[i]-Vector3{x,y,z};
            Vector3 rounded=Vector3Normalize({p.x-lean*r*p.y/tall,p.y*r*r/(tall*tall),p.z*1.36f});
            // normals[i]=Vector3Normalize(Vector3Lerp(normals[i],rounded,.53f));
            float soften=slab?.15f:streamStone?.86f:mountain==4?.28f:mountain==3?.68f:.53f;
            normals[i]=Vector3Normalize(Vector3Lerp(normals[i],rounded,soften));
        }
    }
    FinishObject();
    if (r>.26f) { rocks.push_back({x,z,r*.92f+.23f,tall+.22f}); }
}

Mesh Scree()
{
    // if (mountain<2) // 五山按实测坡度分布碎石。
    {
        if (mountain==0)
        {
            // 林径外侧的低矮苔石，随两侧地形聚散，避开铺装和水面。
            for (int i=0;i<42;i++)
            {
                float s=4.8f+Random01()*27,z=startZ-s;
                float r=.27f+1.91f*Random01();
                float x=Trail(z)+(i%2?1.f:-1.f)*(1.88f+r+Random01()*6.8f);
                if (Noise(x*.19f,z*.17f)>-.24f) { Boulder(x,z,r); }
            }
        }
        // 不按主路间距摆放路障。碎石优先堆在上方有陡坎、脚下坡度减缓的位置。
        // float length=profiles[mountain].length; // 碎石避让实际峰位和建筑位置。
        for (int i=0;i<int(990*Stretch());i++)
        {
            // float x=MassifOffset(mountain,z)+(Random01()-.5f)*184; // 旧碎石带跟随纵轴。
            Vector2 site=MountainSite(Random01(),Random01(),i%5==0);
            float x=site.x,z=site.y,s=startZ-z;
            if (hypotf(x,s)<19 || hypotf(x,z-CampZ())<14 || !OnMountain(x,z,2)) { continue; }
            if (mountain==0 && s<30 && fabsf(x-Trail(z))<4.4f) { continue; }
            if (InWater(x,z,.65f) || NearChalet(x,z)) { continue; }
            if (hypotf(x-summitPoint.x,z-summitPoint.z)<7) { continue; }
            // if (fabsf(z-WorldZ(-46))<5 && fabsf(x-Trail(z)+3.1f)<5) { continue; }
            // if (fabsf(z-WorldZ(-98))<6 && fabsf(x-Trail(z)-4)<6) { continue; }
            if (NearBuilding(x,z,3)) { continue; }
            Vector3 slope,unused;
            float y=SurfaceAt(x,z,slope),grade=Vector3Length(slope);
            if (grade<.015f || grade>1.35f || y< -8) { continue; }
            Vector3 uphill=Vector3Normalize(slope);
            float rise=SurfaceAt(x+uphill.x*6,z+uphill.z*6,unused)-y;
            float talus=Smooth(1,6,rise-4*grade);
            float exposed=Smooth(.22f,.92f,grade);
            if (Random01()>.055f+.59f*talus+.19f*exposed) { continue; }
            float radius=.18f+Random01()*(.52f+1.87f*talus+.61f*exposed);
            if (InWater(x,z,radius*.82f)) { continue; }
            Boulder(x,z,radius);
            // 小块顺坡散落，溪水和落差大的崖面会中断碎石带。
            for (int j=0;j<5;j++)
            {
                float run=radius*(.7f+2.2f*Random01()),across=radius*(3*Random01()-1.5f);
                float px=x-uphill.x*run-uphill.z*across,pz=z-uphill.z*run+uphill.x*across;
                float h=SurfaceAt(px,pz,unused);
                if (h>y+.22f || y-h>run*1.4f) { continue; }
                Boulder(px,pz,radius*(.06f+.19f*Random01()));
            }
        }
        if (mountain==1)
        {
            // 西岸低岩台与坍落的石块聚在一起，湖面和远峰之间仍保留视线。
            constexpr Vector3 shelves[]={{-17.2f,2.2f,22.6f},{-19.4f,3.6f,25.8f},{-23.9f,2.3f,28.5f},
                {-35.6f,2.8f,34.7f},{-39.7f,4.2f,38.6f},{-41.1f,2.6f,43.2f},{-38.9f,1.4f,47.1f}};
            for (Vector3 ledge:shelves)
            {
                Boulder(ledge.x,startZ-ledge.z,ledge.y,true);
                for (int j=0;j<8;j++)
                {
                    float x=ledge.x+ledge.y*(.64f+.81f*Random01());
                    float z=startZ-ledge.z+ledge.y*(Random01()*2-1);
                    Boulder(x,z,.06f+.39f*Random01());
                }
            }
        }
        return FinishMesh();
    }
#if 0 // 原来沿路线随机摆放的碎石。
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
#endif
}
// 由下到上的两圈顶点，编号按 XZ 平面的正角度排列。
void Block(Vector3 p,float w,float h,float d,float top)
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

// 建筑整体保持水平，向低坡一侧补足地基，门窗和屋顶不各自贴地。
static void Foundation(Vector3 p,float w,float d)
{
    float bottom=p.y;
    for (int i=-2;i<=2;i++)
    {
        for (int j=-2;j<=2;j++)
        {
            bottom=fminf(bottom,Height(p.x+i*w*.5f,p.z+j*d*.5f));
        }
    }
    if (p.y-bottom>.08f)
    {
        Block({p.x,bottom-.18f,p.z},w+.045f,p.y-bottom+.16f,d+.045f);
    }
}

void Landmarks(std::vector<Mesh>& meshes,std::vector<int>& kinds)
{
    mapRockCount=rocks.size();
#if 0 // 原址单点取高会使半座房子悬空，改用进山时选定的整块地基。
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
#endif
    Vector3 house=mapHouse-Vector3{0,.22f,0},camp=mapCamp-Vector3{0,.12f,0};
    if (mapHouse.y!=noGround)
    {
        Foundation(mapHouse,2.56f,1.95f);
        Block(house,2.56f,3.35f,1.95f);
        Block(house+Vector3{0,3.35f,0},2.94f,1.3f,2.32f,.4f);
        Block(house+Vector3{1.52f,3,-.65f},.24f,1.94f,.26f);
        rocks.push_back({house.x,house.z,3.16f});
        meshes.push_back(FinishMesh()); kinds.push_back(1);
        Block(house+Vector3{-.83f,.4f,1.97f},.57f,2.31f,.05f);
        Block(house+Vector3{1.14f,1.42f,1.97f},.69f,1.05f,.05f);
    }
    if (mapCamp.y!=noGround)
    {
        Foundation(mapCamp,1.23f,1.57f);
        rocks.push_back({camp.x,camp.z,1.55f});
    }
    posts.clear();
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
        if (p.y<=noGround || InWater(p.x,z) || NearBuilding(p.x,z,.5f) ||
            hypotf(p.x-summitPoint.x,z-summitPoint.z)<5) { continue; }
        Block(p,.047f,1.96f,.047f);
        posts.push_back(p);
        rocks.push_back({p.x,p.z,.23f});
    }
    // Vector3 summit{Trail(end),Height(Trail(end),end)-.3f,end}; // 峰位由加载后的网格决定。
    Vector3 summit=summitPoint-Vector3{0,.3f,0};
    Block(summit,.07f,4,.07f);
    meshes.push_back(FinishMesh()); kinds.push_back(2);
    Block(summit+Vector3{.85f,2.8f,0},.85f,.86f,.035f);
    for (Vector3 p : posts)
    {
        Block(p+Vector3{.19f,1.58f,0},.25f,.18f,.055f);
        Block(p+Vector3{0,1.22f,0},.052f,.12f,.052f);
    }
    if (mapCamp.y!=noGround)
    {
        Block(camp,1.23f,.86f,1.57f,.83f);
        Block(camp+Vector3{0,.86f,0},1.02f,.89f,1.3f,.19f);
    }
    meshes.push_back(FinishMesh()); kinds.push_back(3);
    for (int j=0;mapHouse.y!=noGround && j<2;j++)
    {
        Block(house+Vector3{.85f+j*.58f,1.52f,2.04f},.25f,.84f,.02f);
    }
    meshes.push_back(FinishMesh()); kinds.push_back(4);
}

// 湖岸木屋与营地共用木墙、窗框和屋面材质。屋脊沿 Z 轴，屋檐伸出山墙。
static void ChaletGable(Vector3 p,bool roof)
{
    if (p.y==noGround) { return; }
    for (float s:{-1.f,1.f})
    {
        if (roof)
        {
            Vector3 a=p+Vector3{-3.33f*s,2.74f,-3.1f*s},b=p+Vector3{-3.33f*s,2.74f,3.1f*s};
            Vector3 c=p+Vector3{0,5.12f,-3.1f*s},d=p+Vector3{0,5.12f,3.1f*s};
            Face(a,b,c); Face(b,d,c); Face(a,c,b); Face(b,c,d);
            FinishObject();
            Block(p+Vector3{3.31f*s,2.62f,0},.08f,.15f,3.12f);
        }
        else
        {
            Vector3 a=p+Vector3{-2.65f*s,2.96f,2.4f*s},b=p+Vector3{2.65f*s,2.96f,2.4f*s};
            Face(a,b,p+Vector3{0,5.12f,2.4f*s}); FinishObject();
            Block(p+Vector3{s*2.51f,-.1f,2.46f},.105f,3.34f,.115f);
            Block(p+Vector3{2.72f,.94f,s*1.1f},.17f,.12f,.74f);
            Block(p+Vector3{2.72f,1.03f,s*1.1f},.05f,1.17f,.036f);
            Block(p+Vector3{s*1.65f,.98f,2.54f},.68f,.11f,.18f);
            Block(p+Vector3{s*1.65f,1.03f,2.55f},.035f,1.17f,.06f);
        }
    }
    if (!roof)
    {
        Block(p+Vector3{0,2.75f,2.51f},2.95f,.16f,.12f);
        Block(p+Vector3{0,2.9f,2.47f},.10f,2.12f,.065f);
        Block(p+Vector3{1.48f,3.27f,-1.27f},.32f,1.81f,.31f);
    }
}

// 山脚游客站、登山门、长椅与木栏围出出发场地。
void Trailhead(std::vector<Mesh>& meshes,std::vector<int>& kinds)
{
    baseFootprints.clear();
    const float baseZ=CampZ();
    Vector3 station=mapStation;
    auto piece=[](Vector3 p,float w,float h,float d)
    {
        Block(p,w,h,d);
        baseFootprints.push_back({p.x-w,p.z-d,2*w,2*d});
    };
    // 原房屋部件相对 (-7, 0, -4) 排列。整组移动，保留屋檐、门窗和廊柱的相对位置。
    auto stationWood=[&](float x,float y,float z,float w,float h,float d)
    {
        if (station.y==noGround) { return; }
        piece(station+Vector3{x+7,y,z+4},w,h,d);
    };
    if (station.y!=noGround)
    {
        Foundation(station,2.65f,2.4f);
        stationWood(-7,-.22f,-4,2.65f,3.2f,2.4f);
        rocks.push_back({station.x,station.z,3.48f});
    }
    if (mountain==1) { ChaletGable(station,false); }
    if (mountain==1 && lakeHut.y!=noGround)
    {
        Foundation(lakeHut,2.65f,2.4f);
        Block(lakeHut-Vector3{0,1.3f,0},2.65f,4.28f,2.4f);
        rocks.push_back({lakeHut.x,lakeHut.z,3.46f});
        ChaletGable(lakeHut,false);
    }
    if (mountain==2 && station.y!=noGround)
    {
        // 峡谷站的遮阳廊，支柱与站房相连。
        for (float z:{-6.25f,-1.75f})
        {
            float x=station.x+3.76f,pz=station.z+z+4;
            float ground=Height(x,pz);
            if (ground==noGround) { continue; }
            float foot=fminf(-.15f,ground-station.y-.1f);
            stationWood(-3.24f,foot,z,.105f,2.73f-foot,.105f);
            rocks.push_back({x,pz,.34f});
        }
        stationWood(-3.24f,2.63f,-4,.12f,.16f,2.55f);
        for (int i=0;i<12;i++) { stationWood(-3.84f,2.79f,-6.37f+.43f*i,.96f,.1f,.14f); }
    }
    if (mountain==3) { ChaletGable(station,false); }
    if (mountain==4)
    {
        // 冰川观测站配防风窗框和测风杆。
        for (float z:{-5.1f,-3.1f})
        {
            stationWood(-4.27f,1.06f,z,.055f,1.24f,.044f);
            stationWood(-4.27f,1.56f,z,.056f,.07f,.69f);
        }
        stationWood(-5.32f,2.75f,-3,.048f,4.55f,.048f);
        stationWood(-5.32f,6.62f,-3,.59f,.054f,.048f);
    }
    if (mountain==0)
    {
        // 雨林站在窗外加挑檐和百叶，保留原来的出发广场。
        for (float s:{-1.f,1.f})
        {
            stationWood(-3.78f,-.16f,-4+2.18f*s,.085f,2.94f,.085f);
            for (int k=0;k<6;k++) { stationWood(-4.24f,1.14f+k*.18f,-4+1.1f*s,.10f,.042f,.715f); }
        }
        stationWood(-4.02f,2.60f,-4,.62f,.14f,2.67f);
    }
    // 同一组附属设施用同一水平基准，支柱向下延伸至实际地面。
    float left=Height(-2.55f,baseZ-10),right=Height(2.55f,baseZ-10);
    float gate=fabsf(left-right)<2.f?fmaxf(left,right):noGround;
    float sign=Height(5.4f,baseZ-5),ground=gate;
    auto wood=[&](float x,float y,float z,float w,float h,float d)
    {
        if (ground==noGround) { return; }
        float foot=ground+y;
        if (y<=0)
        {
            float surface=Height(x,baseZ+z);
            if (surface==noGround || fabsf(surface-ground)>2.f) { return; }
            foot=fminf(foot,surface-.08f);
        }
        piece({x,foot,baseZ+z},w,ground+y+h-foot,d);
    };
    for (float side:{-1.f,1.f})
    {
        // 后三座只保留低矮的界桩，营地一出门就能看到峡谷、湖面或冰川。
        ground=gate;
        wood(side*2.55f,-.18f,-10,.18f,mountain<2?3.85f:1.42f,.18f);
        // rocks.push_back({side*2.55f,startZ-10,.47f});
        if (gate!=noGround) { rocks.push_back({side*2.55f,baseZ-10,.47f}); }
        // 竹林入口不设木栏，长椅移到门内的平地。
        if (mountain==0)
        {
            ground=Height(side*4.1f,baseZ-7);
            if (ground==noGround) { continue; }
            wood(side*4.1f,-.08f,-7,.32f,.46f,1.04f);
            wood(side*4.1f,.38f,-7,.40f,.11f,1.16f);
            rocks.push_back({side*4.1f,baseZ-7,.81f});
            continue;
        }
        ground=Height(side*3.05f,baseZ-14.4f);
        for (int j=0;j<5;j++)
        {
            wood(side*3.05f,-.15f,-11-1.7f*j,.075f,1.08f,.075f);
        }
        for (float h:{.34f,.78f}) { wood(side*3.05f,h,-14.4f,.056f,.09f,3.45f); }
        float x=side*4.5f;
        ground=Height(x,baseZ+2);
        if (ground==noGround) { continue; }
        for (float dz:{1.2f,2.8f})
        {
            wood(x,-.1f,dz,.25f,.57f,.08f);
            wood(x+side*.25f,0,dz,.055f,.96f,.07f);
            rocks.push_back({x,baseZ+dz,.64f});
        }
        for (int j=0;j<3;j++) { wood(x+side*(j-1)*.19f,.46f,2,.084f,.065f,1.1f); }
        wood(x+side*.26f,.69f,2,.05f,.24f,1.1f);
    }
    ground=gate;
    if (mountain<2)
    {
        wood(0,3.18f,-10,3.34f,.32f,.28f);
        wood(0,2.68f,-10,1.47f,.57f,.14f);
    }
    ground=sign;
    wood(5.4f,0,-5,.1f,2.25f,.1f);
    wood(5.4f,1.1f,-5,1.15f,1.1f,.08f);
    // rocks.push_back({5.4f,startZ-5,1.34f});
    if (sign!=noGround) { rocks.push_back({5.4f,baseZ-5,1.34f}); }
    meshes.push_back(FinishMesh()); kinds.push_back(2);
    if (mountain==1)
    {
        ChaletGable(station,true); ChaletGable(lakeHut,true);
        if (lakeHut.y!=noGround) { Block(lakeHut+Vector3{0,.01f,2.46f},.54f,2.22f,.07f); }
    }
    else if (mountain==3) { ChaletGable(station,true); }
    else if (mountain==2) { stationWood(-7,2.97f,-4,3.06f,.39f,2.73f); }
    // else { Block({-7,2.97f,startZ-4},3.12f,1.56f,2.84f,.25f); }
    else if (station.y!=noGround) { Block(station+Vector3{0,2.97f,0},3.12f,1.56f,2.84f,.25f); }
    stationWood(-7,.01f,-1.54f,.54f,2.22f,.07f);
    ground=gate;
    if (mountain<2) { wood(0,3.53f,-10,3.49f,.16f,.44f); }
    else
    {
        for (float side:{-1.f,1.f}) { wood(side*2.55f,1.24f,-10,.21f,.08f,.21f); }
    }
    meshes.push_back(FinishMesh()); kinds.push_back(7);
    for (float x:{-8.65f,-5.35f}) { stationWood(x,1.12f,-1.56f,.57f,1.03f,.06f); }
    for (float z:{-5.1f,-3.1f}) { stationWood(-4.32f,1.1f,z,.045f,1,.58f); }
    if (mountain==1 && lakeHut.y!=noGround)
    {
        for (float s:{-1.f,1.f})
        {
            Block(lakeHut+Vector3{s*1.65f,1.12f,2.46f},.57f,1.03f,.06f);
            Block(lakeHut+Vector3{2.68f,1.1f,1.1f*s},.045f,1,.58f);
        }
    }
    meshes.push_back(FinishMesh()); kinds.push_back(4);
    // 入口横梁上以短条标记山峰序号。
    if (mountain<2)
    {
        for (int j=0;j<=mountain;j++) { wood((j-mountain*.5f)*.34f,2.79f,-9.84f,.078f,.31f,.035f); }
    }
    if (mountain==4)
    {
        for (float side:{-1.f,1.f}) { stationWood(-5.32f+side*.59f,6.58f,-3,.095f,.14f,.12f); }
    }
    ground=sign;
    wood(5.4f,1.89f,-4.9f,1,.15f,.035f);
    for (int j=0;j<3;j++) { wood(5.2f,1.3f+j*.16f,-4.9f,.73f-j*.14f,.03f,.035f); }
    meshes.push_back(FinishMesh()); kinds.push_back(3);
}
