#include "Settings.h"
#include <algorithm>
#include "ResourcePack.h"
#include <fstream>
#include <string>

GameSettings settings,draft;
bool settingsOpen=false,applyPending=false;
int settingsPage=0,binding=-1;
const char* settingsNote="";

static bool FieldKey(int k)
{
    return k==KEY_J || k==KEY_T || k==KEY_C || k==KEY_B || k==KEY_X;
}

bool CanBind(int k)
{
    if (FieldKey(k)) { return false; }
    return (k>=KEY_ZERO && k<=KEY_NINE) ||
        (k>=KEY_A && k<=KEY_Z && k!=KEY_E && k!=KEY_M && k!=KEY_R && k!=KEY_H &&
            k!=KEY_F && k!=KEY_G && k!=KEY_V && k!=KEY_L) ||
        k==KEY_SPACE || k==KEY_LEFT_SHIFT || k==KEY_LEFT_CONTROL || k==KEY_LEFT_ALT;
}

const char* KeyLabel(int key)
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

bool SaveSettings()
{
    const auto& s=settings;
    // std::ofstream file(SNOW_SAVE("settings.ini")); // 正式版设置独立于 Saves。
    std::ofstream file(settingsFile);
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

void LoadSettings()
{
    // std::ifstream file(SNOW_SAVE("settings.ini"));
    std::ifstream file(settingsFile);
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
        // 旧配置占用探险键时沿用下方的空闲键迁移，保留其他设置。
        // if (!CanBind(k) && !(legacy && k==KEY_E) && k!=KEY_F && k!=KEY_G && k!=KEY_V && k!=KEY_L) { return; }
        if (!CanBind(k) && !FieldKey(k) && !(legacy && k==KEY_E) && k!=KEY_F && k!=KEY_G && k!=KEY_V && k!=KEY_L) { return; }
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

void OpenSettings()
{
    settingsOpen=true;
    draft=settings;
    settingsPage=0;
    binding=-1;
    settingsNote="";
}
