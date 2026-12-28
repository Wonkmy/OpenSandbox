#include "Wildlife.h"
#include "Trial.h"
#include "Biomes.h"
#include "Landscape.h"
#include "RenderStats.h"
#include "SceneBatch.h"
#include "Wind.h"
#include "raymath.h"
#include "rlgl.h"
#include "external/glad.h"
#include <algorithm>
#include <cmath>

struct Critter
{
    WildKind kind;
    Vector3 home,pos,dir,slope;
    float seed,alarm=0,lift=0,step=0,walk=0;
    int prey=-1,danger=-1,grass=-1;
    float nextMeal=0,feeding=0,returnAt=0,drinkAt=0,bend=0;
    Vector3 landing{},detour{};
    float detourUntil=0,reconsider=0;
    Vector3 rockAlarm{};
    float rockAlarmTime=0;
};
static std::vector<Critter> wildlife;
static float nextForage=0;
static float nextCall=0;

void StartleWildlife(Vector3 origin)
{
    // 落石声从崖脚传开。沿用原本的起飞、避障和逃跑行为。
    for (auto& a:wildlife)
    {
        if (a.returnAt>0 || Vector3DistanceSqr(a.pos,origin)>14*14) { continue; }
        a.rockAlarm=origin;
        a.rockAlarmTime=2.6f;
        a.alarm=fmaxf(a.alarm,a.rockAlarmTime);
    }
}

// 小动物贴合山体实际三角面，避免细小的脚爪在程序噪声与地表网格之间悬空。
static float WildFloor(float x,float z,Vector3& slope)
{
    // 使用地形生成时保存的高度，避免每只动物每帧重新计算三次山体噪声。
    return SurfaceAt(x,z,slope);
    /*
    float dx=GroundX(1),dz=.25f*Stretch(),z0=WorldZ(-40);
    float u=x/dx,v=(z-z0)/dz;
    float a=floorf(u)*dx,b=z0+floorf(v)*dz;
    if ((u-floorf(u))+(v-floorf(v))>1)
    {
        a+=dx; b+=dz; dx=-dx; dz=-dz;
    }
    float h=Height(a,b);
    slope={(Height(a+dx,b)-h)/dx,0,(Height(a,b+dz)-h)/dz};
    return h+(x-a)*slope.x+(z-b)*slope.z;
    */
}

// 出生、步行、试探绕行和鸟类落地共用相同的坡度与水深限制。
static bool WildlifeFooting(WildKind kind,Vector3& p,Vector3& slope,bool flying=false)
{
    // 旧边界 fabsf(p.x)>224 || p.z<WorldZ(-106) || p.z>startZ+6 会把动物挡在山脊内。
    if (!OnMountain(p.x,p.z,1) || !CanWalk(p.x,p.z)) { return false; }
    p.y=WildFloor(p.x,p.z,slope);
    if (flying) { return true; }
    float limit=(kind==WildDeer || kind==WildHeron)?.69f:1.1f;
    if (Vector3LengthSqr(slope)>limit) { return false; }
    if (InWater(p.x,p.z))
    {
        auto water=WaterAt(p.z);
        if (kind==WildFrog) { p.y=fmaxf(p.y,water.level-.035f); }
        else if (water.level-p.y>(kind==WildHeron?.36f:.13f)) { return false; }
    }
    return true;
}

void ResetWildlife(float time)
{
    wildlife.clear();
    nextForage=0;
    nextCall=time+3;
    for (auto& p:pasture) { p.ready=0; }
    const auto& m=profiles[mountain];
    auto add=[&](WildKind kind,float x,float z,float seed)
    {
        // if (fabsf(x)>224 || !CanWalk(x,z)) { return; } // 统一到落脚检查。
        if (InWater(x,z) && kind!=WildButterfly) { return; }
        Vector3 slope{};
        Vector3 p{x,0,z};
        if (!WildlifeFooting(kind,p,slope)) { return; }
        float h=p.y;
        float upper=kind==WildBird?.96f:kind==WildMammal?(mountain==4?.78f:m.snow):m.woods;
        if (h< -5 || h>upper*m.rise || Vector3LengthSqr(slope)>(kind==WildBird?1.6f:.82f)) { return; }
        wildlife.push_back({kind,p,p,{cosf(seed),0,sinf(seed)},slope,seed});
        wildlife.back().landing=p;
        wildlife.back().nextMeal=time+4+fabsf(seed)*2;
        wildlife.back().drinkAt=time+2+fabsf(seed);
    };
    // 木门内外各留一次近距离相遇，往后按林线、雪线和各山栖息偏好散布。
    add(WildMammal,-1.3f,startZ-7.6f,.29f);
    add(WildButterfly,1.4f,startZ-6.6f,1.1f);
    add(WildButterfly,1.8f,startZ-7.1f,4.2f);
    add(WildLizard,.8f,startZ-12.4f,2.5f);
    add(WildBird,-1.6f,startZ-15,5.7f);
    // 在池岸与湿地区域组成小群落，涉禽守候浅滩，蛇藏在苇丛附近。
    for (float s:{30.f,springDistance[mountain]-10})
    {
        for (float side:{-1.f,1.f})
        {
            for (int i=0;i<9;i++)
            {
                float z=startZ-s+(i-4)*.92f;
                auto w=WaterAt(z);
                if (!w.width) { continue; }
                float x=w.x+side*(w.width+.39f+.41f*(i%3));
                add(i==0?WildSnake:i==8?WildHeron:i%2?WildButterfly:WildFrog,x,z,side*(.3f*i+.7f));
            }
        }
    }
    // 三处观景点的近岸各有一对当地动物，照常觅食、受惊和离开。
    if (mountain>=2)
    {
        const auto& a=trialAreas[mountain];
        size_t target=wildlife.size()+2;
        for (int i=0;i<18 && wildlife.size()<target;i++)
        {
            float z=startZ-a.entry-5-(i%9)*1.25f;
            auto water=WaterAt(z);
            if (!water.width) { continue; }
            float side=mountain==3?1.f:-1.f;
            float x=water.x+side*(water.width+.65f+i/9);
            if (x<a.left+.4f || x>a.right-.4f) { continue; }
            add(mountain==3?WildHeron:WildMammal,x,z,1.1f+i*.67f);
        }
    }
    // 鹿群在水源附近出没，狼从外侧林带接近。不同海拔以各山原有植被为界。
    constexpr int herds[]={5,6,3,5,2};
    for (int group=0;group<herds[mountain];group++)
    {
        float z=startZ-29-group*27;
        auto water=WaterAt(z);
        float side=group%2?-1.f:1.f;
        float x=group==0 && water.width?water.x+(mountain%2?1:-1)*(water.width+2):Trail(z)+side*18;
        for (int j=0;j<4;j++)
        {
            add(WildDeer,x+2.1f*Hash(j,group),z-j*1.7f,.4f+j*1.2f);
        }
        if (group>0)
        {
            for (int j=0;j<3;j++) { add(WildWolf,x+side*(9+j),z+5+j,group*.7f); }
        }
    }
    for (int i=0;i<int(m.length*1.65f);i++)
    {
        int k=i+mountain*1000;
        // float x=Trail(z)+Hash(k,42)*(i%5?76.f:14.f); // 唯一的栖息带改为全山取样。
        Vector2 site=MountainSite(.5f+.5f*Hash(k,41),.5f+.5f*Hash(k,42),i%3==0);
        float x=site.x,z=site.y;
        if (hypotf(x,z-CampZ())<9) { continue; }
        float seed=Hash(k,43)*PI;
        if (i%19==0) { add(WildSnake,x,z,seed); }
        else if (i%7==0) { add(WildBird,x,z,seed); }
        else if (i%(mountain==2?2:4)==0) { add(WildLizard,x,z,seed); }
        else if (i%(mountain==1?2:3)==1)
        {
            add(WildButterfly,x,z,seed);
            add(WildButterfly,x+1.4f,z-.9f,seed+1.7f);
        }
        else { add(WildMammal,x,z,seed); }
    }
}

static bool Eats(WildKind hunter,WildKind food)
{
    if (hunter==WildWolf) { return food==WildDeer || food==WildMammal; }
    if (hunter==WildHeron) { return food==WildFrog || food==WildSnake || food==WildLizard; }
    if (hunter==WildSnake) { return food==WildFrog || food==WildLizard; }
    if (hunter==WildMammal && mountain==3) { return food==WildFrog || food==WildLizard || food==WildBird; }
    return (hunter==WildFrog || hunter==WildBird || hunter==WildLizard) && food==WildButterfly;
}

// 每隔一小段时间才在玩家附近寻找猎物。捕食者进食后退场休整，猎物可趁机重新活动。
static void Forage(Vector3 player,float time,const float* activity)
{
    if (time<nextForage) { return; }
    nextForage=time+.35f;
    static std::vector<int> nearby;
    nearby.clear();
    for (int i=0;i<int(wildlife.size());i++)
    {
        auto& a=wildlife[i];
        if (a.returnAt>0)
        {
            // 群落补充只在玩家远离栖息地后发生，眼前不会突然刷出猎物。
            if (time<a.returnAt || Vector3DistanceSqr(a.home,player)<75*75) { continue; }
            a.pos=a.home;
            a.landing=a.home;
            a.detourUntil=a.reconsider=0;
            a.pos.y=WildFloor(a.pos.x,a.pos.z,a.slope);
            a.returnAt=a.alarm=a.lift=a.walk=a.feeding=a.bend=0;
            a.nextMeal=time+5;
        }
        a.prey=a.danger=a.grass=-1;
        if (activity[a.kind]>.1f && Vector3DistanceSqr(a.pos,player)<75*75) { nearby.push_back(i); }
    }
    for (int i:nearby)
    {
        auto& a=wildlife[i];
        float hunt=a.kind==WildWolf?18.f:a.kind==WildHeron?8.f:5.5f;
        float best=hunt*hunt,risk=a.kind==WildDeer?100.f:7.f;
        for (int j:nearby)
        {
            auto& b=wildlife[j];
            float d=Vector3DistanceSqr(a.pos,b.pos);
            // if (d<risk && b.nextMeal<=time && Eats(b.kind,a.kind))
            if (d<risk && b.nextMeal<=time && b.reconsider<=time && Eats(b.kind,a.kind))
            {
                risk=d; a.danger=j;
            }
            if (d<best && a.nextMeal<=time && a.reconsider<=time && b.lift<1.1f && Eats(a.kind,b.kind))
            {
                best=d; a.prey=j;
            }
        }
        if (a.kind!=WildDeer && (a.kind!=WildMammal || mountain==3)) { continue; }
        if (a.nextMeal>time || a.danger>=0 || a.alarm>0 || a.reconsider>time) { continue; }
        float nearest=9*9;
        for (int j=0;j<int(pasture.size());j++)
        {
            const auto& p=pasture[j];
            if (p.ready>time) { continue; }
            float d=Vector3DistanceSqr(p.pos,a.pos);
            if (d<nearest) { nearest=d; a.grass=j; }
        }
    }
}

static void MoveCritter(Critter& a,Vector3 player,float distance,float dt,float time,float activity)
{
    const bool bird=a.kind==WildBird,bug=a.kind==WildButterfly,lizard=a.kind==WildLizard;
    const bool heron=a.kind==WildHeron,frog=a.kind==WildFrog,deer=a.kind==WildDeer,wolf=a.kind==WildWolf;
    const float alert[WildCount]={4.7f,6.8f,2.6f,3.2f,3.4f,3.6f,7,8,6};
    const float speed[WildCount]={4.5f,6.3f,2.6f,3.2f,1.55f,2.25f,6.8f,5.9f,6.8f};
    Vector3 away={a.pos.x-player.x,0,a.pos.z-player.z};
    if (a.rockAlarmTime>0)
    {
        a.rockAlarmTime=fmaxf(0,a.rockAlarmTime-dt);
        if (distance>alert[a.kind]) { away={a.pos.x-a.rockAlarm.x,0,a.pos.z-a.rockAlarm.z}; }
    }
    if (distance<alert[a.kind] && a.alarm<=0 && activity>.25f)
    {
        a.alarm=bird?2.5f:1.7f;
        WildlifeSound(bird || heron?1:bug?3:2,distance);
    }
    a.alarm=fmaxf(0,a.alarm-dt);
    float wave=time+a.seed*9;
    bool fleeing=a.alarm>0;
    if (!fleeing && a.danger>=0 && wildlife[a.danger].returnAt==0)
    {
        away=a.pos-wildlife[a.danger].pos;
        away.y=0;
        fleeing=true;
    }
    float pace=fleeing?speed[a.kind]:bug?.64f:.48f*Smooth(.45f,.8f,sinf(wave*1.12f));
    Vector3 wish={cosf(wave*.7f),0,sinf(wave*.7f)};
    Vector3 home=a.home-a.pos;
    home.y=0;
    // 鸟群偶尔绕行栖息地；受惊时先快速拔高，安全后缓慢落地。
    bool gliding=bird && sinf(wave*.32f)>.4f && activity>.4f;
    if (gliding && !fleeing) { pace=3.7f; }
    if (Vector3LengthSqr(home)>6 && !gliding) { wish=Vector3Normalize(home); pace=fmaxf(pace,.8f); }
    // 玩家和天敌的优先级高于进食，打断捕猎时被追赶的动物也有机会逃脱。
    if (fleeing)
    {
        a.feeding=0;
        pace=speed[a.kind];
        wish=Vector3Normalize(away);
        wish=Vector3RotateByAxisAngle(wish,{0,1,0},.42f*sinf(wave*3));
    }
    else if (time<a.detourUntil) { wish=a.detour; pace=fmaxf(pace,1.15f); }
    else if (time<a.feeding) { pace=0; gliding=false; }
    else if (a.prey>=0 && wildlife[a.prey].returnAt==0 && a.nextMeal<=time)
    {
        auto& food=wildlife[a.prey];
        Vector3 to=food.pos-a.pos;
        to.y=0;
        gliding=false;
        wish=Vector3Normalize(to);
        pace=wolf?8.5f:heron?2.5f:frog?1.7f:speed[a.kind]*.95f;
        float reach=wolf?1.45f:heron?.95f:.59f;
        if (Vector3LengthSqr(to)<reach*reach && fabsf(a.pos.y+a.lift-food.pos.y-food.lift)<1.12f)
        {
            food.returnAt=time+42+fabsf(food.seed)*5;
            a.feeding=time+2.4f;
            a.nextMeal=time+(wolf?42:19)+fabsf(a.seed)*3;
            a.prey=-1;
            pace=0;
            WildlifeSound(2,distance);
        }
    }
    else if (deer && time>=a.drinkAt && InWater(a.pos.x,a.pos.z,9))
    {
        auto water=WaterAt(a.pos.z);
        float side=a.pos.x<water.x?-1.f:1.f;
        float bank=water.x+side*(water.width+.54f);
        // 已在浅滩时向岸上移动，避免仍朝深水走。
        // wish={-side,0,0};
        wish={bank<a.pos.x?-1.f:1.f,0,0};
        pace=1.2f;
        if (fabsf(bank-a.pos.x)<.42f)
        {
            a.dir={-side,0,0};
            a.feeding=time+3.7f; a.drinkAt=time+38; pace=0;
        }
    }
    else if (a.grass>=0 && pasture[a.grass].ready<=time)
    {
        auto& grass=pasture[a.grass];
        Vector3 to=grass.pos-a.pos;
        to.y=0;
        wish=Vector3Normalize(to);
        pace=deer?1.1f:.72f;
        if (Vector3LengthSqr(to)<(deer?1.35f:.23f))
        {
            // 吃过的草地要重新长出嫩叶，下一次觅食会换位置。
            grass.ready=time+52;
            a.feeding=time+2.8f; a.nextMeal=time+8;
            a.grass=-1;
            pace=0;
        }
    }
    float target=bug?.7f+.2f*sinf(wave*3)+(fleeing?1.05f:0):
        (bird || heron)?(fleeing?5.f:gliding?3.6f:0):0;
    target*=activity;
    bool winged=bird || heron || bug;
    if (winged)
    {
        Vector3 here=a.pos,groundSlope;
        if (WildlifeFooting(a.kind,here,groundSlope)) { a.landing=here; }
        else if (target<.65f)
        {
            // 只有安全位置才能收翅。越过崖壁或深水时保持飞行，返回最近的安全落点。
            target=1.35f;
            wish=Vector3Normalize({a.landing.x-a.pos.x,0,a.landing.z-a.pos.z});
            pace=fmaxf(pace,2.6f);
            a.feeding=0;
            a.prey=-1;
            a.reconsider=time+1.5f;
        }
    }
    // a.lift=Lerp(a.lift,target*activity,1-expf(-dt*(fleeing?4.f:1.8f)));
    a.lift=Lerp(a.lift,target,1-expf(-dt*(fleeing?4.f:1.8f)));
    a.bend=Lerp(a.bend,a.feeding>time?1.f:0.f,1-expf(-dt*6));
    /* 旧逻辑撞到水岸或陡坡后每帧强转 90 度，下一帧又朝同一目标移动。
    a.walk=Lerp(a.walk,Clamp(pace*2*activity,0,1),1-expf(-dt*14));
    if (pace<.02f || activity<.05f) { return; }
    Vector3 d=Vector3Normalize(Vector3Lerp(a.dir,wish,fminf(1,dt*(fleeing?19.f:4.8f))));
    float step=pace*dt*activity;
    Vector3 p=a.pos+d*step,slope{};
    p.y=WildFloor(p.x,p.z,slope);
    if (a.lift<.45f && InWater(p.x,p.z))
    {
        auto w=WaterAt(p.z);
        if (frog) { p.y=fmaxf(p.y,w.level-.035f); }
        else if (w.level-p.y>(heron?.36f:.13f))
        {
            a.dir={-a.dir.z,0,a.dir.x};
            return;
        }
    }
    if (fabsf(p.x)>224 || p.z<WorldZ(-106) || p.z>startZ+6 || !CanWalk(p.x,p.z) ||
        (a.lift<.5f && Vector3LengthSqr(slope)>1.1f))
    {
        a.dir={-a.dir.z,0,a.dir.x};
        return;
    }
    a.dir=d; a.pos=p; a.slope=slope;
    */
    a.walk=Lerp(a.walk,0,1-expf(-dt*14));
    if (pace<.02f || activity<.05f) { return; }
    if (time<a.detourUntil) { wish=a.detour; }
    float step=pace*dt*activity;
    // 降落时一旦回到安全地面上方，下一步也必须可以落脚。
    bool flying=winged && target>=.65f && a.lift>.5f;
    auto advance=[&](Vector3 dir,float length,Vector3& p,Vector3& slope)
    {
        p=a.pos+dir*length;
        if (!WildlifeFooting(a.kind,p,slope,flying)) { return false; }
        if (flying) { return p.y+.5f<=a.pos.y+a.lift+length*1.6f; }
        return fabsf(p.y-a.pos.y)<length*1.12f+.025f;
    };
    // 按角速度转身，即使目标恰好在身后也不会因两个反向向量插值而停在原地。
    float angle=atan2f(a.dir.x*wish.z-a.dir.z*wish.x,Vector3DotProduct(a.dir,wish));
    float turn=dt*(fleeing?10.f:5.f);
    a.dir=Vector3Normalize(Vector3RotateByAxisAngle(a.dir,{0,-1,0},Clamp(angle,-turn,turn)));
    if (fabsf(angle)>1.3f) { return; }
    Vector3 p,slope;
    if (!advance(a.dir,step,p,slope))
    {
        if (time<a.detourUntil && fabsf(angle)>.12f) { return; }
        // 两侧由浅入深探路，先查下一步再查前方一段，短时锁定能走的方向。
        float side=a.seed<0?-1.f:1.f;
        Vector3 escape{};
        for (float offset:{.55f,-.55f,1.1f,-1.1f,1.65f,-1.65f,2.35f,-2.35f,PI})
        {
            Vector3 dir=Vector3RotateByAxisAngle(a.dir,{0,1,0},offset*side);
            if (!advance(dir,step,p,slope)) { continue; }
            // 狭窄处即使没有长通道，也优先朝实际走得通的短方向退出。
            if (Vector3LengthSqr(escape)==0) { escape=dir; }
            if (advance(dir,Clamp(pace*.48f,.32f,1.25f),p,slope)) { escape=dir; break; }
        }
        a.detour=Vector3LengthSqr(escape)>0?escape:a.dir*-1.f;
        a.detourUntil=time+1.15f;
        a.reconsider=time+2.5f;
        a.prey=a.grass=-1;
        if (deer) { a.drinkAt=fmaxf(a.drinkAt,time+3); }
        return;
    }
    // 飞过陡岸时保持世界高度，避免像贴地行走一样随崖壁上下跳动。
    if (flying) { a.lift=fmaxf(.51f,a.lift+a.pos.y-p.y); }
    a.pos=p;
    a.slope=slope;
    a.walk+=Clamp(pace*2*activity,0,1)*(1-expf(-dt*14));
    a.step+=step*(lizard?17.f:deer || wolf?4.5f:7.f);
}

// 局部坐标 X 朝前、Y 朝上、Z 朝右。所有物种直接写入同一批顶点。
static void DrawCritter(const Critter& a,float time,float light,float activity,float fog,Vector3 haze)
{
    const Color fur[]={{179,79,30,255},{185,148,109,255},{140,99,57,255},{200,79,25,255},{229,222,201,255}};
    const Color wings[]={{241,158,44,255},{71,174,245,255},{246,215,106,255},{228,80,36,255},{203,235,249,255}};
    const Color plumage[]={{151,92,49,255},{52,103,154,255},{44,43,53,255},{135,65,41,255},{206,215,224,255}};
    const Color dark={36,26,26,255},cream={249,224,182,255};
    Vector3 origin=a.pos;
    Vector3 side={-a.dir.z,0,a.dir.x};
    // Vector3 front=Vector3Normalize({a.dir.x,Vector3DotProduct(a.dir,a.slope)*(1-Smooth(0,.45f,a.lift)),a.dir.z});
    // 岸边转身时白鹭保持直立，鹿的身体只部分跟随坡度。
    float tilt=a.kind==WildHeron?.13f:a.kind==WildDeer?.45f:1.1f;
    float pitch=Clamp(Vector3DotProduct(a.dir,a.slope),-tilt,tilt)*(1-Smooth(0,.45f,a.lift));
    Vector3 front=Vector3Normalize({a.dir.x,pitch,a.dir.z});
    Vector3 up=Vector3CrossProduct(side,front);
    auto point=[&](Vector3 p){return origin+front*p.x+up*p.y+side*p.z;};
    auto vertex=[](Vector3 p){rlVertex3f(p.x,p.y,p.z);};
    auto tri=[&](Vector3 p,Vector3 q,Vector3 r,Color color,float tone)
    {
        float shade=light*tone*(1-fog);
        rlColor4ub((unsigned char)(color.r*shade+haze.x),(unsigned char)(color.g*shade+haze.y),
                   (unsigned char)(color.b*shade+haze.z),255);
        vertex(point(p)); vertex(point(q)); vertex(point(r));
    };
    // 两圈收口的扁棱体，用相同的面序和明暗塑造身体、腿、尾巴。
    auto solid=[&](Vector3 p,Vector3 q,float height,float width,Color c)
    {
        Vector3 axis=q-p;
        Vector3 h=Vector3Normalize({-axis.y,axis.x,0})*height,w={0,0,width};
        Vector3 rim[]={h,w,h*-1.f,w*-1.f};
        for (int j=0;j<4;j++)
        {
            Vector3 r=rim[j],s=rim[(j+1)%4];
            Vector3 u=p+axis*.27f,v=q-axis*.26f;
            float tone=j==0?1.f:j==3?.91f:.65f;
            tri(p,u+r,u+s,c,tone*.84f);
            tri(u+r,v+r,v+s,c,tone);
            tri(u+r,v+s,u+s,c,tone);
            tri(v+r,q,v+s,c,tone*.9f);
        }
    };
    // 顶点透明度由中心向外缘递减，足底接触影跟随坡面，起飞后消失。
    if (a.kind!=WildButterfly && a.lift<.6f)
    {
        float radius=a.kind==WildMammal?(mountain>=3?.56f:.38f):.23f;
        if (a.kind==WildDeer || a.kind==WildWolf) { radius=.87f; }
        Vector3 center=a.pos+Vector3{0,.016f,0};
        Vector3 prev{};
        for (int j=0;j<=8;j++)
        {
            Vector3 edge=a.dir*(cosf(j*PI/4)*radius)+side*(sinf(j*PI/4)*radius*.62f);
            edge.y=Vector3DotProduct(edge,a.slope);
            if (j)
            {
                rlColor4ub(12,17,28,(unsigned char)(117*(1-Smooth(0,.6f,a.lift))));
                vertex(center);
                rlColor4ub(12,17,28,0); vertex(center+prev); vertex(center+edge);
            }
            prev=edge;
        }
    }
    origin.y+=a.lift;
    // 暮色或强风中小爬虫和蝴蝶渐渐隐入草下。
    if (a.kind==WildLizard || a.kind==WildButterfly) { origin.y-=.35f*(1-Smooth(.05f,.48f,activity)); }
    float rhythm=time+a.seed*6,swing=sinf(a.step)*a.walk;
    float eating=a.bend;
    if (a.kind==WildSnake)
    {
        // 各节独立贴地，身体沿运动方向逐段传递横摆。
        front=a.dir; up={0,1,0};
        Vector3 previous{};
        for (int i=0;i<=14;i++)
        {
            float t=i/14.f;
            float bend=(.11f+.065f*a.walk)*sinf(t*13.f-a.step+rhythm*.55f);
            Vector3 q{.67f-1.63f*t,.052f,bend};
            Vector3 p=point(q),slope;
            q.y+=WildFloor(p.x,p.z,slope)-p.y+.046f+.088f*(1-Smooth(0,.26f,t));
            if (i==0)
            {
                solid(q,q+Vector3{.194f,0,0},.068f,.088f,{98,100,38,255});
                for (float s:{-1.f,1.f})
                {
                    Vector3 eye=q+Vector3{.114f,.032f,.061f*s};
                    solid(eye,eye+Vector3{.034f,0,0},.017f,.017f,dark);
                }
            }
            else
            {
                float r=.06f*(1-.84f*Smooth(.55f,1,t));
                Vector3 overlap=(q-previous)*.32f;
                solid(previous-overlap,q+overlap,r,r*1.12f,i%3?Color{62,80,42,255}:Color{187,144,60,255});
            }
            previous=q;
        }
        return;
    }
    if (a.kind==WildFrog)
    {
        origin.y+=fabsf(swing)*.155f;
        Color green={98,133,47,255};
        solid({-.163f,.076f,0},{.13f,.103f,0},.096f,.124f,green);
        solid({.015f,.088f,0},{.17f,.095f,0},.073f,.117f,green);
        for (float s:{-1.f,1.f})
        {
            solid({.066f,.151f,.077f*s},{.131f,.153f,.077f*s},.034f,.032f,dark);
            solid({-.036f,.084f,.068f*s},{-.174f-.08f*fabsf(swing),.016f,.16f*s},.052f,.045f,green);
            solid({.043f,.08f,.072f*s},{.134f,.012f,.129f*s},.023f,.023f,green);
        }
        return;
    }
    if (a.kind==WildHeron)
    {
        // 水岸白鹭收颈俯冲，受惊时伸腿起飞。
        float flight=Smooth(.07f,.85f,a.lift),beat=sinf(rhythm*9);
        Color feather={221,230,223,255},ochre={228,155,54,255};
        Vector3 head{.36f+.27f*eating,1.12f-.91f*eating-.31f*flight,0};
        solid({-.36f,.53f,0},{.23f,.57f,0},.17f,.147f,feather);
        solid({.14f,.56f,0},{.29f,.78f-.25f*eating,0},.079f,.069f,feather);
        solid({.27f,.73f-.22f*eating,0},head,.055f,.054f,feather);
        solid(head-Vector3{.084f,0,0},head+Vector3{.11f,0,0},.071f,.071f,feather);
        solid(head+Vector3{.07f,0,0},head+Vector3{.35f,-.04f-.13f*eating,0},.026f,.023f,ochre);
        for (float s:{-1.f,1.f})
        {
            solid(head+Vector3{.025f,.018f,.061f*s},head+Vector3{.058f,.018f,.061f*s},.017f,.014f,dark);
            solid({0,.51f,.07f*s},{-.05f-flight*.55f,.008f+flight*.41f,.08f*s},.019f,.019f,dark);
            Vector3 tip{-.28f,.51f+.56f*beat*flight,s*(.17f+.86f*flight)};
            tri({.17f,.61f,.04f*s},{-.4f,.58f,.04f*s},tip,feather,.83f);
            tri({.17f,.61f,.04f*s},tip,tip+Vector3{.21f,.04f,-.05f*s},feather,1);
        }
        return;
    }
    if (a.kind==WildDeer || a.kind==WildWolf)
    {
        bool deer=a.kind==WildDeer;
        Color coat=deer?Color{167,99,49,255}:Color{95,100,109,255};
        Color belly=deer?Color{226,179,117,255}:Color{166,163,150,255};
        float hip=deer?1.02f:.66f;
        float nod=.033f*sinf(rhythm*2)-eating*(deer?1.34f:.67f);
        Vector3 head{deer?.84f+.25f*eating:.75f,hip+(deer?.57f:.17f)+nod,0};
        solid({-.72f,hip,0},{.61f,hip,0},deer?.34f:.26f,.245f,coat);
        solid({.34f,hip-.1f,0},head,.17f,.145f,coat);
        solid({.44f,hip-.18f,0},head+Vector3{.035f,-.08f,0},.11f,.123f,belly);
        solid(head-Vector3{.17f,0,0},head+Vector3{.17f,-.018f,0},.169f,.142f,coat);
        Vector3 nose=head+Vector3{.31f,-.115f,0};
        solid(head,nose,.095f,.093f,belly);
        solid(nose-Vector3{.049f,0,0},nose+Vector3{.024f,0,0},.04f,.061f,dark);
        solid({-.51f,hip,0},{deer?-.83f:-1.18f,hip-(deer?.14f:.33f),.095f*swing},.105f,.088f,deer?cream:coat);
        for (float s:{-1.f,1.f})
        {
            solid(head+Vector3{.063f,.041f,.114f*s},head+Vector3{.111f,.046f,.114f*s},.029f,.024f,dark);
            solid(head+Vector3{-.054f,.087f,.072f*s},head+Vector3{-.138f,.286f,.196f*s},.064f,.057f,coat);
            if (deer && a.seed<2)
            {
                Vector3 fork=head+Vector3{-.04f,.34f,.21f*s};
                solid(head,fork,.038f,.034f,belly);
                solid(fork,fork+Vector3{-.16f,.29f,.12f*s},.024f,.023f,belly);
                solid(fork,fork+Vector3{.085f,.19f,.024f*s},.021f,.022f,belly);
            }
            for (float f:{-1.f,1.f})
            {
                float gait=swing*f*s;
                Vector3 joint{.414f*f+.12f*gait,hip*.47f,s*.161f};
                Vector3 foot{.425f*f+.26f*gait,.025f+.16f*fmaxf(0,gait),s*.16f};
                // 大动物跨步较宽，前后蹄分别贴合所在的坡面。
                Vector3 hoof=point(foot),slope;
                float ground=WildFloor(hoof.x,hoof.z,slope);
                foot.y+=Clamp(ground-hoof.y+foot.y,-.24f,.24f);
                solid({.405f*f,hip,s*.13f},joint,deer?.106f:.124f,.089f,coat);
                solid(joint+Vector3{0,.07f,0},foot,.052f,.046f,belly);
                solid(foot-Vector3{.046f,0,0},foot+Vector3{.095f,0,0},.046f,.057f,dark);
            }
        }
        return;
    }
    if (a.kind==WildButterfly || a.kind==WildBird)
    {
        bool bug=a.kind==WildButterfly;
        Color c=bug?wings[mountain]:plumage[mountain];
        float beat=sinf(rhythm*(bug?33.f:16.f)),span=bug?.102f:Lerp(.074f,.36f,Smooth(.02f,.6f,a.lift));
        float angle=bug?.54f+.79f*beat:Lerp(-.7f,beat*.92f,Smooth(.02f,.6f,a.lift));
        origin.y+=bug?0:.086f;
        solid({bug?-.049f:-.18f,0,0},{bug?.053f:.129f,0,0},bug?.011f:.09f,bug?.01f:.083f,bug?dark:c);
        if (!bug)
        {
            solid({.036f,.064f,0},{.164f,.075f,0},.072f,.069f,c);
            solid({.134f,.059f,0},{.233f,.041f,0},.029f,.024f,{245,163,43,255});
            tri({-.08f,0,0},{-.276f,.06f,-.063f},{-.276f,.06f,.063f},dark,.94f);
        }
        for (float s:{-1.f,1.f})
        {
            Vector3 tip={0,span*sinf(angle),s*span*cosf(angle)};
            float chord=bug?.069f:.128f;
            Vector3 p={chord,0,0},q={-chord,0,0},r=tip+Vector3{chord*.56f,0,0},t=tip*.78f+Vector3{-chord,0,0};
            tri(p,q,r,c,.94f); tri(q,r,t,c,.81f);
            tri(r,t,tip*1.18f+Vector3{-.014f,0,0},dark,.95f);
            if (!bug) { solid({.108f,.087f,s*.058f},{.134f,.092f,s*.058f},.014f,.014f,dark); }
        }
        return;
    }
    if (a.kind==WildLizard)
    {
        Color c=mountain==2?Color{183,128,57,255}:Color{96,137,65,255};
        solid({-.146f,.049f,0},{.142f,.058f,0},.052f,.057f,c);
        solid({.086f,.068f,0},{.213f,.063f,0},.051f,.066f,c);
        float sway=.068f*swing;
        solid({-.092f,.046f,0},{-.237f,.034f,sway},.035f,.036f,c);
        solid({-.212f,.034f,sway},{-.39f,.01f,-sway},.013f,.016f,c);
        for (float s:{-1.f,1.f})
        {
            solid({.139f,.084f,s*.047f},{.17f,.081f,s*.047f},.015f,.014f,dark);
            for (float f:{-1.f,1.f})
            {
                solid({f*.073f,.056f,s*.026f},{f*(.11f+s*swing*.036f),.008f,s*.126f},.025f,.024f,c);
            }
        }
        return;
    }
    // 雾杉赤松鼠、银脊野兔、星落旱獭、沉月赤狐、天穹岩羊幼崽。
    const float sizes[]={.79f,1.f,.92f,1.37f,1.46f};
    front*=sizes[mountain]; up*=sizes[mountain]; side*=sizes[mountain];
    bool fox=mountain==3,goat=mountain==4,hare=mountain==1;
    float hip=goat?.42f:fox?.315f:.196f;
    float bob=.016f*sinf(rhythm*3.1f)-.14f*eating;
    if (a.alarm>0 && mountain<2) { origin.y+=(hare?.19f:.1f)*fabsf(swing); }
    Color coat=fur[mountain];
    solid({-.293f,hip,0},{.207f,hip+.011f,0},.155f,.133f,coat);
    solid({.07f,hip-.084f,0},{.225f,hip+.128f+bob,0},.087f,.107f,cream);
    float head=hip+.127f+bob,tip=fox?.425f:.355f;
    solid({.108f,head,0},{.313f,head,0},.123f,.109f,coat);
    solid({.235f,head-.039f,0},{tip,head-.063f,0},.057f,.066f,cream);
    solid({tip-.036f,head-.046f,0},{tip+.008f,head-.052f,0},.024f,.029f,dark);
    for (float s:{-1.f,1.f})
    {
        solid({.239f,head+.005f,s*.091f},{.278f,head+.012f,s*.091f},.023f,.019f,dark);
        float ear=hare?.345f:mountain==2?.132f:.211f;
        solid({.19f,head+.052f,s*.055f},{hare?.075f:.167f,head+ear,s*.09f},.048f,.038f,fox?dark:coat);
        if (goat) { solid({.209f,head+.083f,s*.046f},{.136f,head+.28f,s*.06f},.029f,.028f,dark); }
        for (float f:{-1.f,1.f})
        {
            float gait=f*s*swing;
            solid({f*.146f,hip+.033f,s*.079f},{f*.175f+.066f*gait,.006f+.053f*fmaxf(0,gait),s*.09f},
                goat?.037f:.061f,.045f,fox?dark:coat);
        }
    }
    Vector3 tail={fox?-.58f:-.354f,hip+(mountain==0?.29f:.035f)+bob,.064f*sinf(rhythm*4)};
    solid({-.168f,hip,0},tail,.092f,.091f,hare?cream:coat);
    if (fox || mountain==0)
    {
        solid(tail+Vector3{.028f,-.051f,0},tail+(fox?Vector3{-.127f,.018f,0}:Vector3{.262f,.117f,0}),
            .088f,.078f,fox?cream:coat);
    }
}

// 只在快门帧检查取景框内的动物；平时仍然整批绘制。
int picturedAnimal=-1;
void DrawWildlife(Vector3 player,float dt,float time,Vector4 weather,Vector3 lamp,float daylightFactor,int& triangles,
                         const Camera3D* shutter)
{
    float storm=Smooth(.26f,.76f,weather.w);
    float sunlit=Smooth(.12f,.65f,daylightFactor);
    float mammal=(.62f+.38f*sunlit)*(1-.7f*storm);
    float activity[WildCount]={mammal,(.2f+.8f*sunlit)*(1-.9f*storm),sunlit*(1-storm),sunlit*(1-storm),
        (.8f+.2f*sunlit)*(1-storm),sunlit*(1-storm),(.44f+.56f*sunlit)*(1-.86f*storm),
        mammal,(1-.24f*sunlit)*(1-.57f*storm)};
    const float ranges[WildCount]={42,62,15,18,25,32,62,74,74};
    const int bodies[]={15,14,14,15,16};
    const int faces[WildCount]={bodies[mountain]*16+8,95,168,22,136,280,156,376,376};
    const float radius[WildCount]={1.35f,.51f,.51f,.19f,.41f,1.36f,1.42f,2.58f,1.65f};
    if (dt>0)
    {
        Forage(player,time,activity);
        const Critter* caller=nullptr;
        float callRange=23;
        // 先更新再绘制，猎物被捕获的当帧即从画面消失，不依赖绘制顺序。
        for (auto& a:wildlife)
        {
            float d2=Vector3DistanceSqr(a.pos,player);
            if (a.returnAt>0 || d2>75*75 || activity[a.kind]<.05f) { continue; }
            MoveCritter(a,player,sqrtf(d2),dt,time,activity[a.kind]);
            // 叫声来自附近安静的动物，转身看不到它也能听见。入夜后只留下水边蛙鸣。
            if (time>=nextCall && storm<.28f && a.alarm<=0 && a.danger<0 && d2<callRange*callRange)
            {
                bool bird=a.kind==WildBird && sunlit>.4f && a.lift<.65f;
                bool frog=a.kind==WildFrog && InWater(a.pos.x,a.pos.z,2);
                if (bird || frog) { caller=&a; callRange=sqrtf(d2); }
            }
        }
        if (caller)
        {
            WildlifeSound(caller->kind==WildBird?4:5,callRange);
            nextCall=time+7+2.5f*sinf(time+caller->seed);
        }
        else if (time>=nextCall) { nextCall=time+.55f; }
    }
    bool drawing=false;
    picturedAnimal=-1;
    float bestOffset=.15f;
    GLuint sampleQuery=0;
    visibleAnimals=0;
    for (auto& a:wildlife)
    {
        // 全场统计与相机提交分开；视野外的近邻仍能听见玩家接近。
        if (a.returnAt>0) { continue; }
        triangles+=faces[a.kind]+(a.kind==WildDeer && a.seed<2?96:0);
        if (a.kind!=WildButterfly && a.lift>=.6f) { triangles-=8; }
        float range=ranges[a.kind]*(1-.48f*storm);
        float d2=Vector3DistanceSqr(a.pos,player);
        if (d2>range*range || activity[a.kind]<.05f) { continue; }
        float distance=sqrtf(d2);
        // if (dt>0) { MoveCritter(a,player,distance,dt,time,activity[a.kind]); } // 已统一更新。
        Vector3 center=a.pos+Vector3{0,a.lift,0};
        float r=radius[a.kind];
        Vector3 extent={r,r,r};
        if (!InFrustum({center-extent,center+extent})) { continue; }
        if (!drawing)
        {
            rlDisableBackfaceCulling();
            rlSetTexture(rlGetTextureIdDefault());
            rlBegin(RL_TRIANGLES);
            drawing=true;
        }
        visibleAnimals++;
        // 按动物整体计算一次灯光和雾，避免在浓雾中出现清晰的远处剪影。
        float fog=(1-expf(-distance*(.001f+.046f*weather.z)))*Smooth(.065f,.18f,weather.z);
        fog=1-(1-fog)*expf(-.014f*weather.w*fminf(24,distance));
        float beam=Smooth(.86f,.975f,Vector3DotProduct(Vector3Normalize(center-player),lamp));
        float light=(.36f+.64f*daylightFactor)*(1-.15f*storm);
        light=Lerp(light,1,beam*(1-Smooth(8,32,distance)));
        Vector3 haze=Vector3Lerp({58,82,122},{187,205,229},daylightFactor)*fog;
        if (mountain==2 || mountain==3)
        {
            // 谷内动物和地面共用低空沙尘、湖雾衰减。
            float layer=(1-Smooth(14,82,fmaxf(center.y,player.y)))*Smooth(9,115,distance)*(1-fog);
            layer*=mountain==2?.18f:.21f+.09f*weather.y;
            Vector3 tint=mountain==2?Vector3{224,176,125}:Vector3{219,219,209};
            haze+=tint*(layer*(.39f+.61f*daylightFactor));
            fog+=layer;
        }
        if (mountain==0)
        {
            // 和林地材质保持相同的能见度，避免远处动物穿透竹林薄雾。
            float humidity=.023f+.008f*weather.y+.011f*weather.z;
            float depth=fminf(distance,85)*(1-.76f*Smooth(12,64,fmaxf(center.y,player.y)));
            float layer=(1-Smooth(14,51,player.y))*(1-expf(-fmaxf(0,depth-3)*humidity))*(1-fog);
            haze=Vector3Lerp(haze,Vector3Lerp({42,60,80},{137,157,142},daylightFactor),layer);
            fog=Lerp(fog,1,layer);
        }
        // 先按相机中心挑候选，再用实际通过深度测试的像素排除被山体和树木遮住的目标。
        float offset=1;
        if (shutter && fog<.88f && Vector3DotProduct(center-player,shutter->target-player)>0)
        {
            const float bodyY[WildCount]={.26f,.10f,.055f,0,.09f,.05f,.64f,.83f,.56f};
            Vector3 subject=center+Vector3{0,bodyY[a.kind],0};
            int w=GetScreenWidth(),h=GetScreenHeight();
            Vector2 p=GetWorldToScreenEx(subject,*shutter,w,h);
            offset=hypotf(p.x-w*.5f,p.y-h*.5f)/std::max(1,std::min(w,h));
        }
        if (offset<bestOffset)
        {
            rlEnd();
            rlDrawRenderBatchActive();
            if (!sampleQuery) { glGenQueries(1,&sampleQuery); }
            glBeginQuery(GL_SAMPLES_PASSED,sampleQuery);
            rlBegin(RL_TRIANGLES);
        }
        DrawCritter(a,time,light,activity[a.kind],fog,haze);
        if (offset<bestOffset)
        {
            rlEnd();
            rlDrawRenderBatchActive();
            glEndQuery(GL_SAMPLES_PASSED);
            GLuint pixels=0;
            glGetQueryObjectuiv(sampleQuery,GL_QUERY_RESULT,&pixels);
            if (pixels>=6) { picturedAnimal=int(a.kind); bestOffset=offset; }
            rlBegin(RL_TRIANGLES);
        }
    }
    if (sampleQuery) { glDeleteQueries(1,&sampleQuery); }
    if (drawing)
    {
        rlEnd();
        rlDrawRenderBatchActive();
        rlEnableBackfaceCulling();
    }
}

void ClearWildlife()
{
    wildlife.clear();
}
