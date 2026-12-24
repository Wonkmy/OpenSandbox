#pragma once
#include "raylib.h"
#include "raygui.h"
#include "external/glad.h"
#include <cmath>
#include <string>
#include <vector>

inline Font uiFont{};
inline void InitUi()
{
    // 只加载项目使用的中文字形，避免整套中文字库占用大纹理。
    std::vector<int> chars;
    for (int i=32;i<=126;++i) { chars.push_back(i); }
    for (char32_t c : U"、。一三不与世个中为主义习争云五交人仅以伏会伤位体使例保修俯倍倒值停像光免入关兼内再写冲准减出击利到制前力功加动区半单占原及友双反发口只可台右同后向吸和器噪回图土在地场均块坦垂型域塔塞填境声处复外大天太失头夹夺套子字存学安完定实害家容密察对射小尖就尺局层居屿岛岩岸峰左已帆帜帧幅平库度座延建开引弹归当录形彩径心志态恢意戏成战才打扬扰批折拆拖拟择按振据接控提撞收改放效敌散数整文新方旋旗无日旧时显景暂更最有木未机材板林染查标树样格框检棕森楼榈模横次步每水沉沙没沫沿法泡波泥流浅浪浮海深清渲游源滚滩漠火炮点焦然照版独率玩环球理生用由界留白的盖目直相着瞄石碰礁示离种秒称移程空立第管粗糙素索纹线练细绕绘统继绪续缓编缘缩网置群耗背胜自致航舰舵船色节花草藏行表衰装要覆见观视角触计认询请调败资起跃距跨路跳转轮载辑边近返这进远迟退选逐速逻道避邻都采里重野量金键镜长间阈阳阻限陡除随隐隔雪需露靠面顶项领风馈首验高默鼠，；飞上升松悬走")
    {
        if (c>127) { chars.push_back(int(c)); }
    }
    const char* font=FileExists("C:/Windows/Fonts/Deng.ttf") ? "C:/Windows/Fonts/Deng.ttf" : "C:/Windows/Fonts/simhei.ttf";
    uiFont=LoadFontEx(font,32,chars.data(),int(chars.size()));
    SetTextureFilter(uiFont.texture,TEXTURE_FILTER_BILINEAR);
    GuiSetFont(uiFont);
    GuiSetStyle(DEFAULT,TEXT_SIZE,18);
    GuiSetStyle(DEFAULT,TEXT_SPACING,1);
    GuiSetStyle(DEFAULT,BASE_COLOR_NORMAL,0x147b7dff);
    GuiSetStyle(DEFAULT,TEXT_COLOR_NORMAL,0xfff8ddff);
    GuiSetStyle(DEFAULT,BORDER_COLOR_NORMAL,0x48b9baff);
    GuiSetStyle(DEFAULT,BASE_COLOR_FOCUSED,0x219c9bff);
    GuiSetStyle(DEFAULT,TEXT_COLOR_FOCUSED,0xffffffff);
    GuiSetStyle(DEFAULT,BASE_COLOR_PRESSED,0xffd371ff);
    GuiSetStyle(DEFAULT,TEXT_COLOR_PRESSED,0x091b28ff);
    GuiSetStyle(SLIDER,BASE_COLOR_NORMAL,0x244655ff);
    GuiSetStyle(SLIDER,BASE_COLOR_PRESSED,0x5ff1dcff);
}

inline void TextAt(float x,float y,const char* text,Color color=RAYWHITE,float size=18)
{
    DrawTextEx(uiFont,text,{x,y},size,1,color);
}

inline void Panel(Rectangle r)
{
    DrawRectangleRounded(r,.08f,8,{9,27,40,237});
    DrawRectangleRoundedLines(r,.08f,8,{85,186,180,155});
}

inline void Slider(float y,const char* name,float& value,float low,float high,bool integral=false)
{
    TextAt(34,y,name);
    GuiSliderBar({136,y+2,122,16},nullptr,nullptr,&value,low,high);
    if (integral) { value=roundf(value); }
    TextAt(270,y,TextFormat(integral ? "%.0f" : "%.2f",value),{255,211,113,255});
}

// 保留最近 120 次有效采样。查询未完成时不阻塞渲染线程。
struct Samples
{
    double values[120]{},current=0;
    int count=0,next=0;
    void Add(double ms)
    {
        values[next]=current=ms;
        next=(next+1)%120;
        if (count<120) { ++count; }
    }
    void Row(float x,float y,const char* title) const
    {
        double sum=0,peak=0;
        for (int i=0;i<count;++i)
        {
            sum+=values[i];
            if (values[i]>peak) { peak=values[i]; }
        }
        TextAt(x,y,title);
        if (!count) { TextAt(x+116,y,"--"); return; }
        TextAt(x+116,y,TextFormat("%.2f",current));
        TextAt(x+192,y,TextFormat("%.2f",sum/count));
        TextAt(x+268,y,TextFormat("%.2f",peak));
    }
};

inline Samples frameTime,sceneTime,gpuTime;
inline GLuint timer=0;
inline bool pending=false,measuring=false,statsVisible=false;
inline double sceneStart=0;

inline bool OverStats()
{
    return statsVisible && CheckCollisionPointRec(GetMousePosition(),{GetScreenWidth()-370.f,16,354,294});
}

inline void BeginSceneStats(int key=KEY_F3)
{
    if (IsKeyPressed(key)) { statsVisible=!statsVisible; }
    if (!statsVisible) { return; }
    sceneStart=GetTime();
    frameTime.Add(GetFrameTime()*1000);
    if (!glGetQueryObjectui64v) { return; }
    if (!timer) { glGenQueries(1,&timer); }
    if (pending)
    {
        GLint ready=0;
        glGetQueryObjectiv(timer,GL_QUERY_RESULT_AVAILABLE,&ready);
        if (!ready) { return; }
        GLuint64 ns=0;
        glGetQueryObjectui64v(timer,GL_QUERY_RESULT,&ns);
        gpuTime.Add(ns/1e6);
        pending=false;
    }
    glBeginQuery(GL_TIME_ELAPSED,timer);
    measuring=true;
}

inline void EndSceneStats()
{
    if (!statsVisible) { return; }
    if (measuring)
    {
        glEndQuery(GL_TIME_ELAPSED);
        measuring=false;
        pending=true;
    }
    sceneTime.Add((GetTime()-sceneStart)*1000);
}

inline void Stats(const char* timing=nullptr)
{
    if (!statsVisible) { return; }
    float x=GetScreenWidth()-370.f;
    Panel({x,16,354,timing ? 294.f : 190.f});
    TextAt(x+14,28,TextFormat("F3    %d FPS    %d x %d",GetFPS(),GetRenderWidth(),GetRenderHeight()),GOLD);
    TextAt(x+14,54,"耗时 ms        当前       平均       峰值");
    frameTime.Row(x+14,80,"整帧");
    sceneTime.Row(x+14,105,"场景 CPU");
    gpuTime.Row(x+14,130,"场景 GPU");
    bool vsync=IsWindowState(FLAG_VSYNC_HINT);
    bool clicked=GuiCheckBox({x+14,163,18,18},"垂直同步 V",&vsync)!=0;
    TextAt(x+206,163,TextFormat("最近 %d 帧",frameTime.count));
    if (timing) { TextAt(x+14,195,timing); }
    if (clicked || IsKeyPressed(KEY_V))
    {
        if (IsWindowState(FLAG_VSYNC_HINT)) { ClearWindowState(FLAG_VSYNC_HINT); }
        else { SetWindowState(FLAG_VSYNC_HINT); }
        frameTime=sceneTime=gpuTime=Samples{};
        if (timer) { glDeleteQueries(1,&timer); timer=0; pending=false; }
    }
}

inline void UnloadUi()
{
    if (timer) { glDeleteQueries(1,&timer); }
    UnloadFont(uiFont);
}
