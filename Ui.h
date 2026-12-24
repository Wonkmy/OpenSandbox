#pragma once
#include "raylib.h"
#include "raygui.h"
#include <cmath>
#include <string>
#include <vector>

inline Font uiFont{};
inline void InitUi()
{
    // 只加载项目使用的中文字形，避免整套中文字库占用大纹理。
    std::vector<int> chars;
    for (int i=32;i<=126;++i) { chars.push_back(i); }
    for (char32_t c : U"。一与世个中为主争云人伏位体使保倍倒值停光免入关再写减出击利制前功加动区半单占原及友反只台右同向吸和噪回图土地块坦垂域塔填境声处复外大天太失头夺套子字存学安射小尖就尺层居屿岛岩岸左已帆帜幅平库度座建开归录形径志恢意成战才打扬折拆拟择按振据接控提收放散数整文方旋旗日时显暂有木机材板林查标树格检棕森楼榈模横次步每水沉沙没沫泡波泥浅浪海深清源滚滩漠火炮点焦然照率环理生用界留的目直相石种称移空立第粗糙纹细统继绪续编缘缩置群胜自致航舰舵船色花草藏行表衰装要计认询请调败资起跃跨跳转轮载辑边近返进远选速避邻重量金键长间阈阳陡除随隐隔雪需露靠面项领风高默鼠，")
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

inline void Stats(int key=KEY_F3,const char* timing=nullptr)
{
    static bool visible=false;
    if (IsKeyPressed(key)) { visible=!visible; }
    if (!visible) { return; }
    float x=GetScreenWidth()-236.f;
    Panel({x,16,220,timing ? 190.f : 90.f});
    if (timing) { TextAt(x+14,105,timing); }
    TextAt(x+14,28,TextFormat("%d FPS    %.2f ms",GetFPS(),GetFrameTime()*1000));
    TextAt(x+14,52,TextFormat("%d x %d",GetRenderWidth(),GetRenderHeight()));
    TextAt(x+14,76,IsWindowState(FLAG_VSYNC_HINT) ? "V  垂直同步  开" : "V  垂直同步  关");
    if (IsKeyPressed(KEY_V))
    {
        if (IsWindowState(FLAG_VSYNC_HINT)) { ClearWindowState(FLAG_VSYNC_HINT); }
        else { SetWindowState(FLAG_VSYNC_HINT); }
    }
}
