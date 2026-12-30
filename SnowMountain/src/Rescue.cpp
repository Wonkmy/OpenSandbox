#include "Rescue.h"
#include "Climb.h"
#include "Climbers.h"
#include "ClimbSession.h"
#include "Expedition.h"
#include "Multiplayer.h"
#include "SceneBatch.h"
#include "Settings.h"
#include "Whistle.h"
#include "SnowNet/RoomClient.h"
#include "raymath.h"
#include <cmath>

using namespace snow::net;

namespace
{
unsigned RoomMs()
{
    return static_cast<unsigned>(static_cast<std::uint64_t>(OnlineSeconds()*1000));
}

float Elapsed(unsigned ms,unsigned start)
{
    return fmaxf(0,float(int(ms-start))*.001f);
}

// 先屈膝坐倒，起身时先撑地移重心，再伸腿。镜头和第三人称使用同一组时间点。
void BodyWeights(const Rescue& r,unsigned ms,float& down,float& brace)
{
    float fall=Elapsed(ms,r.downAt);
    float rise=r.state==Condition::Revived?Elapsed(ms,r.roseAt):0;
    down=Smooth(0,.78f,fall)*(1-Smooth(.23f,riseMs*.001f,rise));
    brace=Smooth(0,.27f,rise)*(1-Smooth(.31f,.86f,rise));
}

bool Reachable(const ClimbSession& play,const Rescue& r)
{
    Vector3 foot={play.x,run.footY,play.z},other={r.x,r.y,r.z};
    return Vector3DistanceSqr(foot,other)<=assistRadius*assistRadius &&
        ClearSight(foot+Vector3{0,1,0},other+Vector3{0,.5f,0});
}
}

bool TryDown()
{
    auto& client=OnlineClient();
    auto& a=run.aid;
    if (a.spent || client.Players().size()<2 || client.Status()!=State::InRoom) { return false; }
    a={};
    a.down=a.spent=true;
    a.fellAt=GetTime();
    run.sprint=run.recovery=0;
    run.usedSlot=-1;
    trip.camera=trip.tripodActive=false;
    trip.exposeAt=0;
    trip.printAt=-1;
    trip.zoom=1;
    return true;
}

void StopHelping()
{
    auto& a=run.aid;
    if (!a.target) { return; }
    if (!a.finishing) { OnlineClient().SendAssist(Assist::Cancel,a.target); }
    a.target=0;
    a.confirmedAt=0;
    a.finishing=false;
    a.release=Held(ActUse);
}

bool UpdateRescue(ClimbSession& play,float dt)
{
    auto& a=run.aid;
    auto& client=OnlineClient();
    const auto self=client.Self();
    const double now=GetTime();
    a.nearby=0;
    if (a.down)
    {
        const auto* r=client.RescueOf(self);
        if (!r)
        {
            // 如果发起倒地的瞬间断线，重连名单里可能还没有自己的记录。
            if (now-a.sentAt>2) { a.sentAt=0; }
            return true;
        }
        if (r->state==Condition::Failed)
        {
            a.down=false;
            run.outcome=a.giveUp>=1.5f?"放弃救援":"体力耗尽";
            screen=Result;
            EnableCursor();
            return true;
        }
        if (r->state==Condition::Revived)
        {
            a.rising=r->Rising(RoomMs());
            if (!a.rising)
            {
                a.down=false;
                run.energy=20;
                NotifyClimb("同伴已扶你起身   体力 +20");
            }
            return true;
        }
        if (a.giveUp<1.5f)
        {
            a.giveUp=Held(ActBack)?a.giveUp+dt:0;
            if (a.giveUp>=1.5f) { client.SendAssist(Assist::GiveUp,self); }
        }
        return true;
    }

    if (!a.target && client.Rescues().empty()) { return false; }
    const bool available=screen==Climbing && play.locked && IsWindowFocused() && !IsWindowMinimized() &&
        !settingsOpen && !trip.camera && !trip.tripodActive && play.cameraLift<.05f && !run.falling &&
        !Pressed(ActBack) && !Pressed(ActPause) && !Pressed(ActCamera) && !Pressed(ActTripod) &&
        !Pressed(ActBag) && !Pressed(ActMap) && !Pressed(ActTravel) && !Pressed(ActJournal) && !Pressed(ActCursor);
    const bool holding=Held(ActUse);
    if (!holding) { a.release=false; }
    const bool still=Vector2LengthSqr(MoveInput())<.01f;
    if (a.target)
    {
        const auto* r=client.RescueOf(a.target);
        if (r && r->state==Condition::Revived && r->helper==self)
        {
            if (Elapsed(RoomMs(),r->roseAt)<.65f) { return true; }
            NotifyClimb("救援成功   同伴已脱险");
            StopHelping();
            return false;
        }
        if (a.finishing && r && r->state==Condition::Down && r->helper==self) { return true; }
        if (!available || !holding || !still || !r || r->state!=Condition::Down ||
            (r->helper && r->helper!=self) || !Reachable(play,*r) ||
            (!r->helper && (a.confirmedAt || now-a.sentAt>1.5)))
        {
            StopHelping();
            return false;
        }
        if (r->helper==self && !a.confirmedAt) { a.confirmedAt=now; }
        // 持续按住，且服务器已确认开始，才允许发送一次完成请求。
        if (!a.finishing && a.confirmedAt && now-a.confirmedAt>=assistMs*.001)
        {
            a.finishing=client.SendAssist(Assist::Finish,a.target);
        }
        return true;
    }
    if (!available) { return false; }
    float best=assistRadius*assistRadius+.001f;
    for (const auto& r:client.Rescues())
    {
        if (r.state!=Condition::Down || r.id==self || r.helper) { continue; }
        float d=Vector3DistanceSqr({play.x,run.footY,play.z},{r.x,r.y,r.z});
        if (d<best && Reachable(play,r)) { a.nearby=r.id; best=d; }
    }
    if (!a.nearby || !holding || a.release || !still || now<a.nextTry) { return false; }
    a.nextTry=now+.55;
    a.target=a.nearby;
    a.sentAt=0; // 本帧由 SyncClimbers 先可靠发送停步位置，再发救援请求。
    return true;
}

void ApplyRescueCamera(ClimbSession& play)
{
    auto& a=run.aid;
    if (!a.down && !a.target && !a.kneel) { return; }
    auto& camera=play.camera;
    const auto& client=OnlineClient();
    const auto ms=RoomMs();
    if (a.down)
    {
        float fall=float(GetTime()-a.fellAt);
        float down=Smooth(0,.78f,fall),brace=0;
        const auto* r=client.RescueOf(client.Self());
        if (r && r->state==Condition::Revived) { BodyWeights(*r,ms,down,brace); }
        // 只偏移眼睛，不改碰撞高度。撑地时先低头，视野回正后再完全站直。
        float pitch=Lerp(play.pitch,.045f,down)-.22f*brace-.20f*sinf(PI*Smooth(0,.78f,fall));
        camera.position.y-=down*1.04f+.06f*brace;
        Vector3 dir=play.flat*cosf(pitch)+Vector3{0,sinf(pitch),0};
        camera.target=camera.position+dir;
        camera.up=Vector3RotateByAxisAngle({0,1,0},dir,-.52f*down*(1-.7f*brace));
        return;
    }
    // 施救者俯身看向同伴，松开或完成后平滑回到原视角。
    float dt=fminf(GetFrameTime(),.05f);
    a.kneel=Clamp(a.kneel+(a.target?dt/.38f:-dt/.32f),0,1);
    if (!a.kneel) { return; }
    float blend=Smooth(0,1,a.kneel);
    float aim=-.46f;
    if (const auto* r=client.RescueOf(a.target))
    {
        float dx=r->x-play.x,dz=r->z-play.z;
        aim=Clamp(atan2f(r->y-run.footY-.58f,fmaxf(.35f,hypotf(dx,dz))),-1.08f,.35f);
        if (dx*dx+dz*dz>.01f)
        {
            play.yaw+=std::remainder(atan2f(dx,-dz)-play.yaw,2*PI)*(1-expf(-dt*9));
            play.flat={sinf(play.yaw),0,-cosf(play.yaw)};
        }
    }
    camera.position.y-=.52f*blend;
    a.aim=Lerp(a.aim,aim,1-expf(-dt*12));
    float pitch=Lerp(play.pitch,a.aim,blend);
    camera.target=camera.position+play.flat*cosf(pitch)+Vector3{0,sinf(pitch),0};
}

void AnimateRescue(ClimberPose& pose,unsigned id,float dt)
{
    const auto& client=OnlineClient();
    const auto ms=RoomMs();
    pose.down=pose.brace=0;
    pose.rescueProgress=-1;
    float kneel=0,pull=0;
    for (const auto& r:client.Rescues())
    {
        if (r.state!=Condition::Down && r.state!=Condition::Failed && !r.Rising(ms)) { continue; }
        if (r.id==id)
        {
            BodyWeights(r,ms,pose.down,pose.brace);
            if (r.state==Condition::Down && r.helper && r.helper!=client.Self())
            {
                pose.rescueProgress=Clamp(Elapsed(ms,r.helpAt)/(assistMs*.001f),0,1);
            }
            pose.feet=Vector3Lerp(pose.feet,{r.x,r.y,r.z},Smooth(0,.45f,Elapsed(ms,r.downAt)));
            pose.pitch=Lerp(pose.pitch,-.24f,pose.down);
        }
        else if (r.helper==id)
        {
            float t=Elapsed(ms,r.helpAt);
            float rise=r.Rising(ms)?Elapsed(ms,r.roseAt):0;
            kneel=Smooth(0,.38f,t)*(1-Smooth(.18f,.96f,rise));
            pull=Smooth(.24f,.82f,t)*(.16f+.09f*sinf(t*5)+.72f*Smooth(0,.57f,rise));
        }
    }
    pose.kneel=fmaxf(kneel,pose.kneel-dt*3.1f);
    pose.pull=Lerp(pose.pull,pull,1-expf(-dt*18));
    float weight=fmaxf(pose.down,pose.kneel);
    pose.walk*=1-weight;
    pose.sprint*=1-weight;
    pose.pitch=Lerp(pose.pitch,-.46f,pose.kneel);
}

void DrawRescueHUD()
{
    const auto& a=run.aid;
    const auto& client=OnlineClient();
    const auto* r=client.RescueOf(a.down?client.Self():a.target);
    const auto ms=RoomMs();
    if (a.down)
    {
        const int h=GetScreenHeight();
        DrawRectangleGradientV(0,h*2/3,GetScreenWidth(),h/3+1,BLANK,{5,12,20,145});
        if (a.rising)
        {
            Tile(500,504,280,46);
            CenterText(640,516,"正在起身",21,teal);
            return;
        }
        float elapsed=r?Elapsed(ms,r->downAt):float(GetTime()-a.fellAt);
        int left=int(ceilf(fmaxf(0,downLimitMs*.001f-elapsed)));
        Tile(430,482,420,130);
        CenterText(640,496,TextFormat("等待同伴救援    %d 秒",left),23,left<=10?accents[2]:gold);
        int cooldown=WhistleSecondsLeft();
        CenterText(640,572,cooldown?TextFormat("求救哨  %d 秒    长按 %s 放弃",cooldown,Shortcut(ActBack)):
            TextFormat("%s  吹哨求救    长按 %s 放弃",Shortcut(ActWhistle),Shortcut(ActBack)),17,paper);
        if (a.giveUp>0) { Meter(458,599,364,a.giveUp/1.5f,accents[2]); }
        if (!r || !r->helper)
        {
            CenterText(640,536,"体力耗尽   本次攀登仅可获救一次",16,muted);
            return;
        }
    }
    else if (a.target)
    {
        Tile(460,408,360,70);
        CenterText(640,420,a.finishing?"正在扶起同伴":TextFormat("按住 %s   正在救援",Shortcut(ActUse)),19,paper);
    }
    else
    {
        if (a.nearby)
        {
            Tile(484,408,312,44);
            CenterText(640,420,TextFormat("停步长按 %s   救援同伴  3 秒",Shortcut(ActUse)),19,teal);
        }
        return;
    }
    float progress=r && r->helper?Clamp(Elapsed(ms,r->helpAt)/(assistMs*.001f),0,1):0;
    // 施救者看到满条时已真正按满，松键不会在往返延迟期间误取消。
    if (a.target) { progress=a.finishing?1.f:a.confirmedAt?fminf(.995f,float((GetTime()-a.confirmedAt)/(assistMs*.001))):0; }
    if (a.down) { CenterText(640,524,"同伴正在救援",16,teal); }
    Meter(a.down?458:480,a.down?549:455,a.down?364:320,progress,teal);
}
