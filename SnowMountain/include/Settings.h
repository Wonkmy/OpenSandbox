#pragma once
#include "raylib.h"

// 正在使用的配置与设置页草稿分开，应用后才同步到游戏。
struct GameSettings
{
    int fullscreen=0,resolution=1,vsync=1,fps=3,brightness=100;
    int mountainHaze=35;
    int render=100,aa=1,shadows=2,particles=100,grass=1;
    int autoRender=1;
    int master=68,wind=100,steps=100,breath=100,click=100;
    int sensitivity=100,invert=0,fov=67,bob=100;
    int hudScale=100,map=1,compass=1,tips=1,showFPS=1;
    int groundGuide=1,transparency=78,red=255,green=255,blue=255;
    // E 固定打开背包，原来的 E/Q/F 改为四个物资快捷键。
    // int keys[9]={KEY_W,KEY_S,KEY_A,KEY_D,KEY_LEFT_SHIFT,KEY_SPACE,KEY_E,KEY_Q,KEY_F};
    int keys[10]={KEY_W,KEY_S,KEY_A,KEY_D,KEY_LEFT_SHIFT,KEY_SPACE,KEY_ONE,KEY_TWO,KEY_THREE,KEY_FOUR};
};

// 主界面和设置页共用同一份运行配置，只有应用时才提交草稿。
extern GameSettings settings,draft;
extern bool settingsOpen,applyPending;
extern int settingsPage,binding;
extern const char* settingsNote;
inline constexpr int widths[]={960,1280,1600,1920,2560,3840};
inline constexpr int frameLimits[]={30,60,90,120,144,165,240,0};

bool CanBind(int k);
const char* KeyLabel(int key);
bool SaveSettings();
void LoadSettings();
void OpenSettings();
