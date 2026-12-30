#include "Whistle.h"
#include "Gestures.h"
#include "Summit.h"
#include "Climb.h"
#include "ClimbSession.h"
#include "Expedition.h"
#include "MountainUI.h"
#include "Settings.h"
#include "SnowNet/RoomClient.h"
#include "raymath.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace
{
using namespace snow::net;
struct Call
{
    std::uint32_t player=0;
    Vector3 source{};
    double start=0;
    bool distress=false;
};
// 六个席位共用一份采样，各自播放、转向和衰减，同时回应不会抢声道。
Sound voices[maxRoomPlayers]{};
Sound urgent[maxRoomPlayers]{};
Call calls[maxRoomPlayers]{};
double readyAt=0,heardUntil=0,pendingUntil=0;
bool replied=false;
bool heardDistress=false;

Sound MakeWhistle(bool distress=false)
{
    // 留出抬手时间，再吹一短一长两口气。轻微滑音、气声和衰减回声与林鸟叫声区分开。
    constexpr unsigned rate=44100;
    constexpr unsigned dryFrames=rate*112/100;
    std::vector<float> samples(dryFrames+rate/3);
    unsigned seed=151;
    float phase=0,air=0;
    for (unsigned i=0;i<dryFrames;++i)
    {
        float t=float(i)/rate;
        bool second=t>=.53f;
        float u=t-(second?.53f:.17f);
        float length=second?.58f:.23f;
        // 倒地求救为三声短促急哨，仍然按原来的方位、远近和风雪衰减。
        if (distress && t>=.17f)
        {
            u=fmodf(t-.17f,.33f);
            length=.235f;
        }
        if (u<0 || u>=length) { continue; }
        seed=seed*1664525u+1013904223u;
        float noise=(seed>>8)*(2.f/16777216.f)-1;
        air+=(noise-air)*.32f;
        float fall=Smooth(length-.13f,length,u);
        float hz=1590+310*Smooth(0,.07f,u)-260*fall+23*sinf(37*u)+14*air;
        phase+=hz*(2*PI/rate);
        if (phase>2*PI) { phase-=2*PI; }
        float gain=Smooth(0,.029f,u)*(1-fall)*(.22f+.009f*sinf(45*u));
        float sample=gain*(sinf(phase)+.065f*sinf(2*phase)+.09f*(noise-air));
        samples[i]+=sample;
        samples[i+rate/6]+=sample*.115f;
        samples[i+rate/3]+=sample*.048f;
    }
    return LoadSoundFromWave({static_cast<unsigned>(samples.size()),rate,32,1,samples.data()});
}
}

void LoadWhistles()
{
    if (!IsAudioDeviceReady() || IsSoundValid(voices[0])) { return; }
    voices[0]=MakeWhistle();
    if (!IsSoundValid(voices[0])) { return; }
    urgent[0]=MakeWhistle(true);
    for (int i=1;i<snow::net::maxRoomPlayers;++i)
    {
        voices[i]=LoadSoundAlias(voices[0]);
        if (IsSoundValid(urgent[0])) { urgent[i]=LoadSoundAlias(urgent[0]); }
        if (IsSoundValid(voices[i])) { SetSoundPitch(voices[i],1.f+(i%2?1.f:-1.f)*.014f*i); }
    }
}

// 短暂断线或原房重试时停止旧声音，保留本人冷却。
void SilenceWhistles()
{
    for (int i=0;i<snow::net::maxRoomPlayers;++i)
    {
        if (IsSoundValid(voices[i])) { StopSound(voices[i]); }
        if (IsSoundValid(urgent[i])) { StopSound(urgent[i]); }
        calls[i]={};
    }
    heardUntil=pendingUntil=0;
    replied=false;
    heardDistress=false;
}

void UnloadWhistles()
{
    SilenceWhistles();
    // 先释放共享采样的播放通道，再释放原始采样。
    for (int i=snow::net::maxRoomPlayers-1;i>=0;--i)
    {
        if (IsSoundValid(voices[i]))
        {
            if (i) { UnloadSoundAlias(voices[i]); }
            else { UnloadSound(voices[i]); }
        }
        voices[i]={};
        if (IsSoundValid(urgent[i]))
        {
            if (i) { UnloadSoundAlias(urgent[i]); }
            else { UnloadSound(urgent[i]); }
        }
        urgent[i]={};
    }
    readyAt=0;
}

int WhistleSecondsLeft()
{
    return int(std::ceil(std::max(0.,readyAt-GetTime())));
}

void UpdateWhistles(snow::net::RoomClient& client,const ClimbSession& play)
{
    const double now=GetTime();
    if (screen==Climbing && play.locked && IsWindowFocused() && !IsWindowMinimized() &&
        !settingsOpen && !run.falling && !run.aid.rising && !run.aid.target && !trip.camera && play.cameraLift<.05f &&
        !GestureInputActive() && !SummitCountdown() && !SummitExposing() &&
        (Pressed(ActWhistle) || run.usedSlot==SlotSignal) && now>=readyAt && now>=pendingUntil)
    {
        if (client.SendWhistle(play.x,run.footY,play.z))
        {
            pendingUntil=now+2;
            replied=now<heardUntil;
            heardUntil=0;
        }
    }

    // 固定在吹哨时的落脚点。转头时重新计算左右声像，身后略暗，地图和罗盘不标方向。
    Vector3 listener={play.x,run.footY,play.z};
    Vector3 right={-play.flat.z,0,play.flat.x};
    float storm=Smooth(.36f,.86f,play.weather.w);
    if (mountain==4) { storm=fmaxf(storm,play.hazard.strength); }
    float range=Lerp(420.f,155.f,storm);
    for (const auto& event:client.Whistles())
    {
        const auto& members=client.Players();
        auto it=std::find_if(members.begin(),members.end(),[&](const auto& m){ return m.id==event.id; });
        if (it==members.end()) { continue; }
        Vector3 source={event.x,event.y,event.z};
        if (event.id==client.Self())
        {
            // 本人也只播放服务器确认的那一次，冷却覆盖往返延迟。
            pendingUntil=0;
            readyAt=now+snow::net::whistleCooldown;
        }
        else
        {
            if (Vector3DistanceSqr(listener,source)>=range*range) { continue; }
            if (event.distress || !heardDistress || now>=heardUntil)
            {
                heardDistress=event.distress;
                heardUntil=now+7;
            }
        }
        bool distress=event.distress && IsSoundValid(urgent[it->slot]);
        calls[it->slot]={event.id,source,now,distress};
        Sound sound=distress?urgent[it->slot]:voices[it->slot];
        if (IsSoundValid(sound)) { PlaySound(sound); }
    }
    for (int i=0;i<snow::net::maxRoomPlayers;++i)
    {
        auto& call=calls[i];
        if (!call.player) { continue; }
        if (now-call.start>=1.65) { call={}; continue; }
        Sound sound=call.distress?urgent[i]:voices[i];
        if (!IsSoundValid(sound)) { continue; }
        Vector3 offset=call.player==client.Self()?Vector3{}:call.source-listener;
        float distance=Vector3Length(offset);
        Vector3 direction=offset/fmaxf(distance,1.f);
        float pan=Vector3DotProduct(direction,right)*.87f;
        float behind=fmaxf(0,-Vector3DotProduct(direction,play.flat));
        float volume=(1-.31f*behind)*(1-Smooth(range*.68f,range,distance))/(1+distance*.009f);
        SetSoundPan(sound,pan);
        SetSoundVolume(sound,volume);
    }
}

float WhistleGesture(std::uint32_t id,std::uint8_t slot)
{
    const auto& call=calls[slot];
    if (!id || call.player!=id) { return 0; }
    float t=float(GetTime()-call.start);
    return Smooth(0,.18f,t)*(1-Smooth(1.10f,1.36f,t));
}

bool DrawWhistleHint(float x,float y,float width,bool showHint)
{
    const double now=GetTime();
    const bool heard=now<heardUntil;
    const int remaining=int(std::ceil(readyAt-now));
    const bool pending=now<pendingUntil;
    // 原独立哨声面板并入快捷格。保留回哨反馈和冷却，平时只显示图标。
#if 0
    const bool intro=settings.tips && run.seconds<12;
    const char* text=heard?"听到哨声，吹哨回应":intro?"吹哨呼唤附近的同伴":"吹哨";
    if (pending) { text="正在吹哨"; }
    else if (remaining>0)
    {
        text=TextFormat(heard?"听到哨声  %d 秒后可回应":replied?"已回应  %d 秒后可再吹":"已吹哨  %d 秒后可再吹",remaining);
    }
    float w=heard || pending || remaining>0 || intro?364.f:194.f;
    float x=640-w*.5f,y=bottom-49;
    Color tint=heard?teal:remaining>0?muted:gold;
    Tile(x,y,w,49);
    Box(x+13,y+10,84,28,tint);
    CenterText(x+55,y+15,Shortcut(ActWhistle),17,ink);
    for (int i=0;i<5;++i)
    {
        float h=16.f-5*std::abs(i-2);
        if (heard) { h*=1+.38f*sinf(float(now*9)-i); }
        Box(x+111+i*5,y+24-h*.5f,3,h,tint);
    }
    CenterText(x+(w+126)*.5f,y+14,text,18,heard?teal:paper);
    if (remaining>0) { Meter(x+13,y+43,w-26,1-float(readyAt-now)/snow::net::whistleCooldown,teal); }
#endif
    if (remaining>0)
    {
        CenterText(x+width-15,y+8,TextFormat("%d",remaining),15,muted);
        Meter(x+7,y+66,width-14,Clamp(1-float(readyAt-now)/snow::net::whistleCooldown,0,1),teal);
    }
    if (heard || pending)
    {
        float pulse=.72f+.25f*sinf(float(now*7));
        DrawInk(Ink::Frame,x,y,width,76,Fade(heard?teal:gold,pulse));
    }
    if (!showHint) { return false; }
    const char* hint=nullptr;
    if (pending) { hint="正在吹哨"; }
    else if (heard && heardDistress)
    {
        hint=remaining>0?"听到求救哨   同伴需要救援":TextFormat("听到求救哨   按 %s 回应",Shortcut(ActWhistle));
    }
    else if (heard)
    {
        hint=remaining>0?TextFormat("听到哨声，%d 秒后可回应",remaining):
            TextFormat("听到哨声，按 %s 回应",Shortcut(ActWhistle));
    }
    else if (readyAt-now>snow::net::whistleCooldown-1.5) { hint=replied?"已回应":"已吹哨"; }
    if (!hint) { return false; }
    // 为快捷栏的常驻名称留出一行，体力警告出现时再上移。
    float hintY=y-90;
    // if (run.warm || run.energy<22) { hintY-=56; } // 篝火时间条已移到火堆上方。
    if (run.energy<22) { hintY-=56; }
    Tile(488,hintY,304,35);
    CenterText(640,hintY+8,hint,17,heard?teal:paper);
    return true;
}
