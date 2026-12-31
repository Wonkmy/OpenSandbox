#include "Wilderness.h"
#include "ClimbSession.h"
#include "Climb.h"
#include "FieldCamp.h"
#include "Multiplayer.h"
#include "SnowNet/RoomProtocol.h"
#include "SnowNet/RoomClient.h"
#include "Progression.h"
#include "MountainUI.h"
#include "Settings.h"
#include "Wind.h"
#include "Wildlife.h"
#include "raymath.h"
#include "rlgl.h"
#include <cmath>

static constexpr float warningTime=snow::net::warningMs*.001f;
static constexpr int stoneCount=10;

// 落石起点取自附近更高的岩壁，预警开始后落线固定，不跟随玩家。
static int FindCliff(FieldHazard& h,float x,float z)
{
    Vector3 slope;
    h.center={x,SurfaceAt(x,z,slope),z};
    int direction=0;
    float rise=5.8f;
    for (int k=0;k<10;k++)
    {
        Vector3 d{cosf(k*PI/5),0,sinf(k*PI/5)};
        float dy=SurfaceAt(x+d.x*6,z+d.z*6,slope)-h.center.y;
        if (dy>rise && SurfaceAt(x+d.x*3,z+d.z*3,slope)>h.center.y+.65f)
        {
            h.uphill=d;
            direction=k+1;
            rise=dy;
        }
    }
    // 原返回值 rise>5.8f。0 仍表示没有合适的岩壁，其余值可直接同步给同伴。
    return direction;
}

static bool NearShore(const ClimbSession& play)
{
    WaterSection water=WaterAt(play.z);
    return water.width>0 && startZ-play.z>19 && startZ-play.z<springDistance[mountain] &&
        fabsf(play.x-water.x)<water.width+7 && fabsf(play.y-eyeHeight-water.level)<4.5f;
}

int HazardSite(const ClimbSession& play)
{
    // 只上报站位条件。客户端自己不能决定开始时间，也不能指定别处为落石点。
    if (mountain<2 || screen!=Climbing || run.falling || !IsWindowFocused() ||
        OnlineWorld().site || Height(play.x,play.z)>run.footY+1.85f) { return 0; }
    if (mountain==3) { return NearShore(play)?1:0; }
    if (mountain==4) { return play.altitude>=.23f && play.altitude<=.96f?1:0; }
    if (startZ-play.z<26 || play.altitude>.73f) { return 0; }
    FieldHazard candidate;
    return FindCliff(candidate,play.x,play.z);
}

// 同一条弹跳轨迹用于绘制和受击判断，只有擦过身体才损失体力。
static bool FallingStone(const FieldHazard& h,int i,Vector3& p)
{
    float t=(h.elapsed-warningTime-i*.19f)/1.88f;
    if (t<0 || t>1) { return false; }
    Vector3 across{-h.uphill.z,0,h.uphill.x};
    float side=i==0?0.f:Hash(i,37)*1.76f;
    p=h.center+h.uphill*(6-9*t)+across*(side*(.41f+.9f*t));
    Vector3 slope;
    p.y=SurfaceAt(p.x,p.z,slope)+.18f+(1-t)*(1.72f*fabsf(sinf(t*PI*5))+.55f);
    return true;
}

void UpdateHazard(ClimbSession& play,float dt)
{
    if (mountain<2) { return; }
    auto& h=play.hazard;
    float x=play.x,z=play.z;
    float previous=h.elapsed;
    bool shore=mountain==3 && NearShore(play);
    if (multiplayer)
    {
        const auto& event=OnlineWorld();
        if (!event.site) { h={}; return; }
        if (h.stamp!=event.hazardMs)
        {
            h={};
            h.stamp=event.hazardMs;
            Vector3 slope;
            h.center={event.x,SurfaceAt(event.x,event.z,slope),event.z};
            float angle=(event.site-1)*PI/5;
            h.uphill={cosf(angle),0,sinf(angle)};
            previous=0;
        }
        // 湖岸和冰川共享天气过程，落石只在事件附近提示。躲进洞里不重置已经发生的命中。
        bool nearby=mountain==2?hypotf(x-h.center.x,z-h.center.z)<28:
                    mountain==3?shore:(play.altitude>=.23f && play.altitude<=.96f);
        if (!nearby || run.sheltered || Height(x,z)>run.footY+1.85f)
        {
            h.elapsed=h.strength=0;
            h.exposed=false;
            return;
        }
        h.elapsed=float(OnlineSeconds()-event.hazardMs*.001);
        if (h.elapsed<=0) { h.elapsed=0; return; }
    }
    // 身处悬岩和洞顶下方时，地表落石和湖风不穿透岩层。
    if (!multiplayer && Height(x,z)>run.footY+1.85f)
    {
        h.exposed=false;
        if (h.elapsed>0) { h={}; h.wait=55; }
        return;
    }
    if (!multiplayer && h.elapsed==0)
    {
        if (screen!=Climbing || dt<=0 || run.falling) { return; }
        h.wait-=dt;
        if (h.wait>0) { return; }
        h.wait=.5f;
        if (mountain==2 && (startZ-z<26 || play.altitude>.73f || !FindCliff(h,x,z))) { return; }
        if (mountain==3 && !shore) { return; }
        if (mountain==4 && (play.altitude<.23f || play.altitude>.96f)) { return; }
    }
    if (!multiplayer) { h.elapsed+=dt; }
    float active=h.elapsed-warningTime;
    // 原来按山脉分别取 3.8、10、13 秒，改为从协议常量读取相同时长。
    float duration=snow::net::hazardDurationMs[mountain]*.001f;
    if (active>=duration)
    {
        h={};
        if (!multiplayer) { h.wait=float(GetRandomValue(55,92)); }
        return;
    }
    h.strength=Smooth(0,1.4f,active)*(1-Smooth(duration-1.8f,duration,active));
    if (mountain==2)
    {
        if (active>=0 && previous<warningTime && active<.25f) { StartleWildlife(h.center); }
        Vector3 offset{x-h.center.x,0,z-h.center.z};
        float track=Vector3DotProduct(offset,h.uphill);
        float lateral=fabsf(offset.x*h.uphill.z-offset.z*h.uphill.x);
        h.exposed=track>=-3.8f && track<=6.8f && lateral<3.1f;
        if (active>=0 && !h.hit && dt>0 && (!multiplayer || screen==Climbing))
        {
            Vector3 foot{x,play.y-eyeHeight,z};
            for (int i=0;i<stoneCount;i++)
            {
                Vector3 p;
                if (!FallingStone(h,i,p)) { continue; }
                if (hypotf(x-p.x,z-p.z)>.69f || p.y<foot.y-.16f || p.y>foot.y+1.8f) { continue; }
                h.hit=true;
                run.energy=fmaxf(0,run.energy-12);
                NotifyClimb("被落石擦伤，体力减少 12");
                break;
            }
        }
        return;
    }

    // 湖风过岸后消散。冰川风从西北侧吹来，高出脚下的迎风坡可以遮风。
    Vector3 slope;
    bool behindRidge=SurfaceAt(x-4,z-1.8f,slope)>play.y+1;
    h.exposed=mountain==3?shore:!behindRidge;
    float gust=h.strength*(h.exposed?1.f:.16f);
    play.wind=Lerp(play.wind,fmaxf(play.wind,.94f),gust);
    float mist=mountain==3?.46f:.96f;
    play.weather.z=Lerp(play.weather.z,fmaxf(play.weather.z,mist),gust);
    if (mountain==4)
    {
        play.snowAmount=Lerp(play.snowAmount,1,gust);
        play.rainfall*=1-Smooth(0,.1f,play.snowAmount);
    }
    play.weather.w=play.wind*play.snowAmount;
}

void ApplyExposure(FieldHazard& h)
{
    // 每帧从基础生存数值计算一次，露营避风、穿衣、火堆取暖继续有效。
    if (h.elapsed<=warningTime) { return; }
    if (mountain==2)
    {
        if (run.energy<=0) { run.recovery=0; }
        return;
    }
    if (!h.exposed || run.camping) { return; }
    float power=h.strength;
    run.air-=power*(mountain==3?6.f:10.f);
    run.cooling+=power*(mountain==3?.036f:.052f)*(run.coatOn?1-CoatProtection()*.01f:1.f);
    run.pace*=1-.14f*power;
    run.recovery*=1-.32f*power;
}

void DrawHazardNotice(const FieldHazard& h)
{
    if (h.elapsed<=0) { return; }
    bool warning=h.elapsed<warningTime;
    bool safe=!h.exposed || (mountain!=2 && run.camping);
    const char* title=mountain==2?"落石":mountain==3?"湖面寒潮":"冰川白障";
    const char* tip=mountain==2?"横向避开落石带":mountain==3?"离开水岸或扎营":"到背风坡或扎营";
    if (multiplayer && mountain!=2) { tip=mountain==3?"离开水岸":"到背风坡"; }
    if (safe) { tip=mountain==2?"已远离落点":"已避风"; }
    float y=105-oy/scaleUI;
    if (run.notice && run.noticeTime>0) { y+=47; }
    const char* status=warning?TextFormat("%s将至  %.0f 秒     %s",title,ceilf(warningTime-h.elapsed),tip)
                              :TextFormat("%s     %s",title,tip);
    Tile(437,y,406,39);
    CenterText(640,y+10,status,18,safe?teal:warning?gold:accents[2]);
}

// 小型环境粒子用同一批顶点。虫群按河岸世界坐标分簇，转身时背后的虫声仍然存在。
static void Triangle(Vector3 a,Vector3 b,Vector3 c,Color color)
{
    rlColor4ub(color.r,color.g,color.b,color.a);
    rlVertex3f(a.x,a.y,a.z);
    rlVertex3f(b.x,b.y,b.z);
    rlVertex3f(c.x,c.y,c.z);
}

void DrawWilderness(const ClimbSession& play,const Camera3D& camera,int& triangles,bool withSound)
{
    Vector3 eye=camera.position,forward=Vector3Normalize(camera.target-eye);
    Vector3 right=Vector3Normalize(Vector3CrossProduct(forward,camera.up));
    Vector3 up=Vector3CrossProduct(right,forward);
    float time=play.time,day=play.daylightFactor;
    float density=settings.particles*.01f;
    float fly=0,gnat=0,rumble=0,gust=0;
    bool drawing=false;
    auto visible=[&](Vector3 p,float radius,int faces)
    {
        triangles+=faces;
        Vector3 extent{radius,radius,radius};
        if (!InFrustum({p-extent,p+extent})) { return false; }
        if (!drawing)
        {
            rlDrawRenderBatchActive();
            rlDisableDepthMask();
            rlDisableBackfaceCulling();
            rlSetTexture(rlGetTextureIdDefault());
            rlBegin(RL_TRIANGLES);
            drawing=true;
        }
        return true;
    };
    // 轻烟并入原有的透明粒子批次，顺风向上散开，避免为每团烟单独提交。
    if (multiplayer && density>0)
    for (const auto& fire:OnlineClient().Fires())
    {
        Vector3 base{fire.x,fire.y,fire.z};
        float age=play.cycle-fire.litMs*.001f;
        if (age<0 || play.cycle>=fire.endMs*.001f || Vector3DistanceSqr(eye,base)>32*32) { continue; }
        int clouds=2+int(density*4);
        for (int i=0;i<clouds;++i)
        {
            float t=fmodf(age*.48f+float(i)/clouds,1.f);
            if (t>age*.48f) { continue; }
            Vector3 p=base+Vector3{t*t*(.3f+play.wind*1.6f),.48f+2.1f*t,.1f*sinf(7*t+fire.id)};
            float r=.12f+.38f*t;
            if (!visible(p,r,8)) { continue; }
            unsigned char alpha=static_cast<unsigned char>(44*sinf(t*PI));
            Vector3 a=p+right*r;
            for (int k=1;k<=8;++k)
            {
                Vector3 b=p+(right*cosf(k*PI/4)+up*sinf(k*PI/4))*r;
                rlColor4ub(159,151,142,alpha);
                rlVertex3f(p.x,p.y,p.z);
                rlColor4ub(159,151,142,0);
                rlVertex3f(a.x,a.y,a.z);
                rlVertex3f(b.x,b.y,b.z);
                a=b;
            }
        }
    }
    const auto& h=play.hazard;
    if (h.elapsed>0 && mountain==2)
    {
        float nearby=1-Smooth(3,15,Vector3Distance(eye,h.center));
        rumble=nearby*(.16f+.36f*Smooth(0,warningTime,h.elapsed));
        for (int i=0;i<stoneCount;i++)
        {
            Vector3 p;
            if (!FallingStone(h,i,p)) { continue; }
            float turn=(multiplayer?h.elapsed:time)*7+i*3;
            float r=.16f+.085f*Hash(i,19);
            rumble=fmaxf(rumble,nearby*(.66f+.31f*sinf(turn*3)));
            if (!visible(p,r*1.5f,8)) { continue; }
            Vector3 a{cosf(turn)*r,.3f*r,sinf(turn)*r},b{-a.z,0,a.x},c{0,r*1.13f,0};
            Vector3 corners[]={p+a,p+b,p-a,p-b};
            for (int j=0;j<4;j++)
            {
                Vector3 u=corners[j],v=corners[(j+1)%4];
                Triangle(p+c,u,v,ColorBrightness({139,103,77,255},-.62f*(1-day)-.072f*j));
                Triangle(p-c,u,v,ColorBrightness({73,56,46,255},-.54f*(1-day)-.08f*j));
            }
        }
    }
    else if (h.elapsed>0)
    {
        gust=(.24f*Smooth(0,warningTime,h.elapsed)+.76f*h.strength)*(h.exposed?1.f:.26f);
    }

    // 暖区阵雨复用环境粒子批次，固定在世界坐标，跟随房间时间下落。
    if (play.rainfall>0 && density>0 && !UnderRoof(eye) && Height(eye.x,eye.z)<eye.y+.2f)
    {
        int cx=int(floorf(eye.x)),cz=int(floorf(eye.z));
        Vector3 slant={.016f+.08f*play.wind,-.19f,.012f+.05f*play.wind};
        for (int i=0;i<576*density;++i)
        {
            // 降低粒子密度时仍覆盖四周。
            int cell=(i*37)%576;
            int ix=cx+cell%24-12,iz=cz+cell/24-12;
            float seed=Hash(ix,iz);
            float age=fmodf(1+seed+play.cycle*(1.25f+.22f*seed),1.f);
            Vector3 p={ix+.5f+.45f*Hash(iz,ix),8*(1-age),iz+.5f+.45f*seed};
            p.y+=8*floorf((eye.y-p.y)/8+.5f);
            float d=Vector3Distance(eye,p);
            if (d>11 || d<.45f || !visible(p,.25f,1)) { continue; }
            float fade=play.rainfall*(1-Smooth(7,11,d))*(.13f+.2f*day);
            Triangle(p-right*.009f,p+right*.009f,p+slant,Fade({191,216,234,255},fade));
        }
    }

    // 温暖无风时最活跃。飞虫不参加图鉴目标判定，关闭粒子也能听见身后的近距离振翅。
    constexpr float habitat[]={1,.78f,.68f,.84f,.32f};
    float activity=habitat[mountain]*Smooth(1,11,run.air)*(1-Smooth(.17f,.55f,play.wind))*(.38f+.62f*day);
    float along=startZ-eye.z;
    if (activity>.02f && along>6 && along<springDistance[mountain]+14)
    {
        for (int k=0;k<10;k++)
        {
            int row=int(floorf(along/3))+k-4;
            for (int side:{-1,1})
            {
                float s=row*3.f+1.36f*Hash(row,side);
                if (s<20 || s>springDistance[mountain]-1) { continue; }
                float z=startZ-s;
                WaterSection w=WaterAt(z);
                if (!w.width) { continue; }
                float x=w.x+side*(w.width-.23f+.44f*Hash(side,row));
                if (fabsf(x-eye.x)>13) { continue; }
                float lift=.85f+.44f*Hash(row,side+12);
                for (int j=0;j<5;j++)
                {
                    float seed=Hash(row*side,j+23);
                    float phase=time*(2.12f+.65f*seed)+row*13+j*4.71f+side;
                    float dx=.49f*sinf(phase)+.19f*cosf(phase*3.15f)+.43f*seed;
                    float dz=.53f*cosf(phase*.81f)+.21f*sinf(phase*2.44f);
                    Vector3 p{x+dx,w.level+lift+.27f*sinf(phase*1.49f)+.24f*seed,z+dz};
                    Vector3 slope;
                    p.y=fmaxf(p.y,SurfaceAt(p.x,p.z,slope)+.18f);
                    // 惊飞时向外散开、抬高，随后回到水面上方。
                    Vector3 away{p.x-eye.x,0,p.z-eye.z};
                    float scatter=1-Smooth(.18f,1.57f,Vector3Length(away));
                    p+=(Vector3Normalize(away)*.59f+Vector3{0,.54f+.3f*seed,0})*scatter;
                    float distance=Vector3Distance(p,eye);
                    if (distance>11) { continue; }
                    float nearEar=1-Smooth(.69f,4.7f,distance);
                    if (j==0) { fly=fmaxf(fly,nearEar*activity); }
                    if (j==1) { gnat=fmaxf(gnat,nearEar*activity); }
                    if (j>=density*5 || distance<.24f) { continue; }
                    float fade=(1-Smooth(5,11,distance))*activity*Smooth(.24f,.75f,distance);
                    if (!visible(p,.05f,3)) { continue; }
                    float size=(j==0?.011f:.007f)*(1+.18f*seed);
                    Vector3 a=right*size,b=up*(size*.69f);
                    Triangle(p-a-b,p+a-b,p+b,Fade({33,28,17,255},fade));
                    Vector3 wing=b*(1.46f+.94f*sinf(time*46+phase));
                    Color glint=Fade({255,246,204,255},fade*(.41f+.36f*day));
                    Triangle(p,p-a*1.89f+wing,p+wing,glint);
                    Triangle(p,p+a*1.89f+wing,p+wing,glint);
                }
            }
        }
    }
    // 飞过耳边的两种声音交替出现，避免在岸边停留时持续高频鸣叫。
    fly*=Smooth(.18f,.89f,sinf(time*1.41f+.72f*sinf(time*.94f)));
    gnat*=Smooth(.31f,.92f,cosf(time*1.13f+1.1f*sinf(time*.49f)));

    // 每片山脚有不同的飘浮物：瀑布水珠、草籽、沙尘、秋叶、冰晶。
    float low=1-Smooth(profiles[mountain].woods-.06f,profiles[mountain].woods+.03f,play.altitude);
    if (mountain==4) { low=1-Smooth(.42f,.83f,play.altitude); }
    // 瀑布水珠改看实测落差，不再锁定原来的 46 米处。
    if (density>0 && low>0 && !(mountain==0 && (along<6 || along>springDistance[0]+12)))
    {
        constexpr Color colors[]={{209,244,234,255},{246,239,189,255},{235,183,123,255},
                                   {213,106,29,255},{216,241,253,255}};
        int cx=int(floorf(eye.x/3)),cz=int(floorf(eye.z/3));
        for (int i=0;i<81;i++)
        {
            int ix=cx+i%9-4,iz=cz+i/9-4;
            float seed=Hash(ix,iz);
            if (seed*.5f+.5f>density) { continue; }
            float age=fmodf(1+seed+time*(.16f+.043f*seed)+.14f*play.driftTime,1.f);
            Vector3 p{ix*3.f+Hash(ix+35,iz)+age*2.6f,0,iz*3.f+Hash(iz,ix)+sinf(age*6+seed)};
            Vector3 slope;
            float ground=SurfaceAt(p.x,p.z,slope);
            p.y=ground+.41f+age*1.32f+.23f*sinf(time*2+seed*5);
            if (mountain==0)
            {
                auto pool=WaterAt(p.z),upstream=WaterAt(p.z-6);
                if (!pool.width || !upstream.width || upstream.level-pool.level<3 ||
                    fabsf(p.x-pool.x)>pool.width+3) { continue; }
                p.y=fmaxf(ground,pool.level)+.2f+2.5f*age;
            }
            if (mountain==3) { p.y=ground+.1f+5.2f*(1-age); }
            float distance=Vector3Distance(p,eye);
            if (distance>10 || distance<.37f || !visible(p,.14f,2)) { continue; }
            float fade=low*sinf(age*PI)*(1-Smooth(6,10,distance))*(.23f+.77f*day);
            float width=mountain==3?.064f:.014f;
            Vector3 a=right*width*cosf(seed*5+time*3.6f),b=up*width+right*(width*.5f*sinf(time*3+seed));
            Color tint=mountain==3 && seed>.1f?Color{236,170,54,255}:colors[mountain];
            Triangle(p-a,p+b,p+a,Fade(tint,fade*.85f));
            Triangle(p-a,p-b,p+a,Fade(tint,fade*.63f));
        }
    }
    if (drawing)
    {
        rlEnd();
        rlSetTexture(0);
        rlDrawRenderBatchActive();
        rlEnableBackfaceCulling();
        rlEnableDepthMask();
    }
    if (!withSound) { return; } // 三脚架只看画面，环境声始终跟随玩家。
    if (screen==Climbing) { WildernessSound(fly,gnat,rumble,gust); }
    else { WildernessSound(0,0,0,0); }
}

