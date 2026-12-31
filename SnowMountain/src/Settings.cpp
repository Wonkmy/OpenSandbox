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

// 只用于读取旧设置；新设置不再将原来的固定快捷键排除在外。
static bool LegacyBind(int k)
{
    if (FieldKey(k)) { return false; }
    return (k>=KEY_ZERO && k<=KEY_NINE) ||
        (k>=KEY_A && k<=KEY_Z && k!=KEY_E && k!=KEY_M && k!=KEY_R && k!=KEY_H &&
            k!=KEY_F && k!=KEY_G && k!=KEY_V && k!=KEY_L) ||
        k==KEY_SPACE || k==KEY_LEFT_SHIFT || k==KEY_LEFT_CONTROL || k==KEY_LEFT_ALT;
}

#if 0 // 原显示函数只覆盖数字、字母和左修饰键，已由 Controls 统一标注键鼠和手柄。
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
#endif

bool SaveSettings()
{
    const auto& s=settings;
    // std::ofstream file(SNOW_SAVE("settings.ini")); // 正式版设置独立于 Saves。
    std::ofstream file(settingsFile);
    file<<"SnowMountain6\n"<<s.fullscreen<<' '<<s.resolution<<' '<<s.vsync<<' '<<s.fps<<' '<<s.brightness<<'\n'
        <<s.render<<' '<<s.aa<<' '<<s.shadows<<' '<<s.particles<<' '<<s.grass<<'\n'
        <<s.master<<' '<<s.wind<<' '<<s.steps<<' '<<s.breath<<' '<<s.click<<'\n'
        <<s.sensitivity<<' '<<s.invert<<' '<<s.fov<<' '<<s.bob<<'\n'
        <<s.hudScale<<' '<<s.map<<' '<<s.compass<<' '<<s.tips<<' '<<s.showFPS<<'\n';
    for (int k:s.keys) { file<<k<<' '; }
    file<<'\n';
    for (int k:s.pads) { file<<k<<' '; }
    file<<'\n'<<s.groundGuide<<' '<<s.transparency<<' '<<s.red<<' '<<s.green<<' '<<s.blue<<'\n';
    file<<s.mountainHaze<<'\n';
    file<<s.autoRender<<'\n';
    file<<s.stickSpeed<<' '<<s.deadzone<<'\n';
    file.close();
    return !file.fail();
}

void LoadSettings()
{
    // std::ifstream file(SNOW_SAVE("settings.ini"));
    std::ifstream file(settingsFile);
    GameSettings s;
    std::string version;
    if (!(file>>version) || (version!="SnowMountain1" && version!="SnowMountain2" && version!="SnowMountain3" && version!="SnowMountain4" && version!="SnowMountain5" && version!="SnowMountain6")) { return; }
    file>>s.fullscreen>>s.resolution>>s.vsync>>s.fps>>s.brightness
        >>s.render>>s.aa>>s.shadows>>s.particles>>s.grass
        >>s.master>>s.wind>>s.steps>>s.breath>>s.click
        >>s.sensitivity>>s.invert>>s.fov>>s.bob
        >>s.hudScale>>s.map>>s.compass>>s.tips>>s.showFPS;
    // 旧版只继承移动、快跑和休息，物资启用新默认键。旧 E 冲突时换成空闲键。
    bool legacy=version=="SnowMountain1";
    bool current=version=="SnowMountain3" || version=="SnowMountain4" || version=="SnowMountain5" || version=="SnowMountain6";
    if (current)
    {
        for (bool pad:{false,true})
        {
            int* list=pad?s.pads:s.keys;
            if (version=="SnowMountain3")
            {
                // v3 的 6～9 是物资，14、15 是引导仪和头灯。其余操作原样迁移。
                int old[35];
                for (int& key:old) { if (!(file>>key)) { return; } }
                std::copy_n(old,6,list);
                std::copy_n(old+10,4,list+ActBag);
                std::copy(old+16,old+35,list+ActJournal);
                if (pad)
                {
                    // 旧物资的左右键和快门可直接复用，避免覆盖玩家自定义的其他动作。
                    list[ActPrevSlot]=old[9];
                    list[ActNextSlot]=old[7];
                    list[ActUseSlot]=old[22];
                }
            }
            // v4 每组到返回键为止，不能把手柄的第一项读成手势键。
            // else { for (int i=0;i<ControlCount;++i) { if (!(file>>list[i])) { return; } } }
            else
            {
                int count=version=="SnowMountain4"?ActGesture:version=="SnowMountain5"?ActDrop:ControlCount;
                for (int i=0;i<count;++i) { if (!(file>>list[i])) { return; } }
            }
            if ((version=="SnowMountain3" || version=="SnowMountain4") && std::find(list,list+ActGesture,list[ActGesture])!=list+ActGesture)
            {
                // 不覆盖玩家原有的 Z 或十字键上。
                for (int key=pad?1:KEY_A;key<(pad?padLB+padRB:mouseShot);++key)
                {
                    if (ValidBinding(ActGesture,key,pad) && std::find(list,list+ActGesture,key)==list+ActGesture)
                    { list[ActGesture]=key; break; }
                }
            }
            if (version!="SnowMountain6")
            {
                auto freeKey=[&](int code){ return std::find(list,list+ActDrop,code)==list+ActDrop; };
                // 仅迁移旧的默认哨键。已有自定义操作优先，新增功能改用空闲键。
                if (!pad && list[ActWhistle]==KEY_Q && freeKey(KEY_V)) { list[ActWhistle]=KEY_V; }
                if (!freeKey(list[ActDrop]))
                {
                    for (int code=pad?1:KEY_A;code<(pad?padLB+padRB:mouseShot);++code)
                    {
                        if (freeKey(code) && ValidBinding(ActDrop,code,pad)) { list[ActDrop]=code; break; }
                    }
                }
            }
            for (int i=0;i<ControlCount;++i)
            {
                if (!ValidBinding(i,list[i],pad)) { return; }
                for (int j=0;j<i;++j) { if (list[j]==list[i] && !CanShare(i,j)) { return; } }
            }
        }
    }
    else for (int i=0;i<(legacy?6:10);i++)
    {
        // 旧配置中占用新功能键的动作改用空闲键。
        // if (!(file>>s.keys[i]) || (!CanBind(s.keys[i]) && !(legacy && s.keys[i]==KEY_E))) { return; }
        // v2 多出的四个物资键只读出，不再占用 1～4 等键位。
        if (i>=ActPrevSlot) { int unused; if (!(file>>unused)) { return; } continue; }
        if (!(file>>s.keys[i])) { return; }
        int k=s.keys[i];
        // 旧配置占用探险键时沿用下方的空闲键迁移，保留其他设置。
        // if (!CanBind(k) && !(legacy && k==KEY_E) && k!=KEY_F && k!=KEY_G && k!=KEY_V && k!=KEY_L) { return; }
        if (!LegacyBind(k) && !FieldKey(k) && !(legacy && k==KEY_E) && k!=KEY_F && k!=KEY_G && k!=KEY_V && k!=KEY_L) { return; }
        for (int j=0;j<i;j++) { if (s.keys[i]==s.keys[j]) { return; } }
    }
    if (!current)
    {
        // 优先保留玩家已经设置的键位。新增的动作（例如吹哨）才让出被占用的键。
        for (int i=ActBag;i<ControlCount;++i)
        {
            if (std::find(s.keys,s.keys+ActPrevSlot,s.keys[i])==s.keys+ActPrevSlot) { continue; }
            for (int key=KEY_A;key<=KEY_Z;key++)
            {
                if (std::find(s.keys,s.keys+ControlCount,key)==s.keys+ControlCount) { s.keys[i]=key; break; }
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
        if (current)
        {
            if (!(file>>s.stickSpeed>>s.deadzone) || s.stickSpeed<20 || s.stickSpeed>250 ||
                s.deadzone<5 || s.deadzone>40) { return; }
        }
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
