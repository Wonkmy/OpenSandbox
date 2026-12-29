#include "Outfit.h"
#include "Climbers.h"
#include "MountainUI.h"
#include "ResourcePack.h"
#include "Wind.h"
#include "raymath.h"
#include "rlgl.h"
#include <cmath>
#include <filesystem>
#include <fstream>

// 四个部件共用一张固定色卡。网络和存档都只保存色号，顺序保持一致。
Color OutfitColor(int index)
{
    static constexpr Color colors[]={
        {240,239,222,255},{38,42,49,255},{99,113,127,255},{177,186,193,255},
        {82,52,39,255},{151,94,56,255},{200,42,50,255},{237,83,40,255},
        {252,148,40,255},{244,198,63,255},{194,162,106,255},{124,50,58,255},
        {178,209,81,255},{95,145,67,255},{36,91,66,255},{30,157,144,255},
        {105,216,201,255},{92,190,228,255},{45,123,186,255},{56,77,193,255},
        {107,77,171,255},{43,62,84,255},{173,90,161,255},{235,130,154,255}
    };
    return colors[index];
}

static constexpr char profilePath[]=SNOW_SAVE("multiplayer-look.ini");

snow::net::Appearance LoadOutfit()
{
    snow::net::Appearance look;
    std::ifstream input(profilePath);
    for (int i=0;i<4;i++)
    {
        int shape,color;
        if (!(input>>shape>>color) || shape<0 || shape>=5 || color<0 || color>=24) { return {}; }
        look.style[i]=static_cast<unsigned char>(shape);
        look.color[i]=static_cast<unsigned char>(color);
    }
    return look;
}

bool SaveOutfit(const snow::net::Appearance& look)
{
    // 确认才写盘，先写临时文件。昵称不落在角色配置里。
    std::string temp=std::string(profilePath)+".tmp";
    std::ofstream file(temp,std::ios::trunc);
    for (int i=0;i<4;i++) { file<<int(look.style[i])<<" "<<int(look.color[i])<<"\n"; }
    file.close();
    if (!file) { return false; }
    std::error_code error;
    std::filesystem::rename(temp,profilePath,error);
    return !error;
}

static RenderTexture2D previewTarget{};

void UnloadOutfitPreview()
{
    if (!previewTarget.id) { return; }
    UnloadRenderTexture(previewTarget);
    previewTarget={};
}

static void PreviewOutfit(const snow::net::Appearance& look,int part)
{
    static float angle=.28f;
    static bool close=false,drag=false;
    auto area=RectUI(68,118,422,404);
    if (MenuClick()) { drag=UIHit(area); }
    else if (!MenuHeld()) { drag=false; }
    // 正面朝向镜头时，原 angle+=GetMouseDelta().x*.012f/scaleUI 会向反方向转。
    // 按下当帧不计入拖动，避免鼠标进入预览区时的位移让模型跳转。
    else if (drag) { angle=std::remainder(angle-MenuDragX()*.012f/scaleUI,2*PI); }
    if (Button(91,530,98,35,"转身")) { angle=std::remainder(angle+PI,2*PI); }
    if (Button(367,530,100,35,close?"全身":"细节")) { close=!close; }
    CenterText(278,539,"拖动旋转",16,muted);
    float pixels=(close?(part==0?720.f:405.f):193.f)*scaleUI;
    const float focus[]={1.60f,1.17f,.53f,.20f};
    float y=close?focus[part]:.94f;
    if (!close)
    {
        auto foot=UIPos(279,504);
        DrawEllipse(int(foot.x),int(foot.y),105*scaleUI,12*scaleUI,{7,17,26,196});
        DrawEllipseLines(int(foot.x),int(foot.y),117*scaleUI,16*scaleUI,Fade(teal,.32f));
    }
    // 只对人物区域做 2×2 超采样。对齐屏幕像素，双线性缩回时刚好平均四个采样点。
    area={roundf(area.x),roundf(area.y),roundf(area.width),roundf(area.height)};
    int w=int(area.width)*2,h=int(area.height)*2;
    if (previewTarget.texture.width!=w || previewTarget.texture.height!=h)
    {
        UnloadOutfitPreview();
        previewTarget=LoadRenderTexture(w,h);
        if (IsRenderTextureValid(previewTarget)) { SetTextureFilter(previewTarget.texture,TEXTURE_FILTER_BILINEAR); }
    }
    bool offscreen=IsRenderTextureValid(previewTarget);
    Vector3 at={0,y,0};
    float height=area.height/pixels;
    if (offscreen)
    {
        BeginTextureMode(previewTarget);
        ClearBackground(BLANK);
    }
    else
    {
        // 显存不足时沿用原窗口裁剪预览。
        Vector2 center=UIPos(279,321);
        at={(GetScreenWidth()*.5f-center.x)/pixels,y+(center.y-GetScreenHeight()*.5f)/pixels,0};
        height=GetScreenHeight()/pixels;
        BeginScissorMode(int(area.x),int(area.y),int(area.width),int(area.height));
    }
    Camera3D view{at+Vector3{0,0,5},at,{0,1,0},height,CAMERA_ORTHOGRAPHIC};
    ClimberPose pose{};
    pose.look=look;
    pose.yaw=PI+angle;
    pose.alpha=1;
    pose.breath=sinf(float(GetTime()*2.2));
    // 场景的远裁剪面可达 4500 米。预览只需覆盖近处角色，避免眼眉、拉链等细节闪烁。
    const double nearPlane=rlGetCullDistanceNear(),farPlane=rlGetCullDistanceFar();
    rlSetClipPlanes(.1,10);
    BeginMode3D(view);
    rlDisableBackfaceCulling();
    rlSetTexture(rlGetTextureIdDefault());
    rlBegin(RL_TRIANGLES);
    DrawClimberModel(pose,nullptr,{},2);
    rlEnd();
    EndMode3D();
    rlEnableBackfaceCulling();
    rlSetClipPlanes(nearPlane,farPlane);
    if (offscreen)
    {
        EndTextureMode();
        // 透明黑背景缩放后，边缘颜色已包含覆盖率，不能再乘一次透明度。
        BeginBlendMode(BLEND_ALPHA_PREMULTIPLY);
        DrawTexturePro(previewTarget.texture,{0,0,float(w),-float(h)},area,{},0,WHITE);
        EndBlendMode();
    }
    else { EndScissorMode(); }
}

void DrawOutfit(snow::net::Appearance& look,const snow::net::Appearance& saved)
{
    static int part=0;
    static constexpr const char* parts[]={"头部","冲锋衣","裤子","鞋子"};
    static constexpr const char* names[][5]={
        {"短发","侧分","发髻","卷发","络腮胡"},
        {"轻量","拼色","连帽","绗缝","长款"},
        {"直筒","工装","束脚","护膝","宽松"},
        {"越野鞋","短靴","高帮靴","雪地靴","徒步鞋"}
    };
    MenuPanel(67,115,424,542,Banner::Summit,113);
    // 深色山景在角色预览层之后，不遮挡转身或局部放大。
    DrawPrint(1,RectUI(75,123,408,448),Fade(ivory,.19f));
    DrawInk(Ink::Line,92,566,374,3,Fade(sage,.4f));
    if (Button(91,582,180,52,"一键随机"))
    {
        for (int i=0;i<4;i++)
        {
            look.style[i]=static_cast<unsigned char>(GetRandomValue(0,4));
            look.color[i]=static_cast<unsigned char>(GetRandomValue(0,23));
        }
    }
    if (Button(286,582,181,52,"恢复上次",false,look!=saved)) { look=saved; }
    for (int i=0;i<4;i++)
    {
        float x=542.f+i*162;
        if (Button(x,237,153,52,parts[i],part==i)) { part=i; }
        Box(x+11,257,11,11,OutfitColor(look.color[i]));
    }
    Label(542,312,"款式",19,teal);
    Label(625,314,part==0?"发型与五官成套切换":"独立选择款式和颜色",16,muted);
    for (int i=0;i<5;i++)
    {
        if (Button(542.f+i*130,345,119,46,names[part][i],look.style[part]==i))
        {
            look.style[part]=static_cast<unsigned char>(i);
        }
    }
    Label(542,412,part==0?"发色与眉须":"颜色",19,teal);
    for (int i=0;i<24;i++)
    {
        float x=542.f+(i%12)*54,y=449.f+(i/12)*52;
        auto cell=RectUI(x,y,44,41);
        bool hover=UIHit(cell);
        if (hover && MenuClick())
        {
            look.color[part]=static_cast<unsigned char>(i);
            uiClick.store(true);
        }
        DrawInk(Ink::Brush,x,y,44,41,OutfitColor(i));
        if (look.color[part]==i || hover)
        {
            DrawInk(Ink::Frame,x-3,y-3,50,47,look.color[part]==i?apricot:ivory);
        }
        if (look.color[part]==i)
        {
            DrawCircleV(UIPos(x+22,y+20),11*scaleUI,ink);
            StrokeUI(UIPos(x+16,y+20),UIPos(x+21,y+25),2*scaleUI,paper);
            StrokeUI(UIPos(x+21,y+25),UIPos(x+29,y+15),2*scaleUI,paper);
        }
    }
    PreviewOutfit(look,part);
}
