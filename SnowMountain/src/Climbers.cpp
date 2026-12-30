#include "Climbers.h"
#include "Gestures.h"
#include "Summit.h"
#include "Climb.h"
#include "ClimbSession.h"
#include "Expedition.h"
#include "Multiplayer.h"
#include "Whistle.h"
#include "SnowNet/RoomClient.h"
#include "raymath.h"
#include "rlgl.h"
#include "external/glad.h"
#include <algorithm>
#include <cmath>
#include <vector>

using snow::net::Motion;
using snow::net::MotionRange;
using snow::net::Gait;
using snow::net::Member;

namespace
{
// constexpr double sendInterval=.05,bufferTime=.12; // 原来统一按 20 Hz 发送和播放。
constexpr double sendInterval=.1;
struct Sample
{
    Motion motion;
    double time; // 该动作应在本机显示的时刻
};
struct Remote
{
    Member member;
    snow::net::Tripod stand;
    std::vector<Sample> samples;
    ClimberPose pose;
    Vector3 floorPoint{},floorSlope{}; // 静止时复用同一落脚点的地面采样。
    double received=0;
    bool relocate=false;
    std::uint8_t shutter=0;
};
std::vector<Remote> others;
Remote photographer; // 第一人称不画自己，三脚架取景与拍摄时绘制。
double nextSend=0,lastFrame=0,nextSiteCheck=0,nextHeartbeat=0;
// std::uint8_t lastSegment=0; // 传送段号与其他关键状态一起和 sentPose 比较。
Motion sentPose{};
unsigned knownRoster=0;

Vector3 Position(const Motion& p) { return {p.x,p.y,p.z}; }

float Turn(float from,float to,float t)
{
    // 359° 到 1° 只转过 2°。
    return std::remainder(from+std::remainder(to-from,2*PI)*t,2*PI);
}

void PushSample(Remote& player,const Motion& motion,double now)
{
    auto& samples=player.samples;
    // 缓冲覆盖该距离档的一个正常更新间隔。站定后不需要为远景额外等待一秒。
    const double buffer=motion.gait==Gait::Idle || motion.range==MotionRange::Near ? .20 :
                        motion.range==MotionRange::Middle ? .44 : 1.10;
    double time=now+buffer;
    if (!samples.empty())
    {
        const auto& previous=samples.back();
        // 旧版使用完整的 uint32 时间戳。现在每 65.536 秒回绕，长时间断流后直接建立新基准。
        const bool expired=now-player.received>3.5;
        const auto elapsed=static_cast<std::uint16_t>(motion.ms-previous.motion.ms);
        if (!expired && (!elapsed || elapsed>=0x8000u)) { return; }
        float gap=Vector3Distance(Position(motion),Position(previous.motion));
        // 旧版 gap>3.f || elapsed>650 会把一秒一次的远景奔跑误判为传送。
        if (motion.segment!=previous.motion.segment || expired || gap>3.f+elapsed*.016f)
        {
            // 传送和重开只在新旧落点淡出、淡入，不沿连线穿过山体。
            player.relocate=motion.segment!=previous.motion.segment || gap>.6f;
            samples.clear();
        }
        else if ((motion.gait==Gait::Slide)!=(previous.motion.gait==Gait::Slide))
        {
            // 踏空和落地立即切换；继续用每帧的位移上限平滑跟随，不等待旧的远景样本。
            samples.clear();
            time=now;
        }
        else
        {
            // 用发送端实时间隔还原一组连到的包。小幅校准播放时钟，避免把到包抖动变成速度变化。
            // 静止心跳间隔较长，起步和转向仍只用一个动作周期衔接，避免突然慢半拍。
            if (elapsed>150 && previous.motion.gait==Gait::Idle)
            {
                // 补一个停留点，不改之前的时间，否则急停后会把最后一步倒放。
                time=std::max(time,previous.time+.001);
                if (previous.time<time-sendInterval && samples.size()<11)
                {
                    samples.push_back({previous.motion,time-sendInterval});
                }
            }
            else
            {
                double expected=previous.time+elapsed*.001;
                // 跨档时及时调整缓冲，但不得把新样本排到上一帧之前。
                if (previous.motion.range!=motion.range || motion.gait==Gait::Idle || std::abs(time-expected)>.30)
                {
                    time=std::max(previous.time+.025,time);
                }
                else
                {
                    time=expected+std::clamp((time-expected)*.08,-.012,.012);
                }
            }
        }
    }
    else
    {
        player.pose.feet=Position(motion);
        player.pose.yaw=motion.yaw;
        player.pose.pitch=motion.pitch;
        player.shutter=motion.shutter;
    }
    if (samples.size()>=12) { samples.erase(samples.begin()); }
    samples.push_back({motion,time});
    player.received=now;
    player.stand=motion.stand;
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
        player.shutter=samples.front().motion.shutter;
        player.relocate=false;
    }
    // 短时丢包先停步，长时间无样本则隐去；退房由可靠名单即时移除。
    // bool stale=now-player.received>1.5; // 每秒一次的站立保活允许漏收两次。
    bool stale=now-player.received>3.5;
    pose.alpha=Clamp(pose.alpha+dt*(stale?-4.f:5.f),0,1);
    while (samples.size()>2 && samples[1].time<=now) { samples.erase(samples.begin()); }
    const auto& a=samples.front();
    const auto& b=samples[samples.size()>1?1:0];
    float span=float(b.time-a.time);
    float t=span>0?Clamp(float(now-a.time)/span,0,1):0;
    Vector3 segment=Position(b.motion)-Position(a.motion);
    Vector3 target=Position(a.motion)+segment*t;
    // 旧版 const auto& action=t<.5f?a.motion:b.motion 会让快门和灯光等到远景位置播完。
    // 最新动作立即生效，只有位置和步相使用延后播放的样本。
    const auto& action=samples.back().motion;
    Gait gait=t<.5f?a.motion.gait:b.motion.gait;
    if (action.gait==Gait::Slide || gait==Gait::Slide) { gait=action.gait; }
    // float lift=Lerp(float(a.motion.camera),float(b.motion.camera),t)/255.f;
    // 和手持相机使用相同的举起、收起时长。只同步开关，玩家中途松手可以直接反向播放。
    pose.camera=action.stand.placed?0:Clamp(pose.camera+(action.camera?dt/.43f:-dt/.32f),0,1);
    pose.zoom=Lerp(pose.zoom,action.zoom/255.f,1-expf(-dt*16));
    pose.lamp=Lerp(pose.lamp,action.lamp?1.f:0.f,1-expf(-dt*26));
    pose.flash=fmaxf(0,pose.flash-dt*6);
    if (player.shutter!=action.shutter)
    {
        player.shutter=action.shutter;
        pose.flash=1;
    }
    if (now>b.time && span>.01f && gait!=Gait::Idle)
    {
        // 只对短时缺包作有限预测，避免从悬崖边继续走出去。
        float extra=std::min(b.motion.range==MotionRange::Near?.10f:.18f,float(now-b.time));
        target+=Vector3ClampValue(segment/span,0,7)*extra;
    }
    float blend=1-expf(-dt*32);
    Vector3 old=pose.feet;
    // 网络恢复时限制追赶速度，避免积压的半秒位移在一帧内冲完。
    Vector3 correction=(target-old)*blend;
    float speedLimit=gait==Gait::Slide?12.f:6.4f;
    Vector3 horizontal=Vector3ClampValue({correction.x,0,correction.z},0,speedLimit*dt);
    pose.feet=old+horizontal+Vector3{0,Clamp(correction.y,-14*dt,11*dt),0};
    // 灯束和拍摄朝向跟随最新输入，不让光斑落后于开灯、转身的动作。
    const bool aiming=action.lamp || action.camera;
    const float turnBlend=aiming?1-expf(-dt*16):blend;
    pose.yaw=Turn(pose.yaw,aiming?action.yaw:Turn(a.motion.yaw,b.motion.yaw,t),turnBlend);
    pose.pitch=Lerp(pose.pitch,aiming?action.pitch:Lerp(a.motion.pitch,b.motion.pitch,t),turnBlend);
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
    // pose.slide=Lerp(pose.slide,gait==Gait::Slide?moving:0,ease); // 垂直坠落时水平位移可能为零。
    pose.slide=Lerp(pose.slide,gait==Gait::Slide?1.f:0.f,ease);
    pose.walk=Lerp(pose.walk,moving*(1-pose.slide),ease);
    pose.sprint=Lerp(pose.sprint,gait==Gait::Run?moving:0,ease);
    pose.step=fmodf(pose.step+distance*Lerp(4.25f,3.05f,pose.sprint),2*PI);
    pose.breath=sinf(float(now*2.2)+float(player.member.id%17));
}
}

void ClearClimbers()
{
    others.clear();
    photographer={};
    nextSend=lastFrame=nextSiteCheck=nextHeartbeat=0;
    sentPose={};
    knownRoster=0;
}

void SyncClimbers(snow::net::RoomClient& client,const ClimbSession& play)
{
    double now=GetTime();
    float dt=lastFrame?float(std::clamp(now-lastFrame,0.,.08)):0;
    lastFrame=now;
    // 先看关键动作，不让本地操作等待位置采样周期。
    Motion pose{};
    pose.segment=play.segment;
    pose.lamp=run.lampOn && screen!=Result;
    // pose.camera=static_cast<std::uint8_t>(play.cameraLift*255.f+.5f); // 不再逐帧发送举机进度。
    pose.camera=trip.camera?255:0;
    pose.shutter=play.shutter;
    pose.stand.placed=trip.tripodActive;
    if (screen==Climbing && !IsWindowMinimized() && (play.moving || run.falling))
    {
        pose.gait=run.falling?Gait::Slide:run.sprint>.5f?Gait::Run:Gait::Walk;
    }
    // 倒地或抵达两米边界立即长按时，最后一步和开始指令要在同一条可靠通道按序送达。
    const bool beginRescue=(run.aid.down || run.aid.target) && !run.aid.sentAt;
    const bool important=beginRescue || snow::net::ImportantChange(sentPose,pose);
    // 起步、急停也在本帧上报，不把连续脚步塞进可靠通道。
    const bool movingChanged=(sentPose.gait==Gait::Idle)!=(pose.gait==Gait::Idle);
    if (now>=nextSend || important || movingChanged)
    {
        // 帧率低时只发最新姿态，不补发同一位置。菜单和失焦时仍发送站立状态。
        nextSend+=sendInterval;
        if (nextSend<=now || important || movingChanged) { nextSend=now+sendInterval; }
        // 时间戳放到比较姿态之后写入，避免每次都判定为动作变化。
        pose.x=play.x; pose.y=run.footY; pose.z=play.z;
        pose.yaw=std::remainder(play.yaw,2*PI);
        pose.pitch=play.pitch;
        pose.stand=LocalTripod();
        pose.zoom=static_cast<std::uint8_t>((trip.zoom-1)*85.f+.5f);
        // 旧版 now>=nextSiteCheck 导致静止时也要发 4 次/秒。移动时仍独立检查候选灾害。
        if (beginRescue || pose.gait!=Gait::Idle || pose!=sentPose || now>=nextHeartbeat)
        {
            // 急停额外确认一次，避免最后一步丢包后仍要等待一秒保活。
            const bool stopped=pose.gait==Gait::Idle && sentPose.gait!=Gait::Idle;
            nextHeartbeat=now+(stopped?.2:1.);
            sentPose=pose;
            pose.ms=static_cast<std::uint32_t>(static_cast<std::uint64_t>(now*1000));
            if (now>=nextSiteCheck)
            {
                nextSiteCheck=now+.25;
                pose.site=static_cast<std::uint8_t>(HazardSite(play));
            }
            client.SendMotion(pose,important);
            if (beginRescue)
            {
                run.aid.sentAt=now;
                if (run.aid.down) { client.SendAssist(snow::net::Assist::Down,client.Self()); }
                else if (!client.SendAssist(snow::net::Assist::Begin,run.aid.target)) { StopHelping(); }
            }
        }
    }

    const auto& members=client.Players();
    if (photographer.member.id!=client.Self())
    {
        for (const auto& m:members) { if (m.id==client.Self()) { photographer.member=m; break; } }
    }
    if (trip.tripodActive)
    {
        // 用本人当前的脚底和视角。摄影者不经过远端插值，避免走进镜头后仍落后半步。
        auto& self=photographer.pose;
        self.look=photographer.member.look;
        self.feet={play.x,run.footY,play.z};
        self.yaw=play.yaw;
        self.pitch=play.pitch;
        self.alpha=1;
        self.walk=play.moving?1.f:0.f;
        self.sprint=run.sprint;
        self.direction=play.flat;
        self.step=play.stride;
        self.lamp=run.lampOn?1.f:0.f;
        self.whistle=WhistleGesture(photographer.member.id,photographer.member.slot);
        AnimateGesture(self,photographer.member.id);
        self.grounded=FloorAt(play.x,play.z,run.footY+.35f,self.ground,self.slope) && fabsf(self.ground-run.footY)<.35f;
        if (!self.grounded) { self.slope={}; }
    }
    if (knownRoster!=client.RosterRevision())
    {
        knownRoster=client.RosterRevision();
        std::erase_if(others,[&](const Remote& p)
        {
            return std::none_of(members.begin(),members.end(),[&](const Member& m){ return m.id==p.member.id; });
        });
    }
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
        p.pose.look=p.member.look;
        p.pose.whistle=WhistleGesture(p.member.id,p.member.slot);
        AnimateRescue(p.pose,p.member.id,dt);
        AnimateGesture(p.pose,p.member.id);
        // 在脚下这一层采样，平滑相邻三角面之间的坡度变化，避免膝盖突然弹起。
        auto& pose=p.pose;
        const Vector3 foot=pose.feet;
        if (pose.slide>=.5f || pose.alpha<=0 || Vector3DistanceSqr(foot,play.camera.position)>=47*47)
        {
            pose.grounded=false;
        }
        else if (!pose.grounded || Vector3DistanceSqr(foot,p.floorPoint)>.0001f)
        {
            p.floorPoint=foot;
            pose.grounded=FloorAt(foot.x,foot.z,foot.y+.35f,pose.ground,p.floorSlope) && fabsf(pose.ground-foot.y)<.35f;
            if (pose.grounded) { p.floorSlope=Vector3ClampValue(p.floorSlope,0,1.65f); }
        }
        pose.slope=Vector3Lerp(pose.slope,pose.grounded?p.floorSlope:Vector3{},1-expf(-dt*16));
    }
}

// 默认六人房最多有五盏队友灯。扩容房间只将最近的五盏投到地形，远处灯珠仍显示。
// 固定机位预览和拍照时额外保留摄影者本人的头灯。
static constexpr int maxLamps=6;
static int lampCount=0;
static Vector4 origins[maxLamps];
static Vector3 directions[maxLamps];

void ApplyClimberLights(Shader shader,Vector3 eye,bool fromTripod)
{
    lampCount=0;
    int limit=fromTripod?maxLamps:maxLamps-1;
    float distances[maxLamps]{};
    for (size_t j=0;j<others.size()+(fromTripod?1:0);++j)
    {
        const auto& p=j<others.size()?others[j].pose:photographer.pose;
        float power=p.lamp*p.alpha;
        if (power<.01f) { continue; }
        Vector3 dir={sinf(p.yaw)*cosf(p.pitch),sinf(p.pitch),-cosf(p.yaw)*cosf(p.pitch)};
        // 从额头向前投射，使用平滑后的脚底和视角，避免走跑时光斑随头部起伏跳动。
        Vector3 at=p.feet+Vector3{0,1.72f-.18f*p.slide-p.Lowering(),0}+dir*.17f;
        float d=Vector3DistanceSqr(eye,at);
        if (d>=80*80 || (lampCount==limit && d>=distances[limit-1])) { continue; }
        int i=std::min(lampCount,limit-1);
        while (i>0 && d<distances[i-1])
        {
            distances[i]=distances[i-1];
            origins[i]=origins[i-1];
            directions[i]=directions[i-1];
            --i;
        }
        distances[i]=d;
        origins[i]={at.x,at.y,at.z,power*(1-Smooth(62,80,sqrtf(d)))};
        directions[i]=dir;
        lampCount=std::min(lampCount+1,limit);
    }
    SetShaderValue(shader,GetShaderLocation(shader,"partyCount"),&lampCount,SHADER_UNIFORM_INT);
    if (!lampCount) { return; }
    SetShaderValueV(shader,GetShaderLocation(shader,"partyLights[0]"),origins,SHADER_UNIFORM_VEC4,lampCount);
    SetShaderValueV(shader,GetShaderLocation(shader,"partyDirs[0]"),directions,SHADER_UNIFORM_VEC3,lampCount);
}

float ClimberLightAt(Vector3 point)
{
    float power=0;
    for (int i=0;i<lampCount;i++)
    {
        Vector4 at=origins[i];
        Vector3 ray=point-Vector3{at.x,at.y,at.z};
        float d=Vector3Length(ray);
        if (d<1 || d>=32) { continue; }
        float cone=Smooth(.86f,.98f,Vector3DotProduct(ray/d,directions[i]));
        power+=at.w*cone*(1-Smooth(18,32,d))/(1+.0045f*d*d);
    }
    return fminf(power,1);
}

// 用观察者的右轴与上轴构造世界空间文字，保持朝向和屏幕字号，仍由山体深度遮挡。
static void DrawWorldLabel(Camera3D view,Vector3 anchor,float distance,Font font,const char* name,Color tint,float alpha,
                           float progress=-1,const ClimberPose* pose=nullptr)
{
    Vector3 forward=Vector3Normalize(view.target-view.position);
    float depth=Vector3DotProduct(anchor-view.position,forward);
    if (depth<.3f) { return; }
    Vector3 right=Vector3Normalize(Vector3CrossProduct(forward,view.up));
    Vector3 down=Vector3CrossProduct(forward,right);
    float unit=2*depth*tanf(view.fovy*DEG2RAD*.5f)/std::max(1,GetScreenHeight());
    // 昵称和机位标签直接投影到场景中，单独同步 HUD 比例，保持头顶锚点不动。
    unit*=climbHudFactor;
    float size=Clamp(GetScreenHeight()*.024f,16,27)*(1-.24f*Smooth(12,70,distance));
    float matrix[]={
        right.x*unit,right.y*unit,right.z*unit,0,
        down.x*unit,down.y*unit,down.z*unit,0,
        forward.x*.00001f,forward.y*.00001f,forward.z*.00001f,0,
        anchor.x,anchor.y,anchor.z,1
    };
    Vector2 pos=MeasureTextEx(font,name,size,1)*-.5f;
    rlPushMatrix();
    rlMultMatrixf(matrix);
    DrawTextEx(font,name,pos+Vector2{1,1},size,1,Fade(BLACK,alpha));
    DrawTextEx(font,name,pos,size,1,Fade(tint,alpha));
    // 只在可见的同伴头顶显示，沿用昵称遮挡和取景隐藏逻辑。
    if (pose && distance<40) { DrawGestureBadge(*pose,size,alpha*(1-Smooth(28,40,distance))); }
    // 旁观者仅在近处看见救援条，沿用昵称的深度遮挡，取景和照片中都不显示。
    if (progress>=0 && distance<12)
    {
        DrawRectangleRec({-2*size,-size,4*size,4},Fade(ink,alpha));
        DrawRectangleRec({-2*size,-size,4*size*progress,4},Fade(teal,alpha));
    }
    rlPopMatrix();
}

static constexpr float groupRadius=24.f;

#if 0 // 保留旧版自动倒计时。手动快门仅显示实时取景，不绘制定时提示。
void DrawGroupCountdown(Vector3 eye)
{
    const double now=OnlineSeconds();
    bool framed=false;
    if (trip.shutterAt>now)
    {
        // 只提示构图。遮挡由快门帧的深度判断，倒计时期间无需额外渲染。
        const auto& cam=trip.tripod;
        int w=GetScreenWidth(),h=GetScreenHeight();
        framed=Vector3DotProduct(eye-cam.position,Vector3Normalize(cam.target-cam.position))>.6f;
        for (float offset:{-eyeHeight,.22f})
        {
            if (!framed) { break; }
            Vector2 point=GetWorldToScreenEx(eye+Vector3{0,offset,0},cam,w,h);
            framed=point.x>w*.04f && point.x<w*.96f && point.y>0 && point.y<h;
        }
        // DrawCountdown(LocalTripod(),true,framed); return; // 本人架机时也要看见其他倒计时。
    }
    // 按实际机位计算距离，摄影者离开三脚架后仍可看到各自的倒计时。
    std::vector<TripodTimer> nearby;
    for (const auto& p:others)
    {
        const auto& s=p.stand;
        if (!s.untilMs || s.untilMs*.001<=now || p.pose.alpha<=0) { continue; }
        float d=Vector3DistanceSqr(eye,{s.x,s.y,s.z});
        // if (d<nearest) { nearest=d; active=&s; } // 旧逻辑只保留最近一台。
        if (d<=groupRadius*groupRadius) { nearby.push_back({&p.member,s.untilMs}); }
    }
    // 仅排显示顺序。同一毫秒到期也分别在各自的客户端拍照。
    std::sort(nearby.begin(),nearby.end(),[](const TripodTimer& a,const TripodTimer& b)
    {
        if (a.untilMs!=b.untilMs) { return a.untilMs<b.untilMs; }
        return a.owner->slot<b.owner->slot;
    });
    DrawCountdown(now,framed,nearby);
}
#endif

void DrawClimbers(const ClimbSession& play,Camera3D view,Vector3 lamp,int& triangles,int& vertices,
                  bool fromTripod,std::vector<PhotoTag>* tags)
{
    // 原来只隐藏自己的机身。多人同时架机时，取景和成片统一隐藏所有三脚架，避免互相挡镜头。
    const bool showStands=!fromTripod && !tags && !trip.camera && play.cameraLift<.05f;
    struct StandLabel { Vector3 position; int slot; float distance; };
    std::vector<StandLabel> labels;
    auto place=[&](const snow::net::Tripod& s,int slot,float zoom,float flash)
    {
        // 刚放下时机身与眼睛重合。走开 0.6 米再显示。
        Vector3 at={s.x,s.y,s.z};
        float distance=Vector3Distance(view.position,at);
        if (distance<=.6f) { return; }
        if (!InFrustum({at-Vector3{.6f,2.5f,.6f},at+Vector3{.6f,.35f,.6f}})) { return; }
        DrawTripod(s,slot,zoom,flash,triangles);
        if (play.hud && !trip.tripodActive && distance<=groupRadius) { labels.push_back({at,slot,distance}); }
    };
    if (showStands)
    {
        if (trip.tripodActive) { place(LocalTripod(),photographer.member.slot,(trip.zoom-1)/3,trip.flash/.15f); }
        for (const auto& p:others)
        {
            if (p.stand.placed && p.pose.alpha>0) { place(p.stand,p.member.slot,p.pose.zoom,p.pose.flash); }
        }
    }
    if (others.empty() && !fromTripod && labels.empty()) { return; }
    // 所有登山者合为一批。相机贴入同伴时隐去模型，避免背包或头部遮住整个视野。
    constexpr Vector3 extent={.87f,1.17f,.87f};
    bool drawing=false;
    std::vector<const Remote*> inFrame;
    // 原先只遍历 others。从固定机位观察时额外加入本人的同款角色。
    for (size_t i=0;i<others.size()+(fromTripod?1:0);++i)
    {
        const auto& player=i<others.size()?others[i]:photographer;
        const auto& pose=player.pose;
        Vector3 center=pose.feet+Vector3{0,1,0};
        if (pose.alpha<=0 || !InFrustum({center-extent,center+extent})) { continue; }
        float distance=Vector3Distance(view.position,center);
        float fade=Smooth(.30f,.62f,Vector3Distance(view.position,pose.feet+Vector3{0,1.55f-pose.Lowering(),0}));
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
        if (tags && visible.alpha>.10f) { inFrame.push_back(&player); }
        int faces=DrawClimberModel(visible,&play,lamp,distance);
        triangles+=faces;
        vertices+=faces*3;
    }
    // 只有三脚架在视野里时也需要画机位号。
    if (!drawing && labels.empty()) { return; }
    if (drawing) { rlEnd(); }
    rlDrawRenderBatchActive();
    if (tags && !inFrame.empty())
    {
        // 仅快门帧复用最终深度。只统计真正露出的角色像素，不标墙后、山后或被队友挡住的人。
        glColorMask(GL_FALSE,GL_FALSE,GL_FALSE,GL_FALSE);
        rlDisableDepthMask();
        glDepthFunc(GL_LEQUAL);
        GLuint query=0;
        glGenQueries(1,&query);
        for (const auto* player:inFrame)
        {
            auto pose=player->pose;
            pose.grounded=false; // 接触影不算入镜。
            float distance=Vector3Distance(view.position,pose.feet+Vector3{0,1,0});
            glBeginQuery(GL_SAMPLES_PASSED,query);
            rlBegin(RL_TRIANGLES);
            DrawClimberModel(pose,&play,lamp,distance);
            rlEnd();
            rlDrawRenderBatchActive();
            glEndQuery(GL_SAMPLES_PASSED);
            GLuint samples=0;
            glGetQueryObjectuiv(query,GL_QUERY_RESULT,&samples);
            if (samples<6) { continue; }
            int w=GetScreenWidth(),h=GetScreenHeight();
            Vector3 anchor=pose.feet+Vector3{0,1.93f-.18f*pose.slide-pose.Lowering(),0};
            auto pin=GetWorldToScreenEx(anchor,view,w,h);
            const auto& m=player->member;
            tags->push_back({m.id,m.name,Clamp(pin.x/w,0,1),Clamp(pin.y/h,0,1),player==&photographer});
        }
        glDeleteQueries(1,&query);
        rlEnableDepthMask();
        glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
    }
    // 字形的透明区不写深度。取景、手持快门和三脚架合影都不把昵称烙进照片。
    if (showStands && play.hud && !trip.tripodActive && !SummitCountdown())
    {
        rlDisableDepthMask();
        // 复用昵称的深度测试。挨在一起的机位按编号向上错开，避免标签叠在同一处。
        for (const auto& label:labels)
        {
            int row=0;
            for (const auto& other:labels)
            {
                if (other.slot<label.slot && Vector3DistanceSqr(label.position,other.position)<.25f) { ++row; }
            }
            Vector3 at=label.position+Vector3{0,.28f+row*.046f*label.distance,0};
            DrawWorldLabel(view,at,label.distance,uiFont,TextFormat("机位 %02d",label.slot+1),accents[label.slot%6],1);
        }
        for (const auto& player:others)
        {
            const auto& pose=player.pose;
            Vector3 center=pose.feet+Vector3{0,1,0};
            if (pose.alpha<=0 || !InFrustum({center-extent,center+extent})) { continue; }
            if (Vector3DistanceSqr(view.position,pose.feet+Vector3{0,1.55f-pose.Lowering(),0})<.38f) { continue; }
            DrawWorldLabel(view,pose.feet+Vector3{0,2.03f-pose.Lowering(),0},Vector3Distance(view.position,center),
                           RoomNameFont(),player.member.name.c_str(),pose.down>.5f?gold:WHITE,pose.alpha,pose.rescueProgress,&pose);
        }
        rlDrawRenderBatchActive();
        rlEnableDepthMask();
    }
    rlEnableBackfaceCulling();
}
