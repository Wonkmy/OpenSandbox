#pragma once
#include "raylib.h"
#include "Controls.h"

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
    // 旧版 E 固定打开背包。现在键鼠、手柄各保存一套按键。
    // int keys[9]={KEY_W,KEY_S,KEY_A,KEY_D,KEY_LEFT_SHIFT,KEY_SPACE,KEY_E,KEY_Q,KEY_F};
    int keys[ControlCount]={
        // 原 1～4、V、L 独立使用物资，改为滚轮选格、右键使用。
        KEY_W,KEY_S,KEY_A,KEY_D,KEY_LEFT_SHIFT,KEY_SPACE,wheelUp,wheelDown,mouseUse,
        KEY_E,KEY_M,KEY_F,KEY_G,KEY_J,KEY_T,KEY_B,KEY_X,
        // 旧版 KEY_Q 吹哨，改为 V，为丢出物资让出 Q。
        KEY_C,KEY_T,mouseShot,wheelUp,wheelDown,KEY_N,KEY_V,KEY_H,KEY_TAB,KEY_R,
        KEY_F4,KEY_F11,KEY_R,KEY_ENTER,KEY_ESCAPE,KEY_Z,KEY_Q
    };
    int pads[ControlCount]={
        stickUp,stickDown,stickLeft,stickRight,GAMEPAD_BUTTON_LEFT_TRIGGER_2,GAMEPAD_BUTTON_LEFT_THUMB,
        padLB+GAMEPAD_BUTTON_LEFT_FACE_LEFT,padLB+GAMEPAD_BUTTON_LEFT_FACE_RIGHT,GAMEPAD_BUTTON_RIGHT_TRIGGER_2,
        GAMEPAD_BUTTON_RIGHT_FACE_UP,GAMEPAD_BUTTON_MIDDLE_LEFT,GAMEPAD_BUTTON_LEFT_FACE_LEFT,
        padRB+GAMEPAD_BUTTON_LEFT_FACE_LEFT,
        GAMEPAD_BUTTON_LEFT_FACE_RIGHT,padRB+GAMEPAD_BUTTON_RIGHT_FACE_UP,padRB+GAMEPAD_BUTTON_RIGHT_FACE_RIGHT,GAMEPAD_BUTTON_RIGHT_THUMB,
        GAMEPAD_BUTTON_RIGHT_FACE_LEFT,padRB+GAMEPAD_BUTTON_RIGHT_FACE_UP,GAMEPAD_BUTTON_RIGHT_TRIGGER_2,
        padRB+GAMEPAD_BUTTON_LEFT_FACE_UP,padRB+GAMEPAD_BUTTON_LEFT_FACE_DOWN,padRB+GAMEPAD_BUTTON_RIGHT_FACE_LEFT,
        GAMEPAD_BUTTON_LEFT_FACE_DOWN,padLB+GAMEPAD_BUTTON_RIGHT_FACE_UP,padLB+GAMEPAD_BUTTON_RIGHT_FACE_LEFT,GAMEPAD_BUTTON_MIDDLE_RIGHT,
        padLB+GAMEPAD_BUTTON_MIDDLE_RIGHT,padRB+GAMEPAD_BUTTON_MIDDLE_RIGHT,GAMEPAD_BUTTON_MIDDLE_RIGHT,
        GAMEPAD_BUTTON_RIGHT_FACE_DOWN,GAMEPAD_BUTTON_RIGHT_FACE_RIGHT,GAMEPAD_BUTTON_LEFT_FACE_UP,
        padLB+GAMEPAD_BUTTON_LEFT_FACE_DOWN
    };
    int stickSpeed=100,deadzone=18;
};

// 主界面和设置页共用同一份运行配置，只有应用时才提交草稿。
extern GameSettings settings,draft;
extern bool settingsOpen,applyPending;
extern int settingsPage,binding;
extern const char* settingsNote;
inline constexpr int widths[]={960,1280,1600,1920,2560,3840};
inline constexpr int frameLimits[]={30,60,90,120,144,165,240,0};

bool SaveSettings();
void LoadSettings();
void OpenSettings();
