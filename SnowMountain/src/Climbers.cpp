#include "Climbers.h"
#include "Climb.h"
#include "ClimbSession.h"
#include "Expedition.h"
#include "Multiplayer.h"
#include "SnowNet/RoomClient.h"
#include "raymath.h"
#include "rlgl.h"
#include <algorithm>
#include <cmath>
#include <vector>

using snow::net::Motion;
using snow::net::Gait;
using snow::net::Member;

namespace
{
constexpr double sendInterval=.05,bufferTime=.12;
struct Sample
{
    Motion motion;
    double time; // 该动作应在本机显示的时刻
};
struct Remote
{
    Member member;
    std::vector<Sample> samples;
    ClimberPose pose;
    double received=0;
    bool relocate=false;
};
std::vector<Remote> others;
double nextSend=0,lastFrame=0;
std::uint8_t lastSegment=0;

Vector3 Position(const Motion& p) { return {p.x,p.y,p.z}; }

float Turn(float from,float to,float t)
{
    // 359° 到 1° 只转过 2°。
    return std::remainder(from+std::remainder(to-from,2*PI)*t,2*PI);
}

void PushSample(Remote& player,const Motion& motion,double now)
{
    auto& samples=player.samples;
    double time=now+bufferTime;
    if (!samples.empty())
    {
        const auto& previous=samples.back();
        // 无符号差值兼容毫秒计数回绕，忽略重复和倒序的位置。
        std::uint32_t elapsed=motion.ms-previous.motion.ms;
        if (!elapsed || elapsed>=0x80000000u) { return; }
        float gap=Vector3Distance(Position(motion),Position(previous.motion));
        if (motion.segment!=previous.motion.segment || gap>3.f || elapsed>650)
        {
            // 传送和重开只在新旧落点淡出、淡入，不沿连线穿过山体。
            player.relocate=motion.segment!=previous.motion.segment || gap>.6f;
            samples.clear();
        }
        else
        {
            // 用发送端实时间隔还原一组连到的包。小幅校准播放时钟，避免把到包抖动变成速度变化。
            double expected=previous.time+elapsed*.001;
            time=expected+std::clamp((time-expected)*.04,-.002,.002);
        }
    }
    else
    {
        player.pose.feet=Position(motion);
        player.pose.yaw=motion.yaw;
        player.pose.pitch=motion.pitch;
    }
    if (samples.size()>=12) { samples.erase(samples.begin()); }
    samples.push_back({motion,time});
    player.received=now;
}

void Animate(Remote& player,double now,float dt)
{
    auto& samples=player.samples;
    if (samples.empty()) { return; }
    auto& pose=player.pose;
    if (player.relocate)
    {
        pose.alpha=fmaxf(0,pose.alpha-dt*10);
        if (pose.alpha>0) { return; }
        pose={};
        pose.feet=Position(samples.front().motion);
        pose.yaw=samples.front().motion.yaw;
        pose.pitch=samples.front().motion.pitch;
        player.relocate=false;
    }
    // 短时丢包先停步，长时间无样本则隐去；退房由可靠名单即时移除。
    bool stale=now-player.received>1.5;
    pose.alpha=Clamp(pose.alpha+dt*(stale?-4.f:5.f),0,1);
    while (samples.size()>2 && samples[1].time<=now) { samples.erase(samples.begin()); }
    const auto& a=samples.front();
    const auto& b=samples[samples.size()>1?1:0];
    float span=float(b.time-a.time);
    float t=span>0?Clamp(float(now-a.time)/span,0,1):0;
    Vector3 segment=Position(b.motion)-Position(a.motion);
    Vector3 target=Position(a.motion)+segment*t;
    Gait gait=t<.5f?a.motion.gait:b.motion.gait;
    if (now>b.time && span>.01f && gait!=Gait::Idle)
    {
        // 最多预测 60 毫秒，随后停在最后的可信位置附近，不无限延长移动。
        float extra=std::min(.06f,float(now-b.time));
        target+=Vector3ClampValue(segment/span,0,7)*extra;
    }
    float blend=1-expf(-dt*32);
    Vector3 old=pose.feet;
    // 网络恢复时限制追赶速度，避免积压的半秒位移在一帧内冲完。
    Vector3 correction=(target-old)*blend;
    float speedLimit=gait==Gait::Slide?12.f:6.4f;
    Vector3 horizontal=Vector3ClampValue({correction.x,0,correction.z},0,speedLimit*dt);
    pose.feet=old+horizontal+Vector3{0,Clamp(correction.y,-14*dt,11*dt),0};
    pose.yaw=Turn(pose.yaw,Turn(a.motion.yaw,b.motion.yaw,t),blend);
    pose.pitch=Lerp(pose.pitch,Lerp(a.motion.pitch,b.motion.pitch,t),blend);
    Vector3 travel=pose.feet-old;
    travel.y=0;
    float distance=Vector3Length(travel);
    if (distance>.0001f)
    {
        // 横移或反向时让脚步经过中间姿势，避免一帧内左右换脚。
        pose.direction=Vector3Lerp(pose.direction,Vector3Normalize(travel),1-expf(-dt*18));
    }
    // 步相只跟随水平位移，原地转身不踏步，走跑切换不从第一帧重播。
    float moving=dt>0?Smooth(.05f,1.25f,distance/dt):0;
    float ease=1-expf(-dt*13);
    pose.slide=Lerp(pose.slide,gait==Gait::Slide?moving:0,ease);
    pose.walk=Lerp(pose.walk,moving*(1-pose.slide),ease);
    pose.sprint=Lerp(pose.sprint,gait==Gait::Run?moving:0,ease);
    pose.step=fmodf(pose.step+distance*Lerp(4.25f,3.05f,pose.sprint),2*PI);
    pose.breath=sinf(float(now*2.2)+float(player.member.id%17));
}
}

void ClearClimbers()
{
    others.clear();
    nextSend=lastFrame=0;
}

void SyncClimbers(snow::net::RoomClient& client,const ClimbSession& play)
{
    double now=GetTime();
    float dt=lastFrame?float(std::clamp(now-lastFrame,0.,.08)):0;
    lastFrame=now;
    if (now>=nextSend || play.segment!=lastSegment)
    {
        // 帧率低时只发最新姿态，不补发同一位置。菜单和失焦时仍发送站立状态。
        nextSend+=sendInterval;
        if (nextSend<=now || play.segment!=lastSegment) { nextSend=now+sendInterval; }
        lastSegment=play.segment;
        Motion pose{};
        pose.ms=static_cast<std::uint32_t>(static_cast<std::uint64_t>(now*1000));
        pose.segment=play.segment;
        pose.x=play.x; pose.y=run.footY; pose.z=play.z;
        pose.yaw=std::remainder(play.yaw,2*PI);
        pose.pitch=play.pitch;
        if (screen==Climbing && !IsWindowMinimized() && play.moving)
        {
            pose.gait=run.falling?Gait::Slide:run.sprint>.5f?Gait::Run:Gait::Walk;
        }
        client.SendMotion(pose);
    }

    const auto& members=client.Players();
    std::erase_if(others,[&](const Remote& p)
    {
        return std::none_of(members.begin(),members.end(),[&](const Member& m){ return m.id==p.member.id; });
    });
    for (const auto& motion:client.Movements())
    {
        auto found=std::find_if(others.begin(),others.end(),[&](const Remote& p){ return p.member.id==motion.id; });
        if (found==others.end())
        {
            auto it=std::find_if(members.begin(),members.end(),[&](const Member& m){ return m.id==motion.id; });
            if (it==members.end() || it->id==client.Self()) { continue; }
            others.push_back(Remote{*it});
            found=others.end()-1;
            found->samples.reserve(12);
        }
        PushSample(*found,motion,now);
    }
    for (auto& p:others)
    {
        Animate(p,now,dt);
        // 在脚下这一层采样，平滑相邻三角面之间的坡度变化，避免膝盖突然弹起。
        auto& pose=p.pose;
        Vector3 slope{};
        const Vector3 foot=pose.feet;
        pose.grounded=pose.slide<.5f && Vector3DistanceSqr(foot,play.camera.position)<47*47 &&
            FloorAt(foot.x,foot.z,foot.y+.35f,pose.ground,slope) && fabsf(pose.ground-foot.y)<.35f;
        pose.slope=Vector3Lerp(pose.slope,pose.grounded?Vector3ClampValue(slope,0,1.65f):Vector3{},1-expf(-dt*16));
    }
}

// 用观察者的右轴与上轴构造世界空间文字，保持朝向和屏幕字号，仍由山体深度遮挡。
static void DrawNickname(const Remote& player,Camera3D view,float distance)
{
    Vector3 anchor=player.pose.feet+Vector3{0,2.03f,0};
    Vector3 forward=Vector3Normalize(view.target-view.position);
    float depth=Vector3DotProduct(anchor-view.position,forward);
    if (depth<.3f) { return; }
    Vector3 right=Vector3Normalize(Vector3CrossProduct(forward,view.up));
    Vector3 down=Vector3CrossProduct(forward,right);
    float unit=2*depth*tanf(view.fovy*DEG2RAD*.5f)/std::max(1,GetScreenHeight());
    float size=Clamp(GetScreenHeight()*.024f,16,27)*(1-.24f*Smooth(12,70,distance));
    float matrix[]={
        right.x*unit,right.y*unit,right.z*unit,0,
        down.x*unit,down.y*unit,down.z*unit,0,
        forward.x*.00001f,forward.y*.00001f,forward.z*.00001f,0,
        anchor.x,anchor.y,anchor.z,1
    };
    Font font=RoomNameFont();
    const char* name=player.member.name.c_str();
    Vector2 pos=MeasureTextEx(font,name,size,1)*-.5f;
    rlPushMatrix();
    rlMultMatrixf(matrix);
    DrawTextEx(font,name,pos+Vector2{1,1},size,1,Fade(BLACK,player.pose.alpha));
    DrawTextEx(font,name,pos,size,1,Fade(WHITE,player.pose.alpha));
    rlPopMatrix();
}

void DrawClimbers(const ClimbSession& play,Camera3D view,Vector3 lamp,int& triangles,int& vertices)
{
    if (others.empty()) { return; }
    // 所有登山者合为一批。相机贴入同伴时隐去模型，避免背包或头部遮住整个视野。
    constexpr Vector3 extent={.87f,1.17f,.87f};
    bool drawing=false;
    for (const auto& player:others)
    {
        const auto& pose=player.pose;
        Vector3 center=pose.feet+Vector3{0,1,0};
        if (pose.alpha<=0 || !InFrustum({center-extent,center+extent})) { continue; }
        float distance=Vector3Distance(view.position,center);
        float fade=Smooth(.30f,.62f,Vector3Distance(view.position,pose.feet+Vector3{0,1.55f,0}));
        if (fade<=0) { continue; }
        if (!drawing)
        {
            rlDisableBackfaceCulling();
            rlSetTexture(rlGetTextureIdDefault());
            rlBegin(RL_TRIANGLES);
            drawing=true;
        }
        ClimberPose visible=pose;
        visible.alpha*=fade;
        int faces=DrawClimberModel(visible,play,lamp,distance);
        triangles+=faces;
        vertices+=faces*3;
    }
    if (!drawing) { return; }
    rlEnd();
    rlDrawRenderBatchActive();
    // 字形的透明区不写深度。取景和拍照不把昵称烙进照片。
    if (play.hud && !trip.camera && play.cameraLift<.05f)
    {
        rlDisableDepthMask();
        for (const auto& player:others)
        {
            const auto& pose=player.pose;
            Vector3 center=pose.feet+Vector3{0,1,0};
            if (pose.alpha<=0 || !InFrustum({center-extent,center+extent})) { continue; }
            if (Vector3DistanceSqr(view.position,pose.feet+Vector3{0,1.55f,0})<.38f) { continue; }
            DrawNickname(player,view,Vector3Distance(view.position,center));
        }
        rlDrawRenderBatchActive();
        rlEnableDepthMask();
    }
    rlEnableBackfaceCulling();
}
