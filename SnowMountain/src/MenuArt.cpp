#include "MountainUI.h"
#include "rlgl.h"
#include <cmath>
#include <initializer_list>

namespace
{
RenderTexture2D atlas{},hudIcons{};
constexpr int iconCell=128,iconInset=16,iconSize=iconCell-2*iconInset;
constexpr int width=1280,height=256;
constexpr Color night={9,24,39,255},ice={155,219,236,255},glow={255,205,140,255};

// 横幅设计画布 640 × 128。远近山脊用不同轮廓，中央留出标题和图标的位置。
void Ridge(const Vector2* peaks,int count,Color base,Color light)
{
    for (int i=1;i<count;i++)
    {
        Vector2 a=peaks[i-1],b=peaks[i];
        Vector2 l={a.x,130},r={b.x,130};
        DrawTriangle(a,l,r,base);
        DrawTriangle(a,r,b,base);
        if (a.y>b.y+6)
        {
            DrawTriangle(a,{a.x+(b.x-a.x)*.34f,124},b,light);
        }
    }
}

void Snowcap(float x,float y,float size)
{
    auto p=[&](float u,float v){ return Vector2{x+u*size,y+v*size}; };
    const Vector2 edge[]={p(-42,36),p(-24,25),p(-20,28),p(-10,15),p(-13,30),
                          p(-3,14),p(4,20),p(5,12),p(17,19),p(14,14),p(31,26)};
    for (int i=1;i<11;++i)
    {
        DrawTriangle(p(0,0),edge[i-1],edge[i],i<6?paper:ice);
    }
}

void Pine(float x,float y,float size,Color tint)
{
    DrawRectangleRec({x-size*.022f,y-size*.58f,size*.044f,size*.58f},tint);
    for (int i=0;i<3;i++)
    {
        float w=size*(.116f+i*.043f),top=y-size*(1-.22f*i);
        DrawTriangle({x,top},{x-w,top+size*.43f},{x+w,top+size*.43f},tint);
    }
}

void Beacon()
{
    // 山顶桁架信号塔，暖色警示灯与弹窗断连斜杠呼应。
    constexpr Color steel={15,44,65,255};
    DrawLineEx({103,79},{109,38},2,steel);
    DrawLineEx({115,79},{109,38},2,steel);
    for (int i=0;i<4;++i)
    {
        float w=2.f+i*1.16f,y=48+i*7.f;
        DrawLineEx({109-w,y},{109+w+1,y+7},1,steel);
        DrawLineEx({109+w,y},{108-w,y+7},1,steel);
    }
    DrawRectangle(102,46,14,2,steel);
    DrawRectangle(108,25,2,22,steel);
    for (float radius:{9.f,15.f,22.f})
    {
        Color c=Fade(ice,1-radius*.032f);
        DrawRing({109,30},radius-1.2f,radius,315,405,18,c);
        DrawRing({109,30},radius-1.2f,radius,135,225,18,c);
    }
    DrawCircleV({109,30},6,Fade(gold,.23f));
    DrawCircleV({109,30},2.5f,glow);
}

void Landscape(Banner art)
{
    bool signal=art==Banner::Signal,camp=art==Banner::Camp;
    Color sky=camp?Color{42,113,113,255}:signal?Color{28,69,107,255}:Color{61,122,164,255};
    Color haze=camp?glow:signal?Color{111,193,206,255}:Color{253,225,181,255};
    DrawRectangleGradientV(0,0,640,105,night,sky);
    DrawRectangleGradientV(0,34,640,70,Fade(haze,0),haze);
    Vector2 sun=camp?Vector2{153,56}:signal?Vector2{514,49}:Vector2{401,56};
    for (int i=3;i>0;--i) { DrawCircleV(sun,18+i*9.f,Fade(haze,.07f)); }
    DrawCircleV(sun,18,signal?ice:glow);
    DrawRing(sun,29,29.7f,0,360,80,Fade(paper,.52f));
    for (int i=0;i<61;i++)
    {
        float x=12.f+(i*137)%615,y=7.f+(i*59)%49;
        if (i%8==0) { DrawLineEx({x,y},{x+29+i%3*12,y},1.2f,Fade(paper,.28f)); }
        else { DrawCircleV({x,y},i%5?.65f:1.12f,Fade(paper,.72f)); }
    }

    // 不使用游戏随机数，开菜单不影响天气、野生动物和事件。
    Vector2 far[41];
    for (int i=0;i<=40;i++)
    {
        float y=64+11*sinf(.46f*i)+8*sinf(1.82f*i)+5*cosf(3.7f*i);
        far[i]={16.f*i,y+(camp?10:0)};
    }
    Ridge(far,41,sky,Fade(ice,.35f));
    if (signal) { Beacon(); }
    Vector2 range[]={{0,52},{44,78},{75,69},{89,77},{109,72},{137,84},{169,53},
        {184,65},{197,60},{235,89},{269,82},{307,100},{365,92},{391,76},{413,79},
        {454,44},{469,53},{505,25},{548,61},{559,55},{606,81},{640,64}};
    if (signal) { range[17]={517,61}; range[16]={481,65}; }
    if (camp)
    {
        for (auto& p:range) { p.y=47+p.y*.56f; }
    }
    Ridge(range,22,camp?Color{36,89,86,255}:Color{34,73,104,255},Fade(ice,.45f));
    if (!camp)
    {
        Snowcap(169,53,.59f);
        Snowcap(454,44,.67f);
        if (!signal) { Snowcap(505,25,1.14f); }
    }
    const Vector2 foothills[]={{0,66},{63,93},{131,89},{212,111},{282,104},{335,112},
                               {428,98},{492,91},{531,94},{604,71},{640,75}};
    Ridge(foothills,11,night,Fade(teal,.13f));
    for (int i=0;i<46;i++)
    {
        float d=float((i*53)%181);
        float size=(camp?44.f:24.f)*(1-d/228)*(.48f+(i%7)*.1f);
        Pine(d,81+d*.20f,size,night);
        Pine(640-d,79+d*.19f,size*.87f,night);
    }
    if (camp)
    {
        DrawTriangle({460,69},{422,103},{487,103},gold);
        DrawTriangle({460,69},{487,103},{531,97},{195,118,67,255});
        DrawTriangle({460,69},{531,97},{497,71},glow);
        DrawTriangle({458,81},{438,103},{472,103},night);
        DrawLineEx({460,69},{405,105},1,glow);
    }
}

void Contours()
{
    DrawRectangleGradientH(0,0,640,128,night,{28,106,127,255});
    // 等高线仅为装饰，不对应可游玩山体或行进路线。
    for (int i=0;i<30;++i)
    {
        Vector2 a{};
        for (int j=0;j<=112;++j)
        {
            float t=j*2*PI/112;
            float r=(10+6*i)*(1+.09f*sinf(3*t+i*.11f)+.06f*cosf(5*t)+.025f*sinf(9*t));
            Vector2 b{397+2.35f*r*cosf(t),63+.75f*r*sinf(t)+.36f*r*cosf(t)};
            if (j) { DrawLineEx(a,b,i%5?.75f:1.5f,Fade(ice,i%5?.46f:.94f)); }
            a=b;
        }
    }
    Vector2 center{509,62};
    DrawRing(center,42,43,0,360,84,ice);
    DrawRing(center,32,33,0,360,72,ice);
    for (int i=0;i<24;++i)
    {
        float t=i*PI/12,x=cosf(t),y=sinf(t),r=i%6?37.f:31.f;
        DrawLineEx({509+x*r,62+y*r},{509+x*42,62+y*42},1.35f,paper);
    }
    DrawTriangle({524,27},{501,59},{517,65},glow);
    DrawTriangle({494,97},{517,65},{501,59},ice);
    DrawCircleV(center,3,night);
}
}

void LoadMenuArt()
{
    // 用两倍分辨率一次画完四张横幅，之后每张只绘制一个带透明度的矩形。
    atlas=LoadRenderTexture(width,height*4);
    if (!IsRenderTextureValid(atlas)) { UnloadMenuArt(); return; }
    BeginTextureMode(atlas);
    ClearBackground(night);
    for (int i=0;i<4;++i)
    {
        BeginScissorMode(0,i*height,width,height);
        BeginMode2D({{0,float(i*height)},{0,0},0,2});
        auto art=static_cast<Banner>(i);
        if (art==Banner::Survey) { Contours(); }
        else { Landscape(art); }

        // 只重写透明通道，四边淡出，嵌入不同深浅、圆角的面板时没有矩形硬边。
        rlDrawRenderBatchActive();
        rlDisableColorBlend();
        rlColorMask(false,false,false,true);
        constexpr float xs[]={0,37,603,640},ys[]={0,23,95,128};
        auto mask=[](int x,int y){ return (x==0 || x==3 || y==0 || y==3)?BLANK:WHITE; };
        for (int x=0;x<3;x++) for (int y=0;y<3;y++)
        {
            DrawRectangleGradientEx({xs[x],ys[y],xs[x+1]-xs[x],ys[y+1]-ys[y]},
                mask(x,y),mask(x,y+1),mask(x+1,y+1),mask(x+1,y));
        }
        rlDrawRenderBatchActive();
        rlColorMask(true,true,true,true);
        rlEnableColorBlend();
        EndMode2D();
        EndScissorMode();
    }
    EndTextureMode();
    GenTextureMipmaps(&atlas.texture);
    SetTextureFilter(atlas.texture,TEXTURE_FILTER_TRILINEAR);

    // 把原有的山峰、体力、温度和天气符号一次画到大图，缩小时保留斜线和圆弧的覆盖率。
    hudIcons=LoadRenderTexture((SnowIcon-PeakIcon+1)*iconCell,iconCell);
    if (!IsRenderTextureValid(hudIcons)) { return; }
    float savedScale=scaleUI,savedX=ox,savedY=oy;
    scaleUI=1; ox=oy=0;
    BeginTextureMode(hudIcons);
    ClearBackground({255,255,255,0});
    for (int id=PeakIcon;id<=SnowIcon;++id)
    {
        SymbolUI(id,float((id-PeakIcon)*iconCell+iconInset),iconInset,iconSize,id==PeakIcon?gold:WHITE);
    }
    EndTextureMode();
    scaleUI=savedScale; ox=savedX; oy=savedY;
    GenTextureMipmaps(&hudIcons.texture);
    SetTextureFilter(hudIcons.texture,TEXTURE_FILTER_TRILINEAR);
    rlTextureParameters(hudIcons.texture.id,RL_TEXTURE_MIPMAP_BIAS_RATIO,-30);
}

void UnloadMenuArt()
{
    if (atlas.id) { UnloadRenderTexture(atlas); }
    atlas={};
    if (hudIcons.id) { UnloadRenderTexture(hudIcons); hudIcons={}; }
}

bool DrawHudIcon(int id,float x,float y,float size,Color tint)
{
    if (id<PeakIcon || id>SnowIcon || !IsRenderTextureValid(hudIcons)) { return false; }
    // 峰顶雪帽和山体已分别着色。
    if (id==PeakIcon && !ColorIsEqual(tint,gold)) { return false; }
    Rectangle src={float((id-PeakIcon)*iconCell+iconInset),iconInset,iconSize,-iconSize};
    Rectangle dst=RectUI(x,y,size,size);
    dst.x=roundf(dst.x); dst.y=roundf(dst.y);
    dst.width=dst.height=roundf(dst.width);
    DrawTexturePro(hudIcons.texture,src,dst,{},0,id==PeakIcon?WHITE:tint);
    return true;
}

void DrawBanner(Banner art,float x,float y,float w,float h,float opacity)
{
    if (frontMenu)
    {
        // 手绘题花只占标题右侧，保留透明底。
        DrawMargin(art,x,y,w,h,opacity);
        return;
    }
    if (!atlas.id) { return; }
    // 保留太阳、罗盘的比例。超宽标题栏靠右排图，给左侧标题留白。
    float dw=fminf(w,h*5.6f),dh=fminf(h,w/4.6f);
    Rectangle src{0,float((3-static_cast<int>(art))*height),float(width),-float(height)};
    DrawTexturePro(atlas.texture,src,RectUI(x+w-dw,y+(h-dh)*.5f,dw,dh),{},0,Fade(WHITE,opacity));
}

void MenuPanel(float x,float y,float w,float h,Banner art,float header,float opacity)
{
    if (frontMenu)
    {
        DrawInk(Ink::Panel,x-5,y+3,w+10,h+9,{5,13,16,139});
        DrawInk(Ink::Panel,x-4,y-3,w+8,h+6,{16,35,40,254});
        DrawBanner(art,x+7,y+6,w-14,header,opacity);
        DrawInk(Ink::Frame,x+1,y+1,w-2,h-2,Fade(ivory,.22f));
        DrawInk(Ink::Line,x+25,y+4,69,5,apricot);
        return;
    }
    // 独立弹窗比普通 Tile 更实，避免底层卡片、昵称或按钮透过来。
    Box(x,y+5,w,h,{2,9,17,96});
    Box(x,y,w,h,{11,26,40,249});
    DrawBanner(art,x+6,y+5,w-12,header,opacity);
    DrawRectangleRoundedLinesEx(RectUI(x,y,w,h),.12f,8,scaleUI,{162,210,228,76});
}

void DrawSignalIcon(float x,float y,float radius,bool connecting)
{
    Vector2 center=UIPos(x,y);
    float r=radius*scaleUI;
    DrawCircleV(center,r+5*scaleUI,Fade(teal,.10f));
    DrawCircleV(center,r,night);
    DrawRing(center,r-1.4f*scaleUI,r,0,360,64,Fade(teal,.58f));
    Vector2 origin={center.x,center.y+r*.37f};
    float angle=connecting?float(fmod(GetTime()*210,360)):0.f;
    if (connecting) { DrawRing(center,r-2*scaleUI,r,angle,angle+94,28,teal); }
    // 扇形信号与醒目的断开斜线。探测和重连期间只显示信号及扫过的外圈。
    for (int i=0;i<3;++i)
    {
        float outer=r*(.45f+.255f*i);
        DrawRing(origin,outer-r*.097f,outer,225,315,32,i==2?paper:teal);
    }
    DrawCircleV(origin,r*.109f,teal);
    if (connecting) { return; }
    auto slash=[&](float width,Color tint)
    {
        Vector2 a={center.x-r*.52f,center.y-r*.55f},b={center.x+r*.52f,center.y+r*.49f};
        DrawLineEx(a,b,width,tint);
        DrawCircleV(a,width*.5f,tint);
        DrawCircleV(b,width*.5f,tint);
    };
    slash(.23f*r,night);
    slash(.106f*r,gold);
}
