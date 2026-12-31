#include "SettingsUI.h"
#include "Climb.h"
#include "MountainUI.h"
#include "RenderStats.h"
#include "Settings.h"
#include "Wind.h"
#include "raymath.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

// 启动、切换全屏和设置页共用同一套应用逻辑。
// 窗口尺寸只在显示模式或分辨率变化时调整，其他设置不打断用户手动缩放。
void ApplySettings(Shader land,Shader display,bool resize)
{
    if (resize)
    {
        if (IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE)!=bool(settings.fullscreen))
        {
            ToggleBorderlessWindowed();
        }
        if (!settings.fullscreen)
        {
            int monitor=GetCurrentMonitor();
            int w=GetMonitorWidth(monitor),h=GetMonitorHeight(monitor);
            Vector2 origin=GetMonitorPosition(monitor);
            int width=std::max(960,std::min({widths[settings.resolution],w-20,(h-80)*16/9}));
            int height=width*9/16;
            SetWindowSize(width,height);
            SetWindowPosition(int(origin.x)+(w-width)/2,int(origin.y)+(h-height)/2);
        }
    }
    if (settings.vsync) { SetWindowState(FLAG_VSYNC_HINT); }
    else { ClearWindowState(FLAG_VSYNC_HINT); }
    SetTargetFPS(frameLimits[settings.fps]);
    if (IsAudioDeviceReady()) { SetMasterVolume(settings.master*.01f); }
    windGain.store(settings.wind*.01f);
    stepGain.store(settings.steps*.01f);
    breathGain.store(settings.breath*.01f);
    clickGain.store(settings.click*.01f);
    if (!land.id || !display.id) { return; } // 选山时尚未加载场景着色器。
    float brightness=settings.brightness*.01f;
    SetShaderValue(display,GetShaderLocation(display,"brightness"),&brightness,SHADER_UNIFORM_FLOAT);
    SetShaderValue(display,GetShaderLocation(display,"fxaa"),&settings.aa,SHADER_UNIFORM_INT);
    SetShaderValue(land,GetShaderLocation(land,"shadowQuality"),&settings.shadows,SHADER_UNIFORM_INT);
    float mountainHaze=settings.mountainHaze*.01f;
    SetShaderValue(land,GetShaderLocation(land,"mountainHaze"),&mountainHaze,SHADER_UNIFORM_FLOAT);
    Vector4 tint{settings.red/255.f,settings.green/255.f,settings.blue/255.f,1.f-settings.transparency*.01f};
    SetShaderValue(land,GetShaderLocation(land,"guideTint"),&tint,SHADER_UNIFORM_VEC4);
}

void ApplyPendingSettings(Shader land,Shader display)
{
    // 帧结束后切换窗口，避免同一帧内鼠标坐标与绘制尺寸不一致。
    if (applyPending)
    {
        bool resize=settings.fullscreen!=draft.fullscreen || settings.resolution!=draft.resolution;
        if (resize || settings.render!=draft.render || settings.autoRender!=draft.autoRender)
        {
            resolutionFactor=1;
            gpuMs=0;
            lastScaleTime=GetTime();
        }
        settings=draft;
        if (!settings.groundGuide || settings.transparency==100) { run.guiding=false; }
        ApplySettings(land,display,resize);
        settingsNote=SaveSettings()?"已应用并保存":"已应用，无法保存，请检查目录写入权限。";
        applyPending=false;
    }
}

// 与主界面复用按钮、卡片及缩放坐标。
static int activeSlider=-1;
static void SettingRow(float y,const char* title)
{
    if (frontMenu) { DrawInk(Ink::Line,420,y+47,666,2,Fade(sage,.24f)); }
    else { Box(420,y,666,48,panel); }
    Label(440,y+12,title,20);
}

static bool ChoiceRow(float y,const char* title,int& value,const char* const* choices,int count)
{
    SettingRow(y,title);
    bool previous=Button(736,y+5,44,38,"<");
    bool next=Button(1024,y+5,44,38,">");
    if (previous || next) { value=(value+count+(next?1:-1))%count; }
    CenterText(902,y+13,choices[value],20,teal);
    return previous || next;
}

static void SwitchRow(float y,const char* title,int& value)
{
    SettingRow(y,title);
    bool over=UIHit(RectUI(941,y,127,48));
    if (over && MenuClick())
    {
        value=!value;
        uiClick.store(true);
    }
    Label(960,y+13,value?"开":"关",19,value?teal:muted);
    DrawRectangleRounded(RectUI(1000,y+10,63,28),1,10,value?teal:Color{82,107,125,255});
    DrawCircleV(UIPos(value?1049:1014,y+24),10*scaleUI,over?gold:paper);
}

static void SliderRow(float y,const char* title,int& value,int low=0,int high=100,const char* suffix="%")
{
    SettingRow(y,title);
    bool over=UIHit(RectUI(660,y,310,48));
    if (over && MenuClick()) { activeSlider=int(y); }
    if (activeSlider==int(y))
    {
        float t=Clamp((MenuPointer().x-UIPos(672,0).x)/(286*scaleUI),0,1);
        value=low+int(roundf(t*(high-low)));
    }
    float t=float(value-low)/(high-low);
    Meter(672,y+21,286,t,teal);
    DrawCircleV(UIPos(672+286*t,y+24),(over || activeSlider==int(y)?10:8)*scaleUI,paper);
    CenterText(1027,y+13,TextFormat("%d%s",value,suffix),19,paper);
}

// 同一行对应一个动作，两端可以独立改键。分页只影响显示，存档顺序保持稳定。
static int controlPage=0;
static bool bindPad=false;
static const char* controlNames[ControlCount]={
    "前进","后退","向左","向右","快跑","休息","上一格","下一格","使用选中格",
    "背包","全山地图","标记","传送","手记 / 相册","收起委托","露营","交互 / 拾取 / 救援",
    "相机","三脚架","拍摄","放大","缩小","照片昵称","吹哨（多人）","隐藏界面","释放鼠标","暂停",
    "调试面板","切换全屏","断线重试","确认","返回","手势轮盘（多人）","丢出物资（多人）"
};
static void DrawBindings()
{
    const char* groups[]={"攀登","快捷栏","探索","摄影","系统"};
    constexpr int rows[][7]={
        {ActForward,ActBackward,ActLeft,ActRight,ActSprint,ActRest,ActWhistle},
        {ActPrevSlot,ActNextSlot,ActUseSlot,ActBag,ActGesture,ActDrop,-1},
        {ActMap,ActMark,ActTravel,ActJournal,ActTrack,ActCamp,ActUse},
        {ActCamera,ActTripod,ActPhoto,ActZoomIn,ActZoomOut,ActNames,ActHUD},
        {ActPause,ActCursor,ActStats,ActFullscreen,ActRetry,ActConfirm,ActBack}
    };
    for (int i=0;i<5;++i)
    {
        if (Button(420+134.f*i,158,128,39,groups[i],controlPage==i)) { controlPage=i; }
    }
    Label(438,207,"操作",16,muted);
    CenterText(762,207,"键盘 / 鼠标",16,muted);
    CenterText(975,207,"手柄",16,muted);
    for (int j=0;j<7;++j)
    {
        int action=rows[controlPage][j];
        if (action<0) { break; }
        float y=232.f+j*42;
        Label(438,y+8,controlNames[action],19,paper);
        for (int col=0;col<2;++col)
        {
            const char* name=col?PadLabel(draft.pads[action]):KeyLabel(draft.keys[action]);
            if (Button(660.f+col*213,y,204,36,name))
            {
                binding=action;
                bindPad=col!=0;
                settingsNote="";
            }
        }
    }
    if (controlPage==1)
    {
        Label(438,450,"滚动切换物品，首尾循环。选中后使用当前格。",17,teal);
        Label(438,480,"相机和三脚架取景时，滚轮只用于变焦。",16,muted);
    }
}

static void CaptureControl()
{
    CenterText(640,223,controlNames[binding],28,gold);
    CenterText(640,303,bindPad?"按下手柄按键":"按下新的快捷键",25,paper);
    bool allowRight=!bindPad && binding==ActUseSlot;
    CenterText(640,361,bindPad?"可按住 LB 或 RB 再按其他键。移动可拨动左摇杆。":
        allowRight?"按鼠标右键或键盘按键使用当前格。":"拍摄可用鼠标左键，变焦和切换物品可用滚轮。",18,muted);
    CenterText(640,444,settingsNote,18,gold);
    bool allowEscape=!bindPad && binding==ActBack;
    CenterText(640,535,allowRight?"Esc   /   LB + RB    取消":allowEscape?"鼠标右键   /   LB + RB    取消":"Esc   /   鼠标右键   /   LB + RB    取消",18,teal);
    // 监听时不绘制可点击的按钮，确认键、返回键都能被录入，不会触发菜单。
    int code=ReadBinding(bindPad);
    if ((!allowEscape && IsKeyPressed(KEY_ESCAPE)) || (!allowRight && IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) || code<0)
    {
        binding=-1;
        settingsNote="";
        return;
    }
    if (!code) { return; }
    int* list=bindPad?draft.pads:draft.keys;
    int other=-1;
    for (int i=0;i<ControlCount;++i)
    {
        if (i!=binding && list[i]==code && !CanShare(i,binding)) { other=i; break; }
    }
    if (AssignBinding(list,binding,code,bindPad))
    {
        // 跨分页互换时，明确告诉玩家另一个操作的新键位。
        static char result[192];
        if (other>=0)
        {
            std::snprintf(result,sizeof(result),"%s 与 %s 已互换，%s 改为 %s。点击应用后生效。",
                controlNames[binding],controlNames[other],controlNames[other],
                bindPad?PadLabel(list[other]):KeyLabel(list[other]));
        }
        binding=-1;
        settingsNote=other>=0?result:"已修改，点击应用后生效。";
    }
    else { settingsNote="按键不可用或无法互换，请换一个按键。"; }
}

void DrawSettings()
{
    bool capturing=binding>=0;
    if (MenuClick()) { settingsNote=""; }
    if (!MenuHeld()) { activeSlider=-1; }
    DrawRectangle(0,0,GetScreenWidth(),GetScreenHeight(),{4,13,24,147});
    MenuPanel(168,50,944,620,Banner::Survey,84,.14f);
    if (frontMenu)
    {
        DrawEmblem(Emblem::Settings,199,77,39,apricot);
        DrawMenuHeading(252,81,"游戏设置",32);
    }
    else { Label(202,81,"游戏设置",32,paper); }
    Label(924,92,"S E T T I N G S",15,muted);
    Box(196,140,888,1,Fade(muted,.3f));
    if (capturing) { CaptureControl(); return; }
    const char* tabs[]={"显示","画质","声音","操作","按键","界面","地面引导"};
    for (int i=0;i<7;i++)
    {
        if (frontMenu && settingsPage!=i)
        {
            float y=169.f+56*i;
            bool hover=UIHit(RectUI(195,y,194,48));
            if (hover) { DrawInk(Ink::Brush,195,y,194,48,Fade(sage,.12f)); }
            CenterText(292,y+13,tabs[i],20,hover?ivory:muted);
            if (!hover || !MenuClick()) { continue; }
            uiClick.store(true);
        }
        else if (!Button(195,169.f+56*i,194,48,tabs[i],settingsPage==i)) { continue; }
        // 仍按原逻辑结束按键监听和滑动。
        settingsPage=i;
        binding=activeSlider=-1;
        settingsNote="";
    }
    const char* hint="";
    auto& s=draft;
    if (settingsPage==0)
    {
        const char* modes[]={"窗口","无边框全屏"};
        const char* resolutions[]={"960 x 540","1280 x 720","1600 x 900","1920 x 1080","2560 x 1440","3840 x 2160"};
        const char* limits[]={"30 FPS","60 FPS","90 FPS","120 FPS","144 FPS","165 FPS","240 FPS","不限制"};
        ChoiceRow(169,"显示模式",s.fullscreen,modes,2);
        ChoiceRow(228,"分辨率",s.resolution,resolutions,6);
        SwitchRow(287,"垂直同步",s.vsync);
        ChoiceRow(346,"帧率上限",s.fps,limits,8);
        SliderRow(405,"画面亮度",s.brightness,65,135);
        SliderRow(464,"远山薄雾强度",s.mountainHaze);
        hint=s.fullscreen?"全屏跟随桌面，所选分辨率限制场景渲染尺寸，界面保持清晰。":"窗口会自动适配屏幕大小。垂直同步开启时，帧率还受刷新率限制。";
    }
    else if (settingsPage==1)
    {
        static const int presets[][5]={{65,0,0,40,0},{85,1,1,70,1},{100,1,2,100,1}};
        const char* levels[]={"低","中","高","自定义"};
        const char* shadows[]={"关闭","硬阴影","柔和阴影"};
        int level=3;
        for (int i=0;i<3;i++)
        {
            auto& p=presets[i];
            if (s.render==p[0] && s.aa==p[1] && s.shadows==p[2] && s.particles==p[3] && s.grass==p[4]) { level=i; }
        }
        SettingRow(169,"画质预设");
        Label(577,182,levels[level],18,teal);
        for (int i=0;i<3;i++)
        {
            if (Button(736.f+i*113,174,103,38,levels[i],level==i))
            {
                auto& p=presets[i];
                s.render=p[0]; s.aa=p[1]; s.shadows=p[2]; s.particles=p[3]; s.grass=p[4];
            }
        }
        SliderRow(220,s.autoRender?"渲染比例上限":"渲染比例",s.render,50,100);
        SwitchRow(271,"自动渲染比例   60 FPS",s.autoRender);
        SwitchRow(322,"抗锯齿  FXAA",s.aa);
        ChoiceRow(373,"阴影质量",s.shadows,shadows,3);
        SliderRow(424,"风雪与环境粒子",s.particles);
        SwitchRow(475,"地表草丛",s.grass);
        hint="画质只影响显示效果，不改变实际风力、气温与体力消耗。";
        if (s.autoRender) { hint="目标 60 FPS，自动调节场景渲染比例。界面保持清晰。"; }
    }
    else if (settingsPage==2)
    {
        SliderRow(169,"总音量",s.master);
        SliderRow(228,"风声与自然环境",s.wind);
        SliderRow(287,"脚步声",s.steps);
        SliderRow(346,"呼吸声",s.breath);
        SliderRow(405,"界面音效",s.click);
        hint="总音量控制全部声音。各项音量可以单独调至零。";
    }
    else if (settingsPage==3)
    {
        SliderRow(169,"鼠标灵敏度",s.sensitivity,20,250);
        SwitchRow(228,"反转垂直视角",s.invert);
        SliderRow(287,"垂直视野",s.fov,50,95,"°");
        SliderRow(346,"行走镜头晃动",s.bob);
        SliderRow(405,"手柄视角灵敏度",s.stickSpeed,20,250);
        SliderRow(464,"摇杆死区",s.deadzone,5,40);
        hint="如果行走时感到晕眩，可以降低镜头晃动或调节视野。";
    }
    else if (settingsPage==4)
    {
        DrawBindings();
        hint="点击键位修改，占用时互换。手柄可按住 LB 或 RB 组合使用。";
#if 0 // 旧页面只允许改十个键，现按动作分页，同时支持键鼠与手柄。
        const char* actions[]={"前进","后退","向左","向右","快跑","休息","能量棒","热饮","生火","保暖衣"};
        if (binding>=0)
        {
            int k=GetKeyPressed();
            if (k==KEY_ESCAPE || MenuBack()) { binding=-1; settingsNote=""; }
            else if (CanBind(k))
            {
                // 已占用的按键直接对调，保证每个动作都有按键。
                for (int& old:s.keys) { if (old==k) { old=s.keys[binding]; break; } }
                s.keys[binding]=k;
                binding=-1;
                settingsNote="";
            }
            else if (k) { settingsNote="此按键不可用，请换一个按键。"; }
        }
        for (int i=0;i<10;i++)
        {
            float x=420.f+338*(i%2),y=169.f+59*(i/2);
            Box(x,y,328,48,panel);
            Label(x+17,y+13,actions[i],19);
            if (Button(x+177,y+5,139,38,binding==i?"按下新键":KeyLabel(s.keys[i]),binding==i))
            {
                binding=i;
                settingsNote="";
            }
        }
        Label(421,483,"固定键   F 标记   G 传送   M 地图   V 引导仪   L 头灯   E 背包   H 隐藏   R 暂停",16,muted);
        Label(421,508,"探险键   J 手记   T 收起委托   C 相机   B 露营   X 长按搜寻或调查奇遇",16,teal);
        hint="点击按键后输入新键，占用时互换。Esc 取消改键。";
#endif
    }
    else if (settingsPage==5)
    {
        SliderRow(169,"界面缩放",s.hudScale,75,115);
        SwitchRow(228,"小地图",s.map);
        SwitchRow(287,"方向罗盘",s.compass);
        SwitchRow(346,"操作提示",s.tips);
        SwitchRow(405,TextFormat("渲染调试面板   %s",Shortcut(ActStats)),s.showFPS);
        hint=TextFormat("缩放只作用于攀登界面。按 %s 可以临时隐藏整个攀登界面。",Shortcut(ActHUD));
    }
    else
    {
        SwitchRow(169,"地面引导箭头",s.groundGuide);
        SliderRow(228,"透明度",s.transparency);
        SliderRow(287,"红色   R",s.red,0,255,"");
        SliderRow(346,"绿色   G",s.green,0,255,"");
        SliderRow(405,"蓝色   B",s.blue,0,255,"");
        SettingRow(464,"常用颜色");
        const Color colors[]={WHITE,gold,teal,{245,42,46,255},{90,165,255,255}};
        for (int i=0;i<5;i++)
        {
            float x=648.f+52*i;
            if (UIHit(RectUI(x,470,42,36)) && MenuClick())
            {
                s.red=colors[i].r; s.green=colors[i].g; s.blue=colors[i].b;
                uiClick.store(true);
            }
            Box(x,475,42,26,colors[i]);
        }
        Color preview={(unsigned char)s.red,(unsigned char)s.green,(unsigned char)s.blue,255};
        Box(929,470,133,36,{80,91,99,255});
        if (s.groundGuide)
        {
            Color tint=Fade(preview,1-s.transparency*.01f);
            Box(946,484,79,8,tint);
            DrawTriangle(UIPos(1025,475),UIPos(1025,501),UIPos(1048,488),tint);
        }
        hint=TextFormat("在快捷栏选中引导仪，按 %s 开关。关闭地面引导会同时隐藏箭头和文字。",Shortcut(ActUseSlot));
    }
    Label(421,536,settingsNote[0]?settingsNote:hint,16,settingsNote[0]?gold:muted);
    Box(196,574,888,1,Fade(muted,.3f));
    if (Button(195,596,194,50,"恢复默认"))
    {
        draft=GameSettings{};
        binding=-1;
        settingsNote="已恢复默认值，点击应用后生效。";
    }
    if (Button(674,596,178,50,"取消") || (!capturing && MenuBack()))
    {
        settingsOpen=false;
        binding=-1;
    }
    if (Button(867,596,217,50,"应用   Apply",true,binding<0)) { applyPending=true; }
}
