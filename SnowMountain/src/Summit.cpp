#include "Summit.h"
#include "Climb.h"
#include "ClimbSession.h"
#include "Expedition.h"
#include "Gestures.h"
#include "MountainMesh.h"
#include "MountainScene.h"
#include "Multiplayer.h"
#include "SceneBatch.h"
#include "Settings.h"
#include "SnowNet/RoomClient.h"
#include "raymath.h"
#include <algorithm>
#include <cmath>
#include <deque>
#include <utility>

namespace
{
using snow::net::Peak;
using snow::net::PeakEvent;
struct SummitVisit
{
    Vector3 board{},landing{};
    PeakEvent last;
    bool teleport=false,ready=false,shot=false,asked=false,all=false;
    unsigned saved=0;
    double retry=0,celebrate=-10,noticeEnd=0,missedUntil=0;
    std::deque<std::string> notices;
    Font noticeFont{};
} visit;

int Elapsed(const PeakEvent& e)
{
    auto now=static_cast<unsigned>(static_cast<std::uint64_t>(OnlineSeconds()*1000));
    return std::max(0,int(now-e.ms));
}

bool AtPeak(const ClimbSession& play)
{
    return !run.falling && hypotf(play.x-summitPoint.x,play.z-summitPoint.z)<5 &&
        fabsf(run.footY-summitPoint.y)<4 && fabsf(run.footY-Height(play.x,play.z))<.25f;
}

bool Everyone()
{
    const auto& players=OnlineClient().Players();
    return players.size()>=2 && std::all_of(players.begin(),players.end(),[](const auto& m){ return m.summitMs!=0; });
}

void Notice(std::string text)
{
    if (visit.notices.size()<12) { visit.notices.push_back(std::move(text)); }
}

void UpdateNotices(bool visible)
{
    for (auto& text:OnlineClient().TakePeakNotices()) { Notice(std::move(text)); }
    if (!visible) { return; }
    if (visit.notices.empty() || GetTime()<visit.noticeEnd) { return; }
    if (visit.noticeEnd)
    {
        visit.notices.pop_front();
        if (visit.noticeFont.texture.id) { UnloadFont(visit.noticeFont); visit.noticeFont={}; }
        visit.noticeEnd=0;
    }
    if (visit.notices.empty()) { return; }
    // 退房后名单字库可能已更新，临时保留离开玩家的昵称。
    visit.noticeFont=MakeNicknameFont(visit.notices.front());
    visit.noticeEnd=GetTime()+2.35;
}

void CenterName(Font font,const char* text,float y,float size,float width,Color color)
{
    float measured=MeasureTextEx(font,text,size,1).x;
    if (measured>width) { size*=width/measured; }
    DrawTextEx(font,text,UIPos(640-MeasureTextEx(font,text,size,1).x*.5f,y),size*scaleUI,scaleUI,color);
}
}

void ResetSummit()
{
    if (visit.noticeFont.texture.id) { UnloadFont(visit.noticeFont); }
    visit={};
}

void StartSummit()
{
    ResetSummit();
    // 从实际峰旗向外找落脚点，优先选地面平缓、无遮挡的点，兼容自定义山体。
    Vector3 spots[7]{};
    for (int i=0;i<7;++i)
    {
        float best=1e9f;
        spots[i]=summitPoint;
        for (int j=0;j<72;++j)
        {
            float angle=PI+i*2*PI/7+(j%24)*PI/12;
            float r=1.45f+.54f*(j/24);
            Vector3 p=summitPoint+Vector3{r*cosf(angle),0,r*sinf(angle)};
            Vector3 slope{};
            if (!FloorAt(p.x,p.z,summitPoint.y+1, p.y,slope) || fabsf(p.y-summitPoint.y)>2.2f ||
                !CanWalk(p.x,p.z,p.y) || !MeshClear(p.x,p.z,p.y)) { continue; }
            float score=fabsf(p.y-summitPoint.y)+Vector3Length(slope)+.18f*r;
            for (int k=0;k<i;++k)
            {
                if (hypotf(p.x-spots[k].x,p.z-spots[k].z)<.82f) { score+=100; }
            }
            if (score<best) { best=score; spots[i]=p; }
        }
    }
    visit.board=spots[0];
    if (Vector3Distance(visit.board,summitPoint)<.1f) { visit.board.x-=.84f; }
    visit.landing=spots[1+std::clamp(OnlineSpawnSlot(),0,5)];
}

void ReachSummit()
{
    if (run.summitMs) { return; }
    run.summitMs=std::max(1u,unsigned(std::round(run.seconds*1000)));
    visit.celebrate=GetTime();
    // 收起取景器，让本人的庆祝反馈和同伴看到的欢呼同时出现。
    trip.camera=trip.tripodActive=false;
    trip.exposeAt=0;
    CancelGestureWheel();
    OnlineClient().SendPeak(Peak::Reach,run.summitMs);
    visit.retry=GetTime()+1;
    NotifyClimb(TextFormat("登顶成功    %s 结束攀登或申请合影",Shortcut(ActBack)));
}

void ReturnToSummit(ClimbSession& play)
{
    auto p=visit.landing;
    play.x=p.x; play.z=p.z; run.footY=p.y;
    play.y=p.y+eyeHeight;
    play.yaw=atan2f(summitPoint.x-p.x,p.z-summitPoint.z);
    play.pitch=0;
    play.flat={sinf(play.yaw),0,-cosf(play.yaw)};
    play.camera.position={p.x,play.y,p.z};
    play.camera.target=play.camera.position+play.flat;
    play.daylight=play.adapted=play.world.SunlightAt(p.x,p.z);
    play.moving=run.falling=false;
    run.drop=run.sprint=0; run.slide={};
    // 传送时把离峰架设的机位一起带回，保留原预览、变焦和 HUD 开关。
    if (trip.tripodActive)
    {
        trip.tripod.position=play.camera.position;
        trip.tripod.target=play.camera.target;
        trip.nextPreview=0;
    }
    trip.exposeAt=0;
    ++play.segment;
    run.alt=run.best;
}

bool NearSummitBoard(const ClimbSession& play)
{
    return multiplayer && hypotf(play.x-visit.board.x,play.z-visit.board.z)<2.5f &&
           fabsf(run.footY-visit.board.y)<1.6f && !MeshBlocksSegment(play.camera.position,visit.board+Vector3{0,1,0});
}

bool SummitCountdown() { return multiplayer && visit.teleport; }

bool SummitBusy()
{
    const auto& client=OnlineClient();
    auto phase=client.PeakState().kind;
    return phase==Peak::Cheer || (phase==Peak::Sharing && !client.PrintSaved());
}

bool UpdateSummit(ClimbSession& play)
{
    auto& client=OnlineClient();
    if (client.Status()!=snow::net::State::InRoom) { return false; }
    const auto e=client.PeakState();
    if (IsWindowMinimized() && e.kind!=Peak::Gather) { return false; }
    bool owner=e.actor==client.Self();
    for (const auto& m:client.Players())
    {
        if (m.id!=client.Self()) { continue; }
        if (m.summitMs) { run.summitMs=m.summitMs; run.seconds=m.summitMs*.001f; }
        else if (run.summitMs && GetTime()>=visit.retry)
        {
            client.SendPeak(Peak::Reach,run.summitMs);
            visit.retry=GetTime()+1;
        }
    }
    if (visit.last.kind!=e.kind || visit.last.token!=e.token)
    {
        visit.teleport=visit.shot=visit.ready=visit.asked=false;
        if (e.kind==Peak::Gather)
        {
            CancelGestureWheel();
            visit.teleport=!AtPeak(play);
            trip.exposeAt=0;
        }
        visit.missedUntil=0;
        if (e.kind==Peak::Frame && visit.last.kind==Peak::Cheer) { visit.missedUntil=GetTime()+3; }
        if (e.kind==Peak::Closed && visit.last.kind!=Peak::Done && !client.PrintSaved()) { Notice("峰顶合影已取消"); }
        if (e.kind==Peak::Cheer)
        {
            CancelGestureWheel();
            trip.exposeAt=0;
            if (!owner) { trip.camera=false; play.cameraLift=0; }
        }
        visit.last=e;
    }
    if (e.kind==Peak::Gather)
    {
        if (visit.teleport && Elapsed(e)<int(snow::net::assemblyMs)) { return true; }
        if (!AtPeak(play)) { ReturnToSummit(play); }
        visit.teleport=false;
        if (!visit.ready) { visit.ready=client.SendPeak(Peak::Ready); }
        return true;
    }
    if (client.PrintSaved() && visit.saved!=e.token)
    {
        visit.saved=e.token;
        Notice("合影已保存至相册");
    }
    UpdateNotices(screen==Climbing && !trip.camera && !GestureWheelOpen() && play.hud);
    bool all=Everyone();
    if (all && !visit.all && e.kind==Peak::Closed)
    { Notice(TextFormat("全员登顶    %s 申请合影",Shortcut(ActBack))); }
    visit.all=all;
    // 曝光结束就允许走动，不必在原地等照片压缩和上传。
    if (e.kind==Peak::Cheer && ((owner && !visit.shot) || Elapsed(e)<int(snow::net::exposureMs)+200))
    {
        trip.flash=fmaxf(0,trip.flash-GetFrameTime());
        return true;
    }
    return false;
}

float SummitCheerTime(std::uint32_t id)
{
    const auto& client=OnlineClient();
    const auto& e=client.PeakState();
    if (e.kind!=Peak::Cheer) { return -1; }
    float age=Elapsed(e)*.001f;
    if (age>2.6f && (e.actor!=client.Self() || visit.shot)) { return -1; }
    for (const auto& m:client.PhotoGroup())
    {
        if (m.id==id) { return Clamp(age,.05f,2.5f); }
    }
    return -1;
}

bool SummitExposing()
{
    if (!multiplayer) { return false; }
    const auto& c=OnlineClient();
    return c.PeakState().kind==Peak::Cheer && c.PeakState().actor==c.Self();
}

bool SummitShutter(bool ready,bool& shoot)
{
    if (!multiplayer) { return false; }
    auto& client=OnlineClient();
    const auto& e=client.PeakState();
    if (e.kind==Peak::Gather) { return true; }
    if (e.kind!=Peak::Frame && e.kind!=Peak::Cheer) { return false; }
    if (e.actor!=client.Self()) { return e.kind==Peak::Cheer; }
    if (e.kind==Peak::Cheer)
    {
        if (!visit.shot && ready && Elapsed(e)>=int(snow::net::exposureMs))
        {
            visit.shot=true;
            if (!trip.tripodActive || screen!=Climbing) { client.SendPeak(Peak::Cancel); }
            else { shoot=true; }
        }
        return true;
    }
    if (screen==Climbing && IsWindowFocused() && !GestureInputActive() && trip.tripodActive &&
        !visit.asked && ready && Pressed(ActPhoto))
    {
        visit.asked=client.SendPeak(Peak::Shutter);
    }
    return trip.tripodActive;
}

void DrawSummitBoard(int& triangles,Vector3 eye,float light)
{
    Vector3 b=visit.board;
    if (Vector3DistanceSqr(b,eye)>55*55) { return; }
    auto block=[&](float x,float y,float z,float w,float h,float d,Color tint)
    {
        DrawCube(b+Vector3{x,y,z},w,h,d,ColorBrightness(tint,-.55f*(1-light)));
        triangles+=12;
    };
    Color wood={105,69,42,255},bronze={214,155,81,255};
    for (int side:{-1,1})
    {
        block(side*.47f,.33f,0,.10f,2.12f,.13f,wood);
        block(side*.47f,1.42f,0,.15f,.05f,.17f,bronze);
    }
    block(0,1.10f,0,1.34f,.69f,.12f,wood);
    block(0,1.10f,0,1.22f,.58f,.14f,{23,54,61,255});
    block(0,1.475f,0,1.44f,.08f,.22f,paper);
    // 两面都有金色山峰徽章和六个席位的铜钉，登顶后按本人席位点亮。
    unsigned lit=0;
    for (const auto& m:OnlineClient().Players()) { if (m.summitMs) { lit|=1u<<m.slot; } }
    for (int i=0;i<6;++i) { block(-.45f+i*.18f,.91f,0,.092f,.062f,.16f,(lit&(1u<<i))?gold:wood); }
    for (int side:{-1,1})
    {
        float z=.076f*side;
        DrawTriangle3D(b+Vector3{-.34f*side,1.016f,z},b+Vector3{.12f*side,1.016f,z},b+Vector3{-.11f*side,1.32f,z},bronze);
        DrawTriangle3D(b+Vector3{-.02f*side,1.016f,z},b+Vector3{.34f*side,1.016f,z},b+Vector3{.16f*side,1.23f,z},gold);
        triangles+=2;
    }
}

ClimbAction DrawSummitList()
{
    auto& client=OnlineClient();
    MenuPanel(346,75,588,570,Banner::Summit,119,.14f);
    CenterText(640,108,"登顶纪念牌",33,gold);
    CenterText(640,160,TextFormat("%s    /    %d m",routes[mountain].name,routes[mountain].peak),21,teal);
    Label(414,212,"登顶队员",18,muted);
    Label(780,212,"首次用时",18,muted);
    int row=0;
    for (const auto& m:client.Players())
    {
        if (!m.summitMs) { continue; }
        float y=245.f+row++*43;
        Box(393,y,494,38,m.id==client.Self()?panel:ink);
        Label(409,y+8,TextFormat("%02d",m.slot+1),18,accents[m.slot]);
        DrawTextEx(RoomNameFont(),m.name.c_str(),UIPos(456,y+7),20*scaleUI,scaleUI,paper);
        unsigned seconds=m.summitMs/1000;
        Label(782,y+8,TextFormat("%02u:%02u",seconds/60,seconds%60),19,teal);
    }
    if (!row) { CenterText(640,342,"暂无登顶记录",20,muted); }
    CenterText(640,516,TextFormat("当前房间   %d / %d 人登顶",row,int(client.Players().size())),18,muted);
    if (Button(389,559,172,51,"返回") || MenuBack()) { return ClimbAction::Resume; }
    auto phase=client.PeakState().kind;
    bool can=Everyone() && (phase==Peak::Closed || phase==Peak::Collect);
    if (Button(578,559,313,51,phase==Peak::Done?"已完成合影":"申请全员合影",can,can))
    {
        client.SendPeak(Peak::Request);
        return ClimbAction::Resume;
    }
    return ClimbAction::Idle;
}

void DrawSummitHUD(const ClimbSession& play)
{
    auto& client=OnlineClient();
    const auto& e=client.PeakState();
    if (visit.teleport)
    {
        float left=fmaxf(0,(float(snow::net::assemblyMs)-Elapsed(e))*.001f);
        DrawRectangle(0,0,GetScreenWidth(),GetScreenHeight(),Fade(ink,.57f));
        CenterText(640,284,"峰顶合影",25,teal);
        CenterText(640,331,TextFormat("%d",int(ceilf(left))),60,gold);
        CenterText(640,418,"即将传送至峰顶",21,paper);
        return;
    }
    if (screen!=Climbing || GestureWheelOpen()) { return; }
    const char* hint=nullptr;
    bool owner=e.actor==client.Self();
    if (trip.camera && e.kind!=Peak::Frame) { return; }
    if (e.kind==Peak::Collect) { hint="正在选择摄影者"; }
    if (e.kind==Peak::Gather) { hint="正在等待同伴抵达峰顶"; }
    if (e.kind==Peak::Frame)
    {
        if (GetTime()<visit.missedUntil) { hint="有人未入镜，请调整机位再拍"; }
        else if (owner) { hint=trip.tripodActive?TextFormat("全员入镜后按 %s 合影",Shortcut(ActPhoto)):
            TextFormat("你是摄影者    %s 架设三脚架    %s 打开菜单",Shortcut(ActTripod),Shortcut(ActBack)); }
        else
        {
            for (const auto& m:client.PhotoGroup())
            {
                if (m.id==e.actor) { hint=TextFormat("请站到机位 %02d 前，等待摄影者拍照",m.slot+1); break; }
            }
        }
    }
    if (e.kind==Peak::Cheer) { hint=Elapsed(e)<int(snow::net::exposureMs)?"一起欢呼！":"正在冲洗合影"; }
    if (e.kind==Peak::Sharing && !client.PrintSaved()) { hint="正在同步合影"; }
    if (!hint && !trip.tripodActive && play.hud && !run.aid.nearby && !run.aid.target && NearSummitBoard(play))
    { hint=TextFormat("%s   查看登顶纪念牌",Shortcut(ActUse)); }
    if (hint)
    {
        Tile(394,506,492,39);
        CenterText(640,515,hint,18,gold);
    }
    if (!play.hud || trip.camera) { return; }
    if (!visit.notices.empty() && visit.noticeEnd>GetTime())
    {
        Tile(408,158,464,44);
        CenterName(visit.noticeFont.texture.id?visit.noticeFont:uiFont,visit.notices.front().c_str(),169,20,435,teal);
    }
    float t=float(GetTime()-visit.celebrate);
    if (t<0 || t>=2.6f) { return; }
    float fade=Smooth(0,.15f,t)*(1-Smooth(1.9f,2.6f,t));
    for (int i=0;i<32;++i)
    {
        float angle=i*2.4f,r=(1-expf(-3*t))*(107+(i%7)*17);
        Vector2 at=UIPos(640+r*cosf(angle),313+.71f*r*sinf(angle)+20*t*t);
        DrawRectanglePro({at.x,at.y,4*scaleUI,9*scaleUI},{},angle*RAD2DEG+205*t,Fade(i%2?gold:teal,fade));
    }
    Tile(479,276,322,94);
    CenterText(640,289,"成功登顶",31,Fade(gold,fade));
    CenterText(640,333,TextFormat("%s   %02d:%02d",routes[mountain].name,int(run.seconds)/60,int(run.seconds)%60),20,Fade(paper,fade));
}
