#include "Gestures.h"
#include "Climb.h"
#include "ClimbSession.h"
#include "Climbers.h"
#include "Expedition.h"
#include "Multiplayer.h"
#include "Settings.h"
#include "Wind.h"
#include "Summit.h"
#include "SnowNet/RoomClient.h"
#include "raymath.h"
#include <cmath>

namespace
{
using Sign=snow::net::Gesture;
constexpr float duration=snow::net::gestureMs*.001f;
constexpr const char* names[]={"你好","跟我来","等一下","小心","谢谢","过来","合影","欢呼"};
constexpr int count=int(Sign::None);
constexpr float sector=360.f/count;
struct Wheel
{
    bool open=false,pad=false,consume=false;
    int selected=-1;
    Vector2 cursor{};
    double openedAt=0,changedAt=0;
} wheel;

float Age(const snow::net::GestureEvent* event)
{
    if (!event) { return duration; }
    // 和房间天气共用时钟，毫秒计数回绕时仍然只播一次。
    auto now=static_cast<std::uint32_t>(static_cast<std::uint64_t>(OnlineSeconds()*1000));
    auto ms=static_cast<std::int32_t>(now-event->ms);
    return ms < -1000?duration:fmaxf(0,float(ms)*.001f);
}

// 以图集的 SVG 单位取样。扇面围绕图块外的圆心旋转，图标自身始终正立。
void Stamp(Rectangle src,Vector2 at,float width,Color tint,float angle=0,bool wedge=false)
{
    Texture2D sheet=GestureSheet();
    if (!sheet.id) { return; }
    float k=sheet.width/384.f;
    Rectangle uv={src.x*k,src.y*k,src.width*k,src.height*k};
    DrawTexturePro(sheet,uv,{at.x,at.y,width,width},{width*.5f,width*(wedge?158.f/128.f:.5f)},angle,tint);
}

Rectangle IconCell(int index)
{
    return {96.f*(index%4),96.f*(index/4),96,96};
}

void Pop(int index,float time,Vector2 at,float size,float alpha)
{
    float t=Smooth(0,.19f,time);
    float burst=Smooth(.07f,.54f,time);
    alpha*=Smooth(0,.08f,time)*(1-Smooth(duration-.52f,duration,time));
    if (alpha<=0) { return; }
    at.y+=size*(.28f*(1-t)-.046f*sinf(5*time));
    size*=.64f+.36f*t+.13f*sinf(PI*Smooth(0,.34f,time));
    if (burst<1) { Stamp({256,192,128,128},at,size*(1.14f+.68f*burst),Fade(WHITE,alpha*(1-burst)),burst*12); }
    Stamp({128,192,128,128},at,size,Fade(WHITE,alpha));
    Stamp(IconCell(index),at,size*.79f,Fade(WHITE,alpha),-18*(1-t));
}
}

void CancelGestureWheel() { wheel={}; }
bool GestureInputActive() { return wheel.consume; }
bool GestureWheelOpen() { return wheel.open; }

void UpdateGestureWheel(const ClimbSession& play)
{
    wheel.consume=false;
    if (screen!=Climbing || !play.locked || !IsWindowFocused() || IsWindowMinimized() || settingsOpen ||
        trip.camera || play.cameraLift>.05f || run.falling || run.aid.down || run.aid.rising || run.aid.target)
    {
        CancelGestureWheel();
        return;
    }
    bool opening=!wheel.open;
    if (opening)
    {
        if (!Pressed(ActGesture)) { return; }
        wheel={};
        wheel.open=true;
        wheel.pad=PadPressed(ActGesture);
        wheel.openedAt=GetTime();
    }
    // 松键或取消的这一帧仍截住镜头、物品、快门，避免操作穿透。
    wheel.consume=true;
    if (Pressed(ActBack) || Pressed(ActUseSlot) || (wheel.pad && !PadAvailable()))
    {
        wheel.open=false;
        return;
    }
    bool held=wheel.pad?PadHeld(ActGesture):IsKeyDown(settings.keys[ActGesture]);
    if (wheel.pad)
    {
        // 手柄同时松开摇杆和按键时取上帧的选择。提前回中则取消。
        if (held) { wheel.cursor=GestureStick(); }
    }
    else if (!opening)
    {
        // 按下时的鼠标位移来自上一帧转头，不能顺带选中手势。
        float radius=fmaxf(80,GetScreenHeight()*.16f);
        wheel.cursor=Vector2ClampValue(wheel.cursor+GetMouseDelta()/radius,0,1);
    }
    int selected=-1;
    if (Vector2Length(wheel.cursor)>(wheel.pad?.32f:.22f))
    {
        float degrees=atan2f(wheel.cursor.x,-wheel.cursor.y)*RAD2DEG;
        selected=(int(roundf(degrees/sector))+count)%count;
    }
    if (selected!=wheel.selected)
    {
        wheel.selected=selected;
        wheel.changedAt=GetTime();
        if (selected>=0) { uiClick.store(true); }
    }
    if (held) { return; }
    wheel.open=false;
    if (selected<0) { return; }
    auto& client=OnlineClient();
    if (Age(client.GestureOf(client.Self()))>=duration && !client.SendGesture(static_cast<Sign>(selected)))
    {
        NotifyClimb("手势发送失败");
    }
}

void AnimateGesture(ClimberPose& pose,std::uint32_t id)
{
    pose.gesture=Sign::None;
    pose.gestureTime=0;
    float cheer=SummitCheerTime(id);
    if (cheer>=0)
    {
        pose.gesture=Sign::Cheer;
        pose.gestureTime=cheer;
        pose.whistle=pose.camera=0;
        return;
    }
    if (pose.down>.01f || pose.brace>.01f || pose.kneel>.01f || pose.slide>.1f || pose.camera>.05f) { return; }
    const auto* event=OnlineClient().GestureOf(id);
    float time=Age(event);
    if (!event || time>=duration) { return; }
    pose.gesture=event->kind;
    pose.gestureTime=time;
}

void DrawGestureBadge(const ClimberPose& pose,float size,float alpha)
{
    if (pose.gesture==Sign::None) { return; }
    Pop(int(pose.gesture),pose.gestureTime,{0,-size*2.23f},size*2.72f,alpha);
}

void DrawGestureHUD(bool feedback)
{
    auto& client=OnlineClient();
    const auto* mine=client.GestureOf(client.Self());
    float age=Age(mine);
    if (!wheel.open)
    {
        // 自己只在服务端确认后看到一次短反馈。三脚架直接在预览里看动作。
        if (feedback && mine && age<1.45f)
        {
            Pop(int(mine->kind),age,UIPos(640,468),62*scaleUI,1-Smooth(1,1.45f,age));
        }
        return;
    }
    float appear=Smooth(0,.12f,float(GetTime()-wheel.openedAt));
    float pulse=Smooth(0,.085f,float(GetTime()-wheel.changedAt));
    const Vector2 center=UIPos(640,360);
    float s=1.38f*scaleUI*(.94f+.06f*appear);
    DrawRectangle(0,0,GetScreenWidth(),GetScreenHeight(),Fade(ink,.24f*appear));
    for (int i=0;i<count;++i)
    {
        bool on=i==wheel.selected;
        float a=sector*i;
        Vector2 dir={sinf(a*DEG2RAD),-cosf(a*DEG2RAD)};
        Vector2 origin=center+dir*(on?6*s*pulse:0);
        Color c=on?Color{255,186,101,248}:Color{13,32,45,222};
        Stamp({0,192,128,128},origin,128*s,ColorAlpha(c,appear*c.a/255.f),a,true);
        Vector2 point=origin+dir*(105*s);
        if (GestureSheet().id)
        {
            Stamp(IconCell(i),point,(on?59+9*pulse:57)*s,Fade(WHITE,appear));
        }
        else
        {
            Vector2 v=(point-center)/scaleUI;
            CenterText(640+v.x,350+v.y,names[i],20,on?gold:paper);
        }
    }
    Stamp({128,192,128,128},center,112*s,Fade(WHITE,appear));
    bool chosen=wheel.selected>=0;
    CenterText(640,330,chosen?names[wheel.selected]:"手势",26,chosen?gold:paper);
    const char* hint=chosen?"松开发送":(wheel.pad?"右摇杆选择":"滑动选择");
    if (age<duration) { hint=TextFormat("还需 %.1f 秒",duration-age); }
    CenterText(640,366,hint,17,age<duration?gold:teal);
    CenterText(640,590,"回中取消",17,Fade(paper,appear));
    Vector2 tip=chosen?center+Vector2Normalize(wheel.cursor)*((56+16*Vector2Length(wheel.cursor))*s):center+wheel.cursor*(36*s);
    DrawCircleV(tip,5*s,Fade(ink,.88f));
    DrawCircleV(tip,3.3f*s,chosen?gold:paper);
}
