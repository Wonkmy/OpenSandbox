#pragma once
#include "raylib.h"
#include <algorithm>
#include <fstream>
#include <string>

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
static GameSettings settings,draft;
static bool settingsOpen=false,applyPending=false;
static int settingsPage=0,binding=-1;
static const char* settingsNote="";
static constexpr int widths[]={960,1280,1600,1920,2560,3840};
static constexpr int frameLimits[]={30,60,90,120,144,165,240,0};

static bool CanBind(int k)
{
    return (k>=KEY_ZERO && k<=KEY_NINE) ||
        (k>=KEY_A && k<=KEY_Z && k!=KEY_E && k!=KEY_M && k!=KEY_R && k!=KEY_H &&
            k!=KEY_F && k!=KEY_G && k!=KEY_V && k!=KEY_L) ||
        k==KEY_SPACE || k==KEY_LEFT_SHIFT || k==KEY_LEFT_CONTROL || k==KEY_LEFT_ALT;
}

static const char* KeyLabel(int key)
{
    static const char* digits[]={"0","1","2","3","4","5","6","7","8","9"};
    if (key>=KEY_ZERO && key<=KEY_NINE) { return digits[key-KEY_ZERO]; }
    if (key==KEY_SPACE) { return "空格"; }
    if (key==KEY_LEFT_SHIFT) { return "Shift"; }
    if (key==KEY_LEFT_CONTROL) { return "Ctrl"; }
    if (key==KEY_LEFT_ALT) { return "Alt"; }
    static const char* letters[]={"A","B","C","D","E","F","G","H","I","J","K","L","M",
        "N","O","P","Q","R","S","T","U","V","W","X","Y","Z"};
    return letters[key-KEY_A];
}

static bool SaveSettings()
{
    const auto& s=settings;
    std::ofstream file("../../settings.ini");
    file<<"SnowMountain2\n"<<s.fullscreen<<' '<<s.resolution<<' '<<s.vsync<<' '<<s.fps<<' '<<s.brightness<<'\n'
        <<s.render<<' '<<s.aa<<' '<<s.shadows<<' '<<s.particles<<' '<<s.grass<<'\n'
        <<s.master<<' '<<s.wind<<' '<<s.steps<<' '<<s.breath<<' '<<s.click<<'\n'
        <<s.sensitivity<<' '<<s.invert<<' '<<s.fov<<' '<<s.bob<<'\n'
        <<s.hudScale<<' '<<s.map<<' '<<s.compass<<' '<<s.tips<<' '<<s.showFPS<<'\n';
    for (int k:s.keys) { file<<k<<' '; }
    file<<'\n'<<s.groundGuide<<' '<<s.transparency<<' '<<s.red<<' '<<s.green<<' '<<s.blue<<'\n';
    file<<s.mountainHaze<<'\n';
    file<<s.autoRender<<'\n';
    file.close();
    return !file.fail();
}

static void LoadSettings()
{
    std::ifstream file("../../settings.ini");
    GameSettings s;
    std::string version;
    if (!(file>>version) || (version!="SnowMountain1" && version!="SnowMountain2")) { return; }
    file>>s.fullscreen>>s.resolution>>s.vsync>>s.fps>>s.brightness
        >>s.render>>s.aa>>s.shadows>>s.particles>>s.grass
        >>s.master>>s.wind>>s.steps>>s.breath>>s.click
        >>s.sensitivity>>s.invert>>s.fov>>s.bob
        >>s.hudScale>>s.map>>s.compass>>s.tips>>s.showFPS;
    // 旧版只继承移动、快跑和休息，物资启用新默认键。旧 E 冲突时换成空闲键。
    bool legacy=version=="SnowMountain1";
    for (int i=0;i<(legacy?6:10);i++)
    {
        // 旧配置中占用新功能键的动作改用空闲键。
        // if (!(file>>s.keys[i]) || (!CanBind(s.keys[i]) && !(legacy && s.keys[i]==KEY_E))) { return; }
        if (!(file>>s.keys[i])) { return; }
        int k=s.keys[i];
        if (!CanBind(k) && !(legacy && k==KEY_E) && k!=KEY_F && k!=KEY_G && k!=KEY_V && k!=KEY_L) { return; }
        for (int j=0;j<i;j++) { if (s.keys[i]==s.keys[j]) { return; } }
    }
    // if (legacy)
    {
        for (int i=0;i<10;i++)
        {
            // if (s.keys[i]!=KEY_E) { continue; }
            if (CanBind(s.keys[i])) { continue; }
            for (int key=KEY_A;key<=KEY_Z;key++)
            {
                if (CanBind(key) && std::find(s.keys,s.keys+10,key)==s.keys+10) { s.keys[i]=key; break; }
            }
        }
    }
    for (int v:{s.fullscreen,s.vsync,s.aa,s.grass,s.invert,s.map,s.compass,s.tips,s.showFPS})
    {
        if (v<0 || v>1) { return; }
    }
    for (int v:{s.master,s.wind,s.steps,s.breath,s.click,s.bob,s.particles})
    {
        if (v<0 || v>100) { return; }
    }
    if (s.resolution<0 || s.resolution>5 || s.fps<0 || s.fps>7 || s.shadows<0 || s.shadows>2 ||
        s.render<50 || s.render>100 || s.brightness<65 || s.brightness>135 || s.fov<50 || s.fov>95 ||
        s.sensitivity<20 || s.sensitivity>250 || s.hudScale<75 || s.hudScale>115) { return; }
    // 旧配置没有尾部的引导参数，保留白色、默认开启。
    int enabled,transparency,r,g,b;
    if (!legacy && (file>>enabled>>transparency>>r>>g>>b) &&
        (enabled==0 || enabled==1) && transparency>=0 && transparency<=100 &&
        r>=0 && r<=255 && g>=0 && g<=255 && b>=0 && b<=255)
    {
        s.groundGuide=enabled;
        s.transparency=transparency;
        s.red=r; s.green=g; s.blue=b;
        // 旧配置没有远山薄雾参数，沿用默认值。
        int haze;
        if ((file>>haze) && haze>=0 && haze<=100) { s.mountainHaze=haze; }
        int automatic;
        if ((file>>automatic) && (automatic==0 || automatic==1)) { s.autoRender=automatic; }
    }
    settings=s;
}

static void OpenSettings()
{
    settingsOpen=true;
    draft=settings;
    settingsPage=0;
    binding=-1;
    settingsNote="";
}
