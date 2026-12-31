#include "Campfire.h"
#include "Climb.h"
#include "FieldCamp.h"
#include "ClimbSession.h"
#include "Expedition.h"
#include "MountainMesh.h"
#include "MountainUI.h"
#include "Multiplayer.h"
#include "SceneBatch.h"
#include "Settings.h"
#include "Wind.h"
#include "SnowNet/RoomClient.h"
#include "raymath.h"
#include <algorithm>
#include <cmath>

using snow::net::Campfire;
using snow::net::FireError;
using snow::net::fireKitMs;
using snow::net::fireRadius;
using snow::net::fireHeight;
using snow::net::maxRoomPlayers;

namespace
{
// 每帧取一次房间时间，取暖、火苗、三脚架和 HUD 都使用同一份剩余时间。
struct FireView
{
    Vector3 pos;
    unsigned id;
    float age,left,sinceFeed,brightness;
    int added;
    bool reachable,visible;
};
FireView activeFires[maxRoomPlayers];
int fireCount=0;
unsigned aimed=0;

// 原篝火视线检测移到 SceneBatch，与同伴救援共用同一套地形和树石遮挡。
#if 0
bool ClearSight(Vector3 eye,Vector3 flame)
{
    if (MeshBlocksSegment(eye,flame)) { return false; }
    // 树石沿用玩家碰撞的空间分格，只查近处这条短线。
    int steps=int(ceilf(Vector3Distance(eye,flame)/.2f));
    for (int i=1;i<steps;++i)
    {
        Vector3 p=Vector3Lerp(eye,flame,float(i)/steps);
        if (!CanWalk(p.x,p.z,p.y) || (!HasMountainMesh() && Height(p.x,p.z)>p.y)) { return false; }
    }
    return true;
}
#endif
}

void ResetCampfires()
{
    fireCount=0;
    aimed=0;
    fireGain.store(0);
}

void UpdateCampfires(const ClimbSession& play)
{
    auto& client=OnlineClient();
    // 只扣服务端已确认的次数。重连名单可以补回断线前已经成功但尚未收到的回执。
    /* v18 由 UpdateFieldCamp 一次核对全部库存，避免同一包燃料被重复扣除。
    if (client.FireUses()>run.fireUses)
    {
        unsigned used=client.FireUses()-run.fireUses;
        run.items[2]-=int(std::min(used,unsigned(run.items[2])));
        run.fireUses=client.FireUses();
    }
    */
    switch (client.TakeFireError())
    {
    case FireError::Expired: NotifyClimb("篝火已熄灭"); break;
    case FireError::Nearby: NotifyClimb("附近已有篝火，选中添柴"); break;
    case FireError::Full: NotifyClimb("房间内的篝火已达上限"); break;
    case FireError::Range: NotifyClimb("请靠近后重试"); break;
    default: break;
    }
    const double now=client.WorldSeconds();
    const bool wasWarm=run.warm;
    run.warm=false;
    int previousCount=fireCount;
    fireCount=0;
    aimed=0;
    float sound=0;
    for (const auto& hut:client.Huts())
    if (hut.placed && hut.endMs>now*1000)
    {
        float d=Vector3Distance({play.x,run.footY,play.z},{hut.x,hut.y,hut.z-2.25f});
        sound=fmaxf(sound,.9f*(1-Smooth(2,11,d)));
    }
    for (const auto& fire:client.Fires())
    {
        float age=fmaxf(0,float(now-fire.litMs*.001));
        float duration=(fire.endMs-fire.litMs)/1000.f;
        float left=duration-age;
        if (left<=0) { continue; }
        float fed=fire.endMs-fire.litMs>fireKitMs?fmaxf(0,float(now-fire.fedMs*.001)):100.f;
        float strength=(.92f+.09f*sinf(13*age)+.06f*sinf(21*age)+.62f*(1-Smooth(0,1.05f,fed)))
                       *(.48f+.52f*Smooth(0,4,left));
        Vector3 at{fire.x,fire.y,fire.z};
        float distance=Vector3Distance(at,{play.x,run.footY,play.z});
        bool visible=distance<12 && ClearSight({play.x,run.footY+eyeHeight,play.z},at+Vector3{0,.35f,0});
        bool close=visible && hypotf(play.x-at.x,play.z-at.z)<fireRadius && fabsf(run.footY-at.y)<fireHeight;
        // 同一帧收到多次添柴时，飘字按本次实际增加的时长合并，避免互相遮盖。
        int added=int(fireKitMs/1000);
        for (int i=fireCount;i<previousCount;++i)
        {
            const auto& prev=activeFires[i];
            if (prev.id!=fire.id) { continue; }
            int extra=int(roundf(duration-prev.age-prev.left));
            added=extra>0?extra+(prev.sinceFeed<.45f?prev.added:0):prev.added;
            break;
        }
        activeFires[fireCount++]={at,fire.id,age,left,fed,strength,added,close,visible};
        // 多人共享恢复，靠近两堆火也只算一次。
        run.warm|=close;
        sound=fmaxf(sound,strength*(1-Smooth(1.5f,10,distance))*(visible?1.f:.25f));
    }
    if (run.warm && !wasWarm) { run.fireHintUntil=GetTime()+2.6; }
    fireGain.store(screen==Climbing && IsWindowFocused()?sound:0.f);
}

bool FireTargeted() { return aimed!=0; }

void AimCampfire(const ClimbSession& play)
{
    if (run.falling || !play.locked || trip.camera || trip.tripodActive || play.cameraLift>.05f) { return; }
    auto& client=OnlineClient();
    if (run.selectedSlot==SlotWood)
    {
        // 只取准星射线实际命中的最近火堆。未瞄准时绝不退化为在脚下另起一堆火。
        Ray ray{play.camera.position,Vector3Normalize(play.camera.target-play.camera.position)};
        float best=6;
        for (int i=0;i<fireCount;++i)
        {
            const auto& fire=activeFires[i];
            if (!fire.reachable) { continue; }
            auto hit=GetRayCollisionSphere(ray,fire.pos+Vector3{0,.27f,0},.4f);
            if (hit.hit && hit.distance<best && ClearSight(ray.position,hit.point))
            {
                best=hit.distance;
                aimed=fire.id;
            }
        }
    }
    if (run.usedSlot!=SlotFire && run.usedSlot!=SlotWood) { return; }
    if (StoveTargeted()) { return; }
    if (run.sheltered) { NotifyClimb("屋内请瞄准炉子添加燃料"); return; }
    if (!run.items[2]) { NotifyClimb("没有剩余生火包"); return; }
    if (!run.equipped[2]) { NotifyClimb(TextFormat("按 %s 打开背包，携带生火包",Shortcut(ActBag))); return; }
    Campfire request{};
    if (run.usedSlot==SlotWood)
    {
        if (!aimed) { NotifyClimb("靠近并瞄准篝火"); return; }
        request.id=aimed;
    }
    else
    {
        if (run.warm) { NotifyClimb("附近已有篝火，选中添柴"); return; }
        Vector3 at=Vector3{play.x,0,play.z}+play.flat*1.35f;
        at.y=ShelterFloor(at.x,at.z,LayerHeight(at.x,at.z,run.footY));
        if (UnderRoof(at)) { NotifyClimb("屋内请使用炉子"); return; }
        if (fabsf(at.y-run.footY)>1.f || !CanWalk(at.x,at.z,at.y) || !MeshClear(at.x,at.z,at.y,.26f,.85f) ||
            (InWater(at.x,at.z) && at.y<WaterAt(at.z).level) || !ClearSight(play.camera.position,at+Vector3{0,.35f,0}))
        {
            NotifyClimb("请在前方空地生火");
            return;
        }
        request.x=at.x; request.y=at.y; request.z=at.z;
    }
    if (!client.TendFire(request)) { NotifyClimb("请稍后再试"); }
}

void ApplyFireLights(Shader shader,Vector3 eye)
{
    Vector4 lights[maxRoomPlayers];
    int count=0;
    if (multiplayer) for (const auto& lodge:fieldCamp.lodges)
    {
        const auto& hut=lodge.hut;
        if (!hut.placed || lodge.seconds<=0 || count>=maxRoomPlayers || Vector3DistanceSqr(eye,{hut.x,hut.y,hut.z})>=20*20) { continue; }
        lights[count++]={hut.x,hut.y+.8f,hut.z-1.5f,.85f+.06f*sinf(float(OnlineSeconds())*11)};
    }
    for (int i=0;multiplayer && i<fireCount && count<maxRoomPlayers;++i)
    {
        const auto& fire=activeFires[i];
        const auto& p=fire.pos;
        if (Vector3DistanceSqr(eye,p)<36*36)
        {
            lights[count++]={p.x,p.y+.5f,p.z,fire.brightness};
        }
    }
    SetShaderValue(shader,GetShaderLocation(shader,"fireCount"),&count,SHADER_UNIFORM_INT);
    if (count) { SetShaderValueV(shader,GetShaderLocation(shader,"fireLights[0]"),lights,SHADER_UNIFORM_VEC4,count); }
}

void DrawCampfires(const ClimbSession& play,Camera3D view,int& triangles)
{
    Vector3 forward=Vector3Normalize(view.target-view.position);
    Vector3 side=Vector3Normalize(Vector3CrossProduct(forward,view.up));
    Vector3 up=Vector3CrossProduct(side,forward);
    for (int i=0;i<fireCount;++i)
    {
        const auto& fire=activeFires[i];
        Vector3 p=fire.pos;
        if (!InFrustum({p-Vector3{.8f,0,.8f},p+Vector3{.8f,2.5f,.8f}})) { continue; }
        DrawFire(fire.age,p,fire.brightness);
        triangles+=4*(9+9*7);
        if (Vector3DistanceSqr(view.position,p)>36*36) { continue; }
        // 火星只用朝向镜头的三角片。添柴瞬间火星向外散开，不创建柴火模型或同步单粒位置。
        float burst=1-Smooth(.1f,1.1f,fire.sinceFeed);
        int sparks=4+int((10+24*burst)*settings.particles*.01f);
        for (int j=0;j<sparks;++j)
        {
            float a=2.4f*j+fire.id;
            float t=fmodf(fire.age*(.76f+.08f*(j%5))+j*.618f,1.f);
            float r=.08f+.16f*t+.4f*burst*t;
            Vector3 c=p+Vector3{cosf(a)*r+play.wind*t*t*.4f,.27f+t*(.78f+.8f*burst),sinf(a)*r};
            float size=(.017f+.014f*burst)*(1-t);
            DrawTriangle3D(c-side*size,c+side*size,c+up*(size*3),j%3?gold:apricot);
        }
        triangles+=sparks;
    }
}

void DrawCampfireHUD(const ClimbSession& play)
{
    // 准星只在添柴格出现。命中时收拢并变成金色，雪地上保留一圈暗边。
    if (play.locked && !run.falling && run.selectedSlot==SlotWood && play.cameraLift<.05f)
    {
        const auto center=UIPos(640,360);
        const bool ready=(aimed || StoveTargeted()) && run.equipped[2] && run.items[2]>0;
        float r=(ready?7.f:10.f)*scaleUI;
        Color color=ready?gold:paper;
        for (int i=0;i<4;++i)
        {
            DrawRing(center,r-2*scaleUI,r+2*scaleUI,90*i+12.f,90*i+78.f,9,ink);
            DrawRing(center,r-scaleUI,r+scaleUI,90*i+16.f,90*i+74.f,9,color);
        }
        DrawCircleV(center,2.8f*scaleUI,ink);
        DrawCircleV(center,1.7f*scaleUI,color);
    }

    int w=GetScreenWidth(),h=GetScreenHeight();
    Rectangle drawn[maxRoomPlayers];
    int count=0;
    // 只在近处显示，不向屏幕边缘投影方向。两堆重叠时优先保留准星命中的那一条。
    for (int pass=0;pass<2;++pass)
    for (int i=0;i<fireCount;++i)
    {
        const auto& fire=activeFires[i];
        bool target=aimed==fire.id;
        if (!fire.visible || target!=(pass==0)) { continue; }
        Vector3 anchor=fire.pos+Vector3{0,.77f,0};
        if (Vector3DotProduct(anchor-play.camera.position,play.camera.target-play.camera.position)<.25f) { continue; }
        Vector2 pin=GetWorldToScreenEx(anchor,play.camera,w,h);
        if (pin.x<0 || pin.x>w || pin.y<0 || pin.y>h) { continue; }
        float x=Clamp((pin.x-ox)/scaleUI-82,4-ox/scaleUI,1112+ox/scaleUI);
        float y=Clamp((pin.y-oy)/scaleUI-43,5-oy/scaleUI,553+oy/scaleUI);
        if (target) { y=fminf(y,310.f); } // 贴近火堆向下看时，不让火条盖住准星。
        Rectangle rect{x,y,164,34};
        bool overlap=false;
        for (int j=0;j<count;++j) { overlap|=CheckCollisionRecs(rect,drawn[j]); }
        if (overlap) { continue; }
        drawn[count++]=rect;

        // 暗色为已燃部分，橙色为剩余部分。刚添入的时间段短暂亮起，再并入火条。
        float total=fire.age+fire.left;
        float fill=154*fire.left/total;
        int elapsed=int(fire.age),left=int(ceilf(fire.left));
        Color heat=fire.left<=5?accents[2]:gold;
        Box(x,y,164,34,Fade(ink,target?.96f:.84f));
        Label(x+6,y+2,TextFormat("已燃 %02d:%02d",elapsed/60,elapsed%60),15,muted);
        Label(x+90,y+2,TextFormat("剩 %02d:%02d",left/60,left%60),15,heat);
        Box(x+5,y+22,154,7,{79,83,87,255});
        Box(x+5,y+22,fill,7,heat);
        if (fire.sinceFeed<1.65f)
        {
            float fade=1-Smooth(.6f,1.65f,fire.sinceFeed);
            float added=fminf(fill,154.f*fire.added/total);
            Box(x+5+fill-added,y+22,added,7,Fade(ivory,fade));
            float rise=y-24-14*fire.sinceFeed;
            const char* extra=TextFormat("+%d 秒",fire.added);
            CenterText(x+83,rise+1,extra,21,Fade(ink,fade));
            CenterText(x+82,rise,extra,21,Fade(gold,fade));
        }
    }
}
