#pragma once
#include "Climb.h"
#include "Wind.h"
#include "RenderStats.h"

static Font uiFont;
static bool guide=false,packing=false,quitDemo=false;
// 原暂停音量现与设置页共用 settings.master。
// static float volume=.68f;
static float scaleUI,ox,oy;
static const Color paper={241,246,250,255},muted={177,202,219,255},gold={255,184,95,255};
static const Color ink={13,28,43,238},panel={28,49,68,233},teal={103,218,208,255};

static void LoadMountainFont()
{
    const char* text="°·、。一上下不与丛严个中临为主义之也买于互交亮人仅仍从仓付以仪件价休优会传位低体余作佳使例侧保修值停充先光入全关内册再写决准减出击刃分切初删判到制刷前剩力功加动励包化升半单占原去及双反发取受变口只可台右吃各合同后向吧启吸吹呼和品响售商喝回固图在地场坠坡垂基堆境增壁声处备复多夜大天失头奖如始子字存安完定实密寒寸导将小尚尺尽局屏山岩岭峡峰崖巅左差已币布带帧常幕并库应底店度建开式引强当录影往徒得快总恢息情意感慢戏成我或战戴所手打扣抗报抵拔拥择持指按挑挡换捷探接控推提携操攀支收改放效敏数整文断新方旁旗无时明易星显晃晕景晰晴暂暖暴更最月有木未本机权杉材束板极林果架染柔查标栏根格框桌档检棒模橙次款正此步段母每比气沉没沿法注海消淡深清渐温渲游滑满火灯灵点烧热照燃爬版物独率玩环瓶生用由电甸画界留登白的盏盘目直相省看眩石硬确碎示离秋秒移稍穹空穿窗站算箭米粒索红纪纵线结绕给继续绿缓缩罗置耗背能脊脚脱自至色节花草荐落蓝薄藏行衣补表装见视角计认议记设证试该详请调谷负败货质购费资走起超越足跑距跟路身转载输辨边达过近返还进远连退送适选透速遇遮避部配释重野量金针钟银锁键锯镜长门闭间阴附际降限陡除险随隐难雪零雾需露靠面音页顶项预颜额风飘食饮饰首高默鼠齿！（），";
    int n=0;
    int* codes=LoadCodepoints(text,&n);
    std::vector<int> chars(codes,codes+n);
    UnloadCodepoints(codes);
    for (int c=32;c<=126;c++) { chars.push_back(c); }
    // raylib 逐字线性查找，先放罗盘和调试面板频繁使用的数字及英文。
    std::rotate(chars.begin(),chars.begin()+n,chars.end());
    const char* font=FileExists("C:/Windows/Fonts/Deng.ttf")?"C:/Windows/Fonts/Deng.ttf":"C:/Windows/Fonts/simhei.ttf";
    if (FileExists("Summit.ttf")) { font="Summit.ttf"; }
    uiFont=LoadFontEx(font,54,chars.data(),int(chars.size()));
    SetTextureFilter(uiFont.texture,TEXTURE_FILTER_BILINEAR);
    // raylib 在 TTF 图集右下角预留 3×3 白块。只取中心像素，双线性过滤不会采到字形。
    // 文字、图标和面板共用纹理；回退到默认字体时沿用 raylib 自己的白块。
    Texture2D atlas=uiFont.texture;
    if (atlas.id && atlas.id!=GetFontDefault().texture.id && atlas.width>=3 && atlas.height>=3)
    {
        SetShapesTexture(atlas,{atlas.width-2.f,atlas.height-2.f,1,1});
    }
}

static void LayoutUI()
{
    scaleUI=fminf(GetScreenWidth()/1280.f,GetScreenHeight()/720.f);
    if (screen==Climbing || screen==Entering) { scaleUI*=settings.hudScale*.01f; }
    ox=(GetScreenWidth()-1280*scaleUI)/2;
    oy=(GetScreenHeight()-720*scaleUI)/2;
}
static Rectangle RectUI(float x,float y,float w,float h)
{
    return {ox+x*scaleUI,oy+y*scaleUI,w*scaleUI,h*scaleUI};
}
static void Box(float x,float y,float w,float h,Color c)
{
    DrawRectangleRounded(RectUI(x,y,w,h),.12f,6,c);
}
static void Label(float x,float y,const char* s,float size=21,Color c=paper)
{
    DrawTextEx(uiFont,s,{ox+x*scaleUI,oy+y*scaleUI},size*scaleUI,scaleUI,c);
}
// 调试面板使用窗口坐标，独立于 HUD 缩放，弹窗和 H 键都不改变其层级。
static Rectangle statsRect{};
static bool statsDocked=true,statsCaptured=false;
static void UpdateRenderPanel(bool mouseFree)
{
    static bool dragging=false;
    static Vector2 grab{};
    if (IsKeyPressed(KEY_F4))
    {
        settings.showFPS=!settings.showFPS;
        if (settingsOpen) { draft.showFPS=settings.showFPS; }
        SaveSettings();
    }
    statsCaptured=false;
    if (!settings.showFPS || !mouseFree || !IsWindowFocused() || !IsMouseButtonDown(MOUSE_BUTTON_LEFT))
    {
        dragging=false;
    }
    if (!settings.showFPS) { return; }
    float w=float(GetScreenWidth()),h=float(GetScreenHeight());
    float s=fminf(w/1280,h/720);
    statsRect.width=284*s;
    statsRect.height=168*s;
    if (statsDocked)
    {
        statsRect.x=w-296*s;
        statsRect.y=10*s;
    }
    Vector2 mouse=GetMousePosition();
    bool over=mouseFree && CheckCollisionPointRec(mouse,statsRect);
    if (over && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
    {
        dragging=true;
        grab={mouse.x-statsRect.x,mouse.y-statsRect.y};
    }
    if (dragging)
    {
        if (Vector2LengthSqr(GetMouseDelta())>0) { statsDocked=false; }
        statsRect.x=mouse.x-grab.x;
        statsRect.y=mouse.y-grab.y;
    }
    statsRect.x=Clamp(statsRect.x,0,w-statsRect.width);
    statsRect.y=Clamp(statsRect.y,0,h-statsRect.height);
    statsCaptured=over || dragging;
}

static bool UIHit(Rectangle rect)
{
    return !statsCaptured && CheckCollisionPointRec(GetMousePosition(),rect);
}

static void DrawRenderPanel(int width,int height,int triangles,int vertices,int meshes,int snow)
{
    if (!settings.showFPS || statsRect.width<=0) { return; }
    // 用未截断的实际帧时间，保留卡顿峰值。这里不是 GPU 计时。
    static float samples[120]={};
    static int head=0;
    float ms=GetFrameTime()*1000;
    samples[head]=ms;
    head=(head+1)%120;
    float peak=*std::max_element(samples,samples+120);
    float s=statsRect.width/284,x=statsRect.x,y=statsRect.y;
    auto text=[&](float dx,float dy,const char* str,float size,Color color)
    {
        DrawTextEx(uiFont,str,{x+dx*s,y+dy*s},size*s,.5f*s,color);
    };
    DrawRectangleRounded(statsRect,.1f,6,{6,16,26,235});
    DrawRectangleRoundedLinesEx(statsRect,.1f,6,s,Fade(statsCaptured?teal:muted,.6f));
    text(10,4,TextFormat("%d FPS",GetFPS()),21,ms>33.34f?Color{255,125,80,255}:teal);
    text(106,7,TextFormat("%.1f ms",ms),17,paper);
    text(248,7,"F4",16,muted);
    // 近 120 帧耗时图，黄线约 16.7 ms，超过 33.3 ms 标红。
    for (int i=0;i<120;i++)
    {
        float sample=samples[(head+i)%120];
        float bar=fminf(24,sample*.48f);
        DrawRectangleRec({x+(10+2.2f*i)*s,y+(53-bar)*s,2*s,bar*s},sample>33.34f?Color{255,125,80,255}:teal);
    }
    DrawRectangleRec({x+10*s,y+45*s,264*s,s},Fade(gold,.72f));
    // 旧 Tris 混合了场景面数与提交量，拆分后单独列出 GPU 裁剪结果。
    // text(10,56,TextFormat("Tris  %d",triangles),17,paper);
    bool uiOnly=triangles==0;
    text(10,55,TextFormat("Scene %d",triangles),16,paper);
    text(146,55,TextFormat("Submit %d",uiOnly?0:frameStats.submitted),16,paper);
    text(10,73,uiOnly?"GPU Clip 0":lastStats.clipped<0?"GPU Clip N/A":TextFormat("GPU Clip %d",lastStats.clipped),15,teal);
    text(146,73,TextFormat("Draw Calls %d",lastStats.calls),16,gold);
    text(10,91,TextFormat("3D Calls %d",uiOnly?0:frameStats.sceneCalls),15,muted);
    text(146,91,TextFormat("Verts %d",vertices),15,muted);
    text(10,109,TextFormat("Mesh %d  Snow %d",meshes,snow),14,muted);
    text(146,109,TextFormat("Peak %.1f ms",peak),15,peak>33.34f?gold:muted);
    text(10,128,TextFormat("%dx%d    FXAA %s    VSync %s",width,height,!uiOnly && settings.aa?"ON":"OFF",settings.vsync?"ON":"OFF"),14,muted);
    // Ranges 是一次 MultiDraw 内的静态索引段数，不包含动物和雪粒。
    text(10,146,uiOnly || gpuMs<=0?"GPU --":TextFormat("GPU %.1f ms",gpuMs),14,teal);
    text(116,146,TextFormat("Ranges %d   Fauna %d",uiOnly?0:visibleRanges,uiOnly?0:visibleAnimals),14,muted);
}

static bool Button(float x,float y,float w,float h,const char* s,bool accent=false,bool enabled=true,bool interactive=true)
{
    Rectangle r=RectUI(x,y,w,h);
    bool hover=interactive && enabled && UIHit(r);
    Box(x,y,w,h,!enabled?panel:accent?(hover?paper:gold):(hover?Color{56,86,110,255}:panel));
    if (enabled && w>55)
    {
        DrawRectangleRoundedLinesEx(r,.12f,6,scaleUI,hover?paper:Fade(paper,.22f));
        if (accent) { Box(x+8,y+h-4,w-16,2,{173,96,31,135}); }
    }
    float width=MeasureTextEx(uiFont,s,22,1).x;
    Label(x+(w-width)/2,y+(h-22)/2,s,22,!enabled?muted:accent?ink:paper);
    bool pressed=hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    if (pressed) { uiClick.store(true); }
    return pressed;
}
static void Meter(float x,float y,float w,float value,Color c)
{
    Box(x,y,w,6,{56,78,96,255});
    if (value>0) { Box(x,y,w*Clamp(value,0,1),6,c); }
}

/* 原左右分栏选山界面，改为横排卡片，物资配置移至确认弹窗。
static bool DrawMenu(int& choice)
{
    DrawRectangle(0,0,GetScreenWidth(),GetScreenHeight(),{7,19,31,85});
    Label(84,48,"雪境之巅",53);
    Label(88,112,"S N O W   M O U N T A I N     /     单人攀登",17,paper);
    Box(82,161,494,499,ink);
    Box(597,161,600,499,ink);
    Label(110,186,"01   选择山峰",24,gold);
    for (int i=0;i<5;i++)
    {
        float y=236.f+81*i;
        bool over=UIHit(RectUI(105,y,448,70));
        if (over && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) { choice=i; }
        Box(105,y,448,70,i==choice?Color{48,79,95,255}:over?Color{41,65,84,255}:panel);
        if (i==choice) { Box(105,y+9,4,52,gold); }
        Label(126,y+19,routes[i].name,26);
        Label(242,y+10,routes[i].note,18,muted);
        Label(242,y+37,TextFormat("纵深 %.0f m   峰顶 %.0f C",profiles[i].length,profiles[i].topTemp),15,muted);
        Label(438,y+21,TextFormat("%d m",routes[i].peak),22,i==choice?gold:paper);
    }
    Label(625,186,"02   出发准备",24,gold);
*/
// 卡片插画使用局部坐标绘制，每座山有独立的山形、植被和配色。
static void MountainIcon(int id,float x,float y)
{
    const Color sky[]={{105,161,157,255},{119,181,202,255},{69,84,128,255},{205,136,101,255},{86,127,168,255}};
    const Color ridge[]={{36,91,82,255},{77,124,85,255},{52,53,85,255},{127,66,48,255},{40,74,113,255}};
    Color dark=ridge[id],ice={241,248,251,255};
    auto point=[&](float u,float v){ return Vector2{ox+(x+u)*scaleUI,oy+(y+v)*scaleUI}; };
    auto tri=[&](float a,float b,float c,float d,float e,float f,Color tint)
    {
        DrawTriangle(point(a,b),point(c,d),point(e,f),tint);
    };
    auto peak=[&](float left,float top,float h,float right)
    {
        tri(left,128,right,128,top,h,dark);
        tri(left,128,top+7,128,top,h,Fade(ice,.25f));
        float l=top+(left-top)*.34f,r=top+(right-top)*.34f,b=h+(128-h)*.34f;
        tri(l,b,r,b,top,h,ice);
        tri(l,b,top+2,b+9,top+9,b-1,ice);
    };
    Box(x,y,184,144,sky[id]);
    DrawCircleV(point(id==3?143:43,37),17*scaleUI,id==2?ice:Color{255,220,154,255});
    if (id==2) { DrawCircleV(point(50,32),14*scaleUI,sky[id]); }
    tri(0,128,184,128,123,51,Fade(ice,.3f));
    if (id==0) { peak(15,109,37,184); }
    if (id==1) { peak(0,68,62,131); peak(51,126,42,184); }
    if (id==2) { peak(0,50,53,92); peak(92,138,29,184); }
    if (id==3) { peak(0,64,25,122); peak(86,165,76,184); }
    if (id==4) { peak(0,58,65,104); peak(86,146,44,184); peak(35,98,10,161); }
    Color ground=id==1?Color{151,179,95,255}:id==4?Color{186,216,236,255}:dark;
    Box(x,y+125,184,19,ground);
    tri(0,128,184,128,0,id==1?88.f:109.f,ground);
    tri(0,129,184,129,184,id==2?82.f:101.f,ground);
    if (id==0 || id==3)
    {
        for (int j=0;j<6;j++)
        {
            float u=15.f+23*j,h=27.f+(j*19)%37;
            Color tree=id==0?Color{18,58,57,255}:Color{240,158,63,255};
            tri(u-13,133,u+13,133,u,133-h,tree);
            tri(u-10,118,u+10,118,u,119-h,tree);
        }
    }
    if (id==1) { tri(0,139,184,139,184,112,{104,145,74,255}); }
    if (id==2 || id==4)
    {
        for (int j=0;j<15;j++) { DrawCircleV(point(10+(j*37)%162,9+(j*17)%53),1.3f*scaleUI,ice); }
    }
}

// 图标在同一套 32 像素坐标中绘制，背包和快捷栏共用。
static Vector2 UIPos(float x,float y) { return {ox+x*scaleUI,oy+y*scaleUI}; }
static void Tile(float x,float y,float w,float h)
{
    Box(x,y+3,w,h,{4,13,22,66});
    Box(x,y,w,h,{11,26,40,218});
    DrawRectangleRoundedLinesEx(RectUI(x,y,w,h),.12f,6,scaleUI,{192,225,242,62});
}
static void CenterText(float x,float y,const char* text,float size,Color c)
{
    Label(x-MeasureTextEx(uiFont,text,size,1).x*.5f,y,text,size,c);
}
static const char* supplies[]={"能量棒","热饮","生火包","保暖衣","引导仪","头灯"};
static const Color accents[]={gold,{112,212,240,255},{255,125,80,255},teal,{159,176,255,255},{255,224,139,255}};
enum Symbol { BarIcon,DrinkIcon,FireIcon,CoatIcon,PeakIcon,BoltIcon,TempIcon,BagIcon,ClockIcon,SunIcon,CloudIcon,FogIcon,SnowIcon };
// DrawLineEx 使用三角带。改用同尺寸的矩形，保持图标、卡片和文本的四边形批次。
static void StrokeUI(Vector2 start,Vector2 end,float thickness,Color c)
{
    if (start.x==end.x)
    {
        DrawRectangleRec({start.x-thickness*.5f,fminf(start.y,end.y),thickness,fabsf(end.y-start.y)},c);
        return;
    }
    Vector2 delta=end-start;
    DrawRectanglePro({start.x,start.y,Vector2Length(delta),thickness},{0,thickness*.5f},
                     atan2f(delta.y,delta.x)*RAD2DEG,c);
}

static void SymbolUI(int id,float x,float y,float size,Color c)
{
    float s=size/32;
    auto p=[&](float a,float b){ return UIPos(x+a*s,y+b*s); };
    auto line=[&](float a,float b,float u,float v,float width=2.4f)
    {
        // DrawLineEx(p(a,b),p(u,v),width*s*scaleUI,c);
        StrokeUI(p(a,b),p(u,v),width*s*scaleUI,c);
    };
    auto dot=[&](float a,float b,float r,Color fill){ DrawCircleV(p(a,b),r*s*scaleUI,fill); };
    auto rect=[&](float a,float b,float w,float h,Color fill){Box(x+a*s,y+b*s,w*s,h*s,fill);};
    switch (id)
    {
        case BarIcon:
            line(6,26,26,6,13);
            line(3,23,12,32); line(20,0,29,9);
            // DrawLineEx(p(11,21),p(21,11),13*s*scaleUI,ink);
            StrokeUI(p(11,21),p(21,11),13*s*scaleUI,ink);
            line(13,17,19,14); line(14,20,20,17);
            break;
        case DrinkIcon:
            dot(24,18,6,c); dot(24,18,3.6f,ink);
            rect(3,11,19,14,c); rect(6,24,13,3,c);
            rect(6,13,13,2,ink);
            for (int i=0;i<3;i++) { line(7+i*5,8,9+i*5,2,1.7f); }
            break;
        case FireIcon:
            dot(16,19,10,c);
            DrawTriangle(p(6,19),p(25,17),p(14,1),c);
            DrawTriangle(p(16,19),p(26,19),p(26,8),c);
            dot(16,23,5,gold);
            DrawTriangle(p(11,23),p(21,23),p(17,13),gold);
            break;
        case CoatIcon:
            line(9,7,3,24,6); line(23,7,29,24,6);
            rect(8,6,16,23,c); rect(11,3,10,7,c);
            rect(15,6,2,23,ink); rect(9,18,5,2,ink); rect(18,18,5,2,ink);
            break;
        case PeakIcon:
            DrawTriangle(p(1,27),p(26,27),p(14,4),c);
            DrawTriangle(p(15,27),p(32,27),p(23,12),c);
            DrawTriangle(p(9,13),p(19,13),p(14,4),paper);
            break;
        case BoltIcon:
            DrawTriangle(p(4,19),p(17,19),p(21,1),c);
            DrawTriangle(p(11,31),p(28,12),p(15,12),c);
            break;
        case TempIcon:
            dot(16,23,7,c); dot(16,6,4,c); rect(12,6,8,17,c);
            rect(15,6,2,13,ink); dot(16,23,3.5f,ink);
            line(23,7,29,7); line(23,13,27,13);
            break;
        case BagIcon:
            dot(16,8,6,c); dot(16,8,3,ink); rect(6,7,20,22,c);
            rect(2,16,3,11,c); rect(27,16,3,11,c); rect(9,17,14,9,ink);
            line(11,20,21,20,1.6f);
            break;
        case ClockIcon:
            dot(16,16,14,c); dot(16,16,11,ink); line(16,7,16,17); line(16,16,23,20);
            break;
        case SunIcon:
            dot(16,16,7,c);
            for (int j=0;j<8;j++)
            {
                float a=j*PI/4;
                line(16+10*cosf(a),16+10*sinf(a),16+15*cosf(a),16+15*sinf(a));
            }
            break;
        case CloudIcon: case FogIcon: case SnowIcon:
            dot(8,15,6,c); dot(15,11,8,c); dot(24,15,6,c); rect(8,14,16,7,c);
            if (id==FogIcon) { line(1,25,23,25); line(9,30,30,30); }
            if (id==SnowIcon)
            {
                for (int j=0;j<3;j++) { line(9+8*j,24,5+8*j,30); }
            }
            break;
    }
}

/* 停用数量滑杆，改用装入和取出按钮，避免被误认为概率。
// 数量按物品上限分档，超出背包剩余容量的部分不可选。
static void PackSlider(int i,float x,float y,float w)
{
    static int dragging=-1;
    if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT)) { dragging=-1; }
    bool hover=UIHit(RectUI(x-7,y-17,w+14,34));
    if (hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) { dragging=i; }
    int capacity=pack[i]+int((10.001f-Weight(pack))/kg[i]);
    int available=std::min(limit[i],capacity);
    if (dragging==i)
    {
        float t=Clamp((GetMousePosition().x-UIPos(x,y).x)/(w*scaleUI),0,1);
        int next=std::min(available,int(roundf(t*limit[i])));
        if (pack[i]!=next) { uiClick.store(true); }
        pack[i]=next;
    }
    float step=w/limit[i];
    Box(x,y-3,w,6,{44,63,80,255});
    if (available>0) { Box(x,y-3,step*available,6,{90,112,130,255}); }
    if (pack[i]) { Box(x,y-3,step*pack[i],6,accents[i]); }
    for (int k=0;k<=limit[i];k++)
    {
        DrawCircleV(UIPos(x+step*k,y),2*scaleUI,k<=available?paper:muted);
    }
    DrawCircleV(UIPos(x+step*pack[i],y),(hover || dragging==i?10:8)*scaleUI,paper);
    DrawCircleV(UIPos(x+step*pack[i],y),5*scaleUI,accents[i]);
}
*/

// 山峰卡片的分层剪影固定在本地坐标，悬停只移动整张卡片。
static void Postcard(int id,float x,float y,bool banner=false)
{
    const Color sky[]={{38,99,105,255},{54,124,162,255},{27,30,74,255},{108,56,79,255},{27,65,111,255}};
    const Color horizon[]={{241,227,175,255},{252,240,192,255},{233,155,141,255},{255,179,101,255},{202,232,249,255}};
    const Color near[]={{13,51,52,255},{59,99,73,255},{35,31,60,255},{88,44,48,255},{15,39,71,255}};
    // 横幅向两侧延展山脊，保持卡片里的峰形、太阳比例与配色。
    float unit=banner?GetScreenHeight()/184.f:scaleUI;
    auto p=[&](float a,float b){
        if (banner) { return Vector2{GetScreenWidth()*.5f+(a-94)*unit,b*unit}; }
        return UIPos(x+a,y+b);
    };
    Rectangle r=banner?Rectangle{0,0,float(GetScreenWidth()),float(GetScreenHeight())}:RectUI(x,y,188,184);
    DrawRectangleGradientV(int(r.x),int(r.y),int(r.width)+1,int(r.height)+1,sky[id],horizon[id]);
    float sunX=id%2?142.f:44.f;
    for (int j=3;j>=0;j--)
    {
        DrawCircleV(p(sunX,47),(19+6*j)*unit,Fade(id==4?paper:Color{255,236,183,255},j?.085f:1.f));
    }
    if (id==2) { DrawCircleV(p(sunX+8,40),18*unit,ColorLerp(sky[id],horizon[id],.208f)); }
    if (id>=2)
    {
        for (int j=0;j<34;j++)
        {
            DrawCircleV(p(4+(j*73)%179,5+(j*37)%64),(.5f+.36f*(j%3))*(banner?unit*.35f:unit),Fade(paper,.75f));
        }
    }
    const float summits[]={112,79,137,54,100};
    for (int layer=0;layer<4;layer++)
    {
        Color tint=ColorLerp(horizon[id],near[id],.36f+layer*.21f);
        int extra=banner?int(fmaxf(0,r.width/fmaxf(unit,.01f)*.5f-94))+1:0;
        for (int j=-extra;j<188+extra;j++)
        {
            float a=Noise(j*.034f,id*7.f+layer)*14+Noise(j*.14f,layer+3.f)*4;
            float h=95+layer*21+a;
            if (layer==1)
            {
                float d=j-summits[id];
                h=fminf(h,58-7*id+fabsf(d)*(.83f+.087f*id)+a*.69f);
                if (d<0) { tint=ColorLerp(near[id],paper,.43f); }
                else { tint=ColorLerp(near[id],sky[id],.5f); }
                if (id==2) { h=fminf(h,72+fabsf(j-42.f)*1.65f+a); }
            }
            if (layer==3 && id==2) { h-=fabsf(j-94.f)*.58f; }
            // DrawLineEx(p(j+.5f,h),p(j+.5f,184),1.22f*unit,tint);
            StrokeUI(p(j+.5f,h),p(j+.5f,184),1.22f*unit,tint);
            if (layer==1 && h<94-id*4)
            {
                float snow=3+(95-id*4-h)*(.26f+.23f*Noise(j*.18f,id+.3f));
                // DrawLineEx(p(j+.5f,h),p(j+.5f,h+snow),1.25f*unit,j<summits[id]?paper:Color{165,196,221,255});
                StrokeUI(p(j+.5f,h),p(j+.5f,h+snow),1.25f*unit,j<summits[id]?paper:Color{165,196,221,255});
            }
            if (layer==3 && j%7==0 && (id==0 || id==3 || (id==1 && j>117)))
            {
                float size=10+22*fabsf(Hash(j,id));
                DrawTriangle(p(j-3,h+2),p(j+6,h+2),p(j+1,h-size),tint);
            }
        }
    }
    if (banner)
    {
        int top=GetScreenHeight()/2;
        DrawRectangleGradientV(0,top,GetScreenWidth(),GetScreenHeight()-top,{6,17,30,0},{6,17,30,255});
        return;
    }
    // 峰旗是已登顶标识，未完成的路线保留难度刻度。
    Box(x+9,y+9,41,23,{9,24,39,188});
    CenterText(x+29,y+12,TextFormat("0%d",id+1),15,paper);
    for (int k=0;k<5;k++) { Box(x+12+12*k,y+172-2*k,8,5+2*k,k<=id?gold:Fade(paper,.27f)); }
    // 登顶状态与徒步计时分开，使用传送也计入已登顶。
    if (reached[id])
    {
        // DrawLineEx(p(155,165),p(155,130),2*scaleUI,paper);
        StrokeUI(p(155,165),p(155,130),2*scaleUI,paper);
        DrawTriangle(p(155,130),p(155,144),p(176,137),gold);
    }
}

static void DrawGuide()
{
    DrawRectangle(0,0,GetScreenWidth(),GetScreenHeight(),{5,14,22,186});
    Tile(286,83,708,554);
    SymbolUI(PeakIcon,324,117,40,gold);
    Label(381,121,"攀登手册",31,paper);
    // Label(327,184,"从木门出发，跟随方向针穿过林线与雪线，靠近橙色峰旗登顶。",19,muted);
    Label(327,184,"绕过岩壁与断谷，靠近峰旗登顶。夜间降温，注意保暖。",18,muted);
    auto key=[](int i){ return KeyLabel(settings.keys[i]); };
    const char* keys[]={TextFormat("%s %s %s %s / %s",key(0),key(2),key(1),key(3),key(4)),key(5),
        TextFormat("%s   /   %s",key(6),key(7)),TextFormat("%s   /   %s",key(8),key(9)),"E","Esc   /   F11","H   /   Tab"};
    const char* tips[]={"移动与快跑，停步可缓慢恢复体力","原地休息或继续，休息时注意失温","吃能量棒补充体力，喝热饮回温","消耗生火包取暖，穿脱保暖衣","打开背包，选择携带物资或调整快捷键","暂停或继续，切换全屏","隐藏界面，释放或锁定鼠标"};
    for (int j=0;j<7;j++)
    {
        float y=222.f+37*j;
        Box(326,y,151,32,panel);
        CenterText(401,y+6,keys[j],fminf(17,137.f/MeasureTextEx(uiFont,keys[j],17,1).x*17),teal);
        Label(505,y+5,tips[j],18);
    }
    Label(327,486,"F 标记    G 消耗体力传送    V 指示峰顶方位    L 开关头灯（开灯耗电）",17,teal);
    Label(327,516,"坠崖、体力耗尽或体温降至 32°C 将失败。登顶奖励 30 金币。",18,gold);
    if (Button(490,551,300,54,"返回",true) || IsKeyPressed(KEY_ESCAPE)) { guide=false; }
}

/* 原选山面板替换为带路线记录的山景卡片。
static bool DrawMenu(int& choice)
{
    static bool packing=false;
    DrawRectangle(0,0,GetScreenWidth(),GetScreenHeight(),{7,19,31,111});
    Label(70,54,"雪境之巅",53);
    Label(73,119,"S N O W   M O U N T A I N     /     单人攀登",17,paper);
    Label(1084,107,"选择山峰",25);
    for (int i=0;i<5;i++)
    {
        float x=70.f+232*i,y=192;
        bool over=!packing && UIHit(RectUI(x,y,212,344));
        if (over && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) { choice=i; }
        bool selected=choice==i;
        Box(x,y,212,344,selected?Color{28,52,67,255}:over?panel:ink);
        DrawRectangleRoundedLinesEx(RectUI(x,y,212,344),.12f,6,(selected?3.f:1.f)*scaleUI,
            selected?gold:over?paper:Fade(muted,.38f));
        MountainIcon(i,x+14,y+14);
        Label(x+17,y+176,routes[i].name,30,selected?gold:paper);
        Label(x+155,y+183,TextFormat("0%d",i+1),18,muted);
        Label(x+18,y+219,TextFormat("%d m",routes[i].peak),24);
        Label(x+18,y+262,routes[i].note,19,muted);
        Label(x+18,y+302,TextFormat("纵深 %.0f m   峰顶 %.0f C",profiles[i].length,profiles[i].topTemp),15,muted);
    }
    // 打开弹窗的这次点击到此结束，不能同时按下弹窗内的开始按钮。
    if (!packing)
    {
        if (Button(484,587,312,60,"确认选山",true)) { packing=true; }
        return false;
    }
*/
static bool DrawBaseShop(int choice);
static bool DrawMenu(int& choice)
{
    if (packing) { return DrawBaseShop(choice); }
    DrawRectangle(0,0,GetScreenWidth(),GetScreenHeight(),{7,19,31,115});
    int completed=0;
    // for (int t:bestTimes) { if (t>0) { completed++; } }
    for (bool done:reached) { if (done) { completed++; } }
    Label(70,39,"雪境之巅",52);
    Label(74,107,"S N O W   M O U N T A I N    /    单人试玩版",16,paper);
    float badgeX=settings.showFPS && statsDocked?722.f:966.f;
    Tile(badgeX,53,240,60);
    SymbolUI(PeakIcon,badgeX+17,65,32,gold);
    Label(badgeX+65,65,TextFormat("已登顶    %d / 5",completed),18);
    for (int i=0;i<5;i++) { Box(badgeX+67+31*i,94,25,4,reached[i]?gold:muted); }
    if (guide) { DrawGuide(); return false; }
    for (int i=0;i<5;i++)
    {
        float x=70.f+232*i;
        bool over=!packing && UIHit(RectUI(x,154,212,402));
        if (over && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) { choice=i; uiClick.store(true); }
        bool selected=i==choice;
        // 悬停只改变描边，点击选中后才上移。
        // float y=selected?154.f:over?160.f:168.f;
        float y=selected?154.f:168.f;
        Tile(x,y,212,389);
        if (selected || over)
        {
            // 悬停描边向内收，避免外轮廓变大。
            // DrawRectangleRoundedLinesEx(RectUI(x,y,212,389),.12f,8,2*scaleUI,selected?gold:paper);
            Rectangle border=selected?RectUI(x,y,212,389):RectUI(x+2,y+2,208,385);
            DrawRectangleRoundedLinesEx(border,.12f,8,2*scaleUI,selected?gold:paper);
        }
        Postcard(i,x+12,y+12);
        Label(x+17,y+210,routes[i].name,28,selected?gold:paper);
        Label(x+125,y+216,TextFormat("%d m",routes[i].peak),17,paper);
        Label(x+19,y+253,routes[i].note,19,muted);
        Label(x+19,y+285,TextFormat("纵深 %.0f m   峰顶 %.0f°C",profiles[i].length,profiles[i].topTemp),15,paper);
        Box(x+18,y+323,176,1,Fade(muted,.4f));
        SymbolUI(ClockIcon,x+18,y+342,20,reached[i]?teal:muted);
        Label(x+48,y+342,bestTimes[i]?TextFormat("徒步最佳  %02d:%02d",bestTimes[i]/60,bestTimes[i]%60):reached[i]?"已登顶":"尚未登顶",17,reached[i]?teal:muted);
    }
    if (!packing)
    {
        if (Button(70,608,180,52,"攀登手册")) { guide=true; }
        if (Button(265,608,164,52,"游戏设置")) { OpenSettings(); }
        if (Button(469,596,342,67,TextFormat("前往补给站    /    %s",routes[choice].name),true)) { packing=true; }
        if (Button(1040,608,170,52,"退出游戏")) { quitDemo=true; }
        return false;
    }
#if 0
    // 保留旧配装弹窗作对照。现在由独立的基地商店处理购买、售出和携带。
    if (IsKeyPressed(KEY_ESCAPE)) { packing=false; return false; }
    DrawRectangle(0,0,GetScreenWidth(),GetScreenHeight(),{4,12,22,181});
    // 物资区沿用原有行距，整体移至屏幕中央。
    // 扩大配装弹窗，为独立计费的引导仪留出一行。
    oy-=58*scaleUI;
    Box(340,77,600,679,ink);
    const char* forecasts[]={"自动","晴天","阴天","大雾","暴风雪"};
    Label(369,105,"天气",21,gold);
    for (int j=0;j<5;j++)
    {
        if (Button(438+95.f*j,94,89,44,forecasts[j],departureWeather==j-1)) { departureWeather=j-1; }
    }
    // 在原分隔线位置显示天气影响，顺序与上方按钮一致。
    const char* effects[]={
        "天气随时间和海拔变化，越过雪线后风雪渐强，体温下降更快。",
        "风小，视野清晰，行进更省体力。高海拔处仍会失温。",
        "气温比晴天低，行进稍慢，停下休息时体温下降更快。",
        "能见度低，远处路旗难以看清，行进变慢，体力消耗增加。",
        "强风吹雪遮挡视线，体力消耗大，失温快，露天休息恢复更慢。"
    };
    Label(369,146,effects[departureWeather+1],17,muted);
    Box(369,171,542,1,Fade(muted,.35f));
    Label(368,181,"携带物资",27,gold);
    Label(511,187,"09:00 出发",17,muted);
    Label(680,185,TextFormat("%s    %d m",routes[choice].name,routes[choice].peak),21);
    // Label(369,224,"负重越大，行进越慢，体力消耗越多。",17,muted);
    Label(369,222,"每次装入或取出一件。负重越大，步速越慢，体力消耗越多。",17,muted);
    /* 由玩家根据山峰和天气自行配装，停用推荐按钮及预设。
    if (Button(758,207,154,41,"推荐配装"))
    {
        // 高峰优先安排保暖与火源，所有组合都保留在原有负重上限内。
        const int sets[][4]={{2,1,1,0},{3,1,1,0},{3,2,1,1},{3,2,2,1},{4,3,2,1}};
        for (int i=0;i<4;i++) { pack[i]=sets[choice][i]; }
    }
    */
    const char* names[]={"能量棒","热饮","生火包","保暖衣"};
    const char* hints[]={"体力 +32","体温 +1.4 C","取暖 24 秒","降温减缓 38%"};
    const char* units[]={"根","瓶","包","件"};
    for (int i=0;i<4;i++)
    {
        float y=264.f+56*i;
        /* 原数量按钮布局保留作对照，现加入拖动选量。
        Label(369,y+8,names[i],22);
        Label(471,y+10,hints[i],17,muted);
        Label(613,y+10,TextFormat("%.2f kg",kg[i]),17,muted);
        if (Button(725,y,48,41,"-",false,pack[i]>0)) { pack[i]--; }
        Label(803,y+8,TextFormat("%d",pack[i]),23);
        if (Button(850,y,48,41,"+",false,pack[i]<limit[i] && Weight(pack)+kg[i]<=10.001f)) { pack[i]++; }
        */
        Tile(364,y-4,552,54);
        SymbolUI(i,375,y+4,32,accents[i]);
        Label(415,y,names[i],18,paper);
        Label(415,y+24,hints[i],14,muted);
        /* 原加减按钮和滑杆改为直接操作背包。
        Label(515,y+11,TextFormat("%.2f kg",kg[i]),15,muted);
        if (Button(594,y+2,36,36,"-",false,pack[i]>0)) { pack[i]--; }
        if (Button(807,y+2,36,36,"+",false,pack[i]<limit[i] && Weight(pack)+kg[i]<=10.001f)) { pack[i]++; }
        PackSlider(i,650,y+20,137);
        CenterText(877,y+8,TextFormat("%d",pack[i]),22,accents[i]);
        */
        Label(518,y+11,TextFormat("%.2f kg/%s",kg[i],units[i]),16,muted);
        if (Button(610,y+3,70,38,"取出",false,pack[i]>0)) { pack[i]--; }
        // 分别提示单种物资上限和背包总重限制。
        bool full=pack[i]>=limit[i];
        bool heavy=Weight(pack)+kg[i]>10.001f;
        if (Button(812,y+3,94,38,full?"已满":heavy?"超重":"装入",true,!full && !heavy)) { pack[i]++; }
        CenterText(746,y,pack[i]?TextFormat("已带 %d %s",pack[i],units[i]):"未携带",20,pack[i]?accents[i]:muted);
        CenterText(746,y+24,TextFormat("最多 %d %s",limit[i],units[i]),15,muted);
    }
    /* 原单件引导仪行改为共用金币余额的两件装备。
    Tile(364,504,552,54);
    SymbolUI(PeakIcon,375,514,32,gold);
    Label(415,508,TextFormat("引导仪   %.2f kg   /   每局 %d 金币",kg[4],guidePrice),18,gold);
    Label(415,531,"按 V 指示峰顶方位，不判断路线安全",15,muted);
    CenterText(750,520,TextFormat("余额 %d",coins),17,teal);
    bool heavy=Weight(pack)+kg[4]>10.001f;
    if (Button(812,512,94,38,pack[4]?"取出":coins<guidePrice?"余额不足":heavy?"超重":"装入",
        !pack[4],pack[4] || (coins>=guidePrice && !heavy))) { pack[4]=1-pack[4]; }
    oy+=56*scaleUI;
    */
    for (int i=4;i<=5;i++)
    {
        float y=484.f+58*(i-4);
        int price=i==4?guidePrice:lampPrice;
        Tile(364,y,552,54);
        if (i==4) { SymbolUI(PeakIcon,375,y+10,32,gold); }
        else
        {
            Box(375,y+21,28,12,gold);
            DrawCircleV(UIPos(389,y+27),11*scaleUI,gold);
            DrawCircleV(UIPos(389,y+27),8*scaleUI,ink);
            DrawCircleV(UIPos(389,y+27),5*scaleUI,paper);
        }
        Label(415,y+4,TextFormat("%s   %.2f kg   /   每局 %d 金币",i==4?"引导仪":"头灯",kg[i],price),18,gold);
        Label(415,y+27,i==4?"按 V 指示峰顶方位，不判断路线安全":
            TextFormat("按 L 开关，满电照明 %d 分钟",lampSeconds/60),15,muted);
        CenterText(747,y+16,pack[i]?"已携带":TextFormat("可用 %d",coins-GearCost()),17,teal);
        bool rich=coins>=GearCost()+price,room=Weight(pack)+kg[i]<=10.001f;
        if (Button(812,y+8,94,38,pack[i]?"取出":!rich?"余额不足":!room?"超重":"装入",
            !pack[i],pack[i] || (rich && room))) { pack[i]=1-pack[i]; }
    }
    oy+=94*scaleUI;
    Label(369,516,TextFormat("背包   %.2f / 10 kg",Weight(pack)),20,teal);
    Label(622,516,TextFormat("步速 -%.0f%%     体力消耗 +%.0f%%",
        Weight(pack)*loadSlow*100,Weight(pack)*loadCost*100),18,muted);
    Meter(370,550,537,Weight(pack)/10,teal);
    if (Button(368,580,172,55,"返回选山")) { packing=false; }
    // bool start=Button(555,580,355,55,pack[4]?TextFormat("开始攀登   -%d 金币",guidePrice):"开始攀登",true);
    bool start=Button(555,580,355,55,GearCost()?TextFormat("开始攀登   -%d 金币",GearCost()):"开始攀登",true);
    oy-=36*scaleUI;
    if (start)
    {
        packing=false;
        return true;
    }
    return false;
#endif
    return false;
}

// 商品货架和背包共用图标。指南针、头灯与山峰和天气图标分开绘制。
static void ShopIcon(int i,float x,float y,float size,Color c)
{
    if (i<4) { SymbolUI(i,x,y,size,c); return; }
    auto p=[&](float a,float b){ return UIPos(x+a*size,y+b*size); };
    float r=scaleUI*size;
    if (i==4)
    {
        DrawCircleV(p(.5f,.5f),r*.46f,c);
        DrawCircleV(p(.5f,.5f),r*.395f,ink);
        DrawTriangle(p(.71f,.17f),p(.39f,.44f),p(.61f,.56f),paper);
        DrawTriangle(p(.29f,.83f),p(.61f,.56f),p(.39f,.44f),c);
        DrawCircleV(p(.5f,.5f),r*.06f,gold);
    }
    else
    {
        Box(x,y+size*.35f,size,size*.34f,c);
        DrawCircleV(p(.5f,.51f),r*.36f,c);
        DrawCircleV(p(.5f,.51f),r*.287f,ink);
        DrawCircleV(p(.5f,.51f),r*.196f,paper);
        DrawCircleV(p(.45f,.45f),r*.075f,WHITE);
    }
}

static void GoldCoin(float x,float y,float r)
{
    DrawCircleV(UIPos(x,y),r*scaleUI,gold);
    DrawCircleV(UIPos(x,y),r*.74f*scaleUI,{183,111,32,255});
    DrawCircleV(UIPos(x,y),r*.54f*scaleUI,gold);
}

static int bagItem=-1,bagKey=0;
static bool bagBinding=false;
static const char* bagNote="";
static bool DrawBackpack(bool shop=false);

static bool DrawBaseShop(int choice)
{
    static int selected=0,quantity=1;
    // 背包叠加在商店上方，屏蔽下层按钮的悬停和点击。
    // static bool selling=false;
    static bool bagOpen=false;
    auto shopButton=[](float x,float y,float w,float h,const char* title,bool accent=false,bool enabled=true)
    {
        return Button(x,y,w,h,title,accent,enabled,!bagOpen);
    };
    static char receipt[160]={};
    const char* units[]={"根","瓶","包","件","台","盏"};
    const char* benefits[]={"补充 32 点体力","体温回升 1.4°C","生火取暖 24 秒","减缓 38% 失温","V  查看峰顶方位","L  照亮前方山路"};
    const char* tips[]={"体力不足时食用，体力已满时不消耗。","低温时饮用，每瓶可用一次。","点燃后留在火堆附近，休息时也能取暖。",
        "穿上后持续保暖，可重复穿戴。","仅指示方位，遇到断崖请绕行。","每次出发充满电，可连续照明 3 分钟。"};
    DrawRectangle(0,0,GetScreenWidth(),GetScreenHeight(),{6,17,29,213});
    // Esc 优先关闭最上层弹窗。
    if (shopButton(55,31,132,44,"返回选山") || (!bagOpen && IsKeyPressed(KEY_ESCAPE)))
    {
        // packing=false; quantity=1; receipt[0]=0;
        packing=false; quantity=1; receipt[0]=0;
        return false;
    }
    Label(215,22,"基地补给站",39,paper);
    Label(219,67,"B A S E   C A M P    /    S U P P L Y",13,gold);
    // 山名作为主标题，海拔和时间单独排在下方。
    // SymbolUI(PeakIcon,639,35,32,paper);
    // Label(682,39,TextFormat("%s   %d m    /    09:00 出发",routes[choice].name,routes[choice].peak),21);
    // 山峰信息整体对齐 1280 宽设计画布的中心。
    Box(490,8,300,85,ink);
    float titleX=640-(56+MeasureTextEx(uiFont,routes[choice].name,50,1).x)*.5f;
    SymbolUI(PeakIcon,titleX,16,44,paper);
    Label(titleX+56,12,routes[choice].name,50,paper);
    CenterText(640,64,TextFormat("%d m    /    09:00 出发",routes[choice].peak),21,muted);
    bool docked=settings.showFPS && statsDocked;
    float walletX=docked?800.f:1030.f;
    Box(walletX,27,193,54,ink);
    GoldCoin(walletX+31,54,14);
    CenterText(walletX+114,38,TextFormat("%d 金币",coins),25,gold);

    Box(55,101,1168,67,{21,43,59,245});
    // if (!selling)
    {
        Label(76,122,"天气",20,muted);
        const char* forecasts[]={"自动","晴天","阴天","大雾","暴风雪"};
        for (int j=0;j<5;j++)
        {
            if (shopButton(140+j*94.f,113,86,42,forecasts[j],departureWeather==j-1)) { departureWeather=j-1; }
        }
        const char* effects[]={
            "天气随时间和海拔变化，越过雪线后风雪渐强，体温下降更快。",
            "风小，视野清晰，行进更省体力。高海拔处仍会失温。",
            "气温比晴天低，行进稍慢，停下休息时体温下降更快。",
            "能见度低，远处路旗难以看清，行进变慢，体力消耗增加。",
            "强风吹雪遮挡视线，体力消耗大，失温快，露天休息恢复更慢。"
        };
        const char* effect=effects[departureWeather+1];
        float size=docked?fminf(17,17*346/MeasureTextEx(uiFont,effect,17,1).x):17;
        Label(626,124,effect,size,muted);
    }
    // else
    // {
    // float weight=Weight(pack);
    // SymbolUI(BagIcon,76,117,32,teal);
    // Label(122,120,TextFormat("负重  %.2f / 10 kg",weight),21,weight>10.001f?gold:teal);
    // Meter(335,132,231,weight/10,teal);
    // Label(600,123,TextFormat("步速 -%.0f%%    体力消耗 +%.0f%%",weight*loadSlow*100,weight*loadCost*100),18,muted);
    // Label(953,123,"售出可收回一半金币",18,gold);
    // }

    Label(57,184,"补给货架",24,paper);
    Label(190,189,"选择商品查看详情",16,muted);
    // // 背包只排列已拥有的物品，售罄后自动切换到剩余物品。
    // int slot=0;
    for (int i=0;i<6;i++)
    {
    // if (selling && !pack[i]) { continue; }
    // if (selling && !pack[selected]) { selected=i; quantity=1; }
        float x=55+235.f*(i%3),y=222+179.f*(i/3);
    // slot++;
        Color tint=accents[i];
        Rectangle card=RectUI(x,y,222,167);
        bool hover=!bagOpen && UIHit(card);
        if (hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        {
            selected=i; quantity=1; receipt[0]=0; uiClick.store(true);
        }
        Box(x,y,222,167,ColorLerp({14,32,49,255},tint,selected==i?.16f:.06f));
        DrawRectangleRoundedLinesEx(card,.12f,8,(selected==i?2:1)*scaleUI,selected==i?gold:hover?paper:Fade(tint,.23f));
        DrawCircleV(UIPos(x+111,y+47),39*scaleUI,Fade(tint,.09f));
        ShopIcon(i,x+83,y+19,56,tint);
        Label(x+13,y+10,i<3?"消耗品":"装备",15,muted);
        // if (pack[i]) { Label(x+162,y+10,"已携带",15,teal); }
    // if (selling && pack[i]>limit[i]) { Label(x+162,y+10,"超限",15,gold); }
        CenterText(x+111,y+88,supplies[i],23,paper);
        Box(x+14,y+123,194,1,Fade(tint,.24f));
        GoldCoin(x+25,y+144,9);
        Label(x+42,y+132,TextFormat("%d",price[i]),20,gold);
        // 商店只展示单件重量，具体持有量在背包内显示。
        Label(x+117,y+134,TextFormat("%.2f kg",kg[i]),16,muted);
    }

    // if (selling && !slot)
    // {
    // CenterText(640,318,"背包空空，去补给站挑选物资吧",26,paper);
    // if (receipt[0]) { CenterText(640,373,receipt,19,teal); }
    // if (Button(478,610,324,62,"返回商店",true)) { selling=false; receipt[0]=0; }
    // return false;
    // }
    int i=selected;
    Box(772,184,451,384,{12,29,44,250});
    ShopIcon(i,795,205,56,accents[i]);
    Label(871,200,supplies[i],29,paper);
    // 原名称旁的数量移到说明行右侧，明确标示背包持有量。
    // float countX=871+MeasureTextEx(uiFont,supplies[i],29,1).x+14;
    // Label(countX,204,TextFormat("x%d",pack[i]),23,teal);
    Label(872,238,benefits[i],18,accents[i]);
    Label(1109,209,TextFormat("%.2f kg",kg[i]),18,muted);
    const char* ownedText=TextFormat("已拥有 x%d",pack[i]);
    float countX=1192-MeasureTextEx(uiFont,ownedText,21,1).x;
    float tipSize=fminf(17,17*(countX-808)/MeasureTextEx(uiFont,tips[i],17,1).x);
    Label(796,272,tips[i],tipSize,muted);
    Label(countX,270,ownedText,21,paper);
    Box(796,304,403,1,Fade(muted,.3f));
#if 0
    // 旧商店的仓库、售出切换和底部物资栏已停用。
    if (Button(796,318,195,41,"购买",!selling)) { selling=false; quantity=1; receipt[0]=0; }
    if (Button(1003,318,196,41,"售出",selling)) { selling=true; quantity=1; receipt[0]=0; }
    int unit=selling?price[i]/2:price[i];
    int space=(i<3?99:1)-owned[i];
    int maxQty=selling?owned[i]:std::min(space,coins/unit);
    quantity=std::clamp(quantity,1,std::max(1,maxQty));
    if (Button(796,375,42,40,"-",false,quantity>1)) { quantity--; receipt[0]=0; }
    if (Button(947,375,42,40,"+",false,quantity<maxQty)) { quantity++; receipt[0]=0; }
    CenterText(892,383,TextFormat("%d %s",quantity,units[i]),21,paper);
    int total=unit*quantity;
    const char* action=selling?"确认售出":"确认购买";
    if (maxQty==0) { action=selling?"暂无可售":space==0?(i<3?"库存已满":"已拥有"):"金币不足"; }
    if (Button(1003,375,196,40,maxQty?TextFormat("%s  %s%d",action,selling?"+":"-",total):action,true,maxQty>0))
    {
        // 先卖仓库余量，售出已携带物品时同步减少背包数量。
        int prev=pack[i],change=selling?-quantity:quantity;
        coins-=change*unit;
        owned[i]+=change;
        pack[i]=std::min(pack[i],owned[i]);
        if (SaveProgress())
        {
            std::snprintf(receipt,sizeof(receipt),"%s %s x%d    金币 %s%d",selling?"已售出":"已购入",supplies[i],quantity,selling?"+":"-",total);
        }
        else
        {
            coins+=change*unit; owned[i]-=change; pack[i]=prev;
            std::snprintf(receipt,sizeof(receipt),"存档失败，交易已取消");
        }
        quantity=1;
    }
    int fromPack=quantity-(owned[i]-pack[i]);
    const char* note=selling?"按原价的一半回收，优先售出仓库物资。":"购入后存入基地仓库，出发前可选择携带。";
    if (selling && maxQty && fromPack>0) { note=TextFormat("本次将售出背包中的 %d %s%s",fromPack,units[i],supplies[i]); }
    Label(796,427,note,16,selling && fromPack>0 && maxQty?gold:muted);
    Box(796,460,403,1,Fade(muted,.3f));
    Label(796,474,TextFormat("仓库 %d %s     已携带 %d / %d %s",owned[i]-pack[i],units[i],pack[i],limit[i],units[i]),18,paper);
    bool full=pack[i]>=limit[i],heavy=Weight(pack)+kg[i]>10.001f;
    int change=0;
    if (Button(796,508,195,42,"放回仓库",false,pack[i]>0)) { change=-1; }
    const char* take=full?"已达上限":owned[i]==pack[i]?"仓库无货":heavy?"背包超重":TextFormat("携带 1 %s",units[i]);
    if (Button(1003,508,196,42,take,false,!full && !heavy && owned[i]>pack[i])) { change=1; }
    if (change)
    {
        pack[i]+=change;
        if (!SaveProgress()) { pack[i]-=change; std::snprintf(receipt,sizeof(receipt),"背包保存失败"); }
        else { std::snprintf(receipt,sizeof(receipt),"%s %s x1",change>0?"已携带":"已放回",supplies[i]); }
    }
    if (receipt[0]) { Label(405,188,receipt,17,teal); }
    // 出发栏只统计背包实际重量，不包含仓库。
    Box(55,587,1168,109,{10,25,40,249});
    SymbolUI(BagIcon,76,603,26,teal);
    Label(111,606,"出发背包",20,paper);
    float load=Weight(pack);
    Label(220,606,TextFormat("%.2f / 10 kg",load),19,teal);
    Meter(79,639,272,load/10,teal);
    Label(79,657,TextFormat("步速 -%.0f%%    体力消耗 +%.0f%%",load*loadSlow*100,load*loadCost*100),16,muted);
    for (int k=0;k<6;k++)
    {
        float x=383+k*92.f;
        // 点击背包内的物品可以直接查看详情、放回仓库。
        bool hover=UIHit(RectUI(x,605,82,72));
        Box(x,605,82,72,hover?Color{47,75,94,255}:panel);
        if (hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        {
            selected=k; quantity=1; receipt[0]=0; uiClick.store(true);
        }
        ShopIcon(k,x+23,611,36,pack[k]?accents[k]:Fade(muted,.32f));
        CenterText(x+41,652,TextFormat("x%d",pack[k]),16,pack[k]?paper:muted);
    }
    if (Button(959,608,239,65,load>0?"开始攀登":"空背包出发",true))
    {
        packing=false; quantity=1; selling=false; receipt[0]=0;
        return true;
    }
#endif
    // 商店只负责购买，售出放在背包的物品弹窗中。
    int unit=price[i];
    int room=int(floorf((10.001f-Weight(pack))/kg[i]));
    int available=std::min(limit[i]-pack[i],room);
    int maxQty=std::max(0,std::min(available,coins/unit));
    quantity=std::clamp(quantity,1,std::max(1,maxQty));
    Label(796,326,"购买数量",20,paper);
    if (shopButton(972,317,46,43,"-",false,quantity>1)) { quantity--; receipt[0]=0; }
    if (shopButton(1153,317,46,43,"+",false,quantity<maxQty)) { quantity++; receipt[0]=0; }
    CenterText(1085,327,TextFormat("%d %s",quantity,units[i]),22,paper);
    int total=quantity*unit;
    Label(796,383,"合计花费",20,muted);
    GoldCoin(1095,395,10);
    CenterText(1150,381,TextFormat("%d",total),24,gold);
    Label(796,428,"购买后负重",18,muted);
    float after=Weight(pack)+quantity*kg[i];
    CenterText(1112,426,TextFormat("%.2f / 10 kg",fmaxf(0,after)),20,after>10.001f?gold:teal);
    const char* action="确认购买";
    if (!maxQty)
    {
        action=pack[i]>=limit[i]?(i<3?"已达携带上限":"已拥有该装备"):room<1?"背包空间不足":"金币不足";
    }
    if (shopButton(796,483,403,60,action,true,maxQty>0))
    {
        int change=quantity;
        coins-=change*unit;
        pack[i]+=change;
        if (SaveProgress())
        {
            std::snprintf(receipt,sizeof(receipt),"%s %s x%d    金币 %s%d","已购入",supplies[i],quantity,"-",total);
        }
        else
        {
            coins+=change*unit; pack[i]-=change;
            std::snprintf(receipt,sizeof(receipt),"存档失败，交易已取消");
        }
        quantity=1;
    }
    if (receipt[0]) { Label(395,188,receipt,17,teal); }
    // if (selling)
    // {
    // if (Button(478,610,324,62,"返回商店",true)) { selling=false; quantity=1; receipt[0]=0; }
    // return false;
    // }

    // 左下角保留负重摘要，整块均可点击，底部中央只放出发按钮。
    float load=Weight(pack);
    bool overweight=load>10.001f;
    for (int n=0;n<6;n++) { if (pack[n]>limit[n]) { overweight=true; } }
    bool hover=!bagOpen && UIHit(RectUI(55,587,310,109));
    Box(55,587,310,109,hover?Color{32,63,79,255}:ink);
    DrawRectangleRoundedLinesEx(RectUI(55,587,310,109),.12f,8,scaleUI,hover?teal:Fade(teal,.45f));
    SymbolUI(BagIcon,76,603,26,teal);
    Label(111,606,"打开背包",20,paper);
    Label(220,606,TextFormat("%.2f / 10 kg",load),19,overweight?gold:teal);
    Meter(79,639,260,load/10,overweight?gold:teal);
    Label(79,657,overweight?"物资超限，请打开背包售出":TextFormat("步速 -%.0f%%    体力消耗 +%.0f%%",load*loadSlow*100,load*loadCost*100),16,overweight?gold:muted);
    if (hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
    {
        // selling=true; quantity=1; receipt[0]=0; uiClick.store(true);
        bagOpen=true; bagItem=-1; bagNote=""; receipt[0]=0; uiClick.store(true);
        return false;
    }
    if (shopButton(469,607,342,67,"开始攀登",true,!overweight))
    {
        packing=false; quantity=1; receipt[0]=0;
        return true;
    }
    if (bagOpen && DrawBackpack(true)) { bagOpen=false; }
    return false;
}


// 最新标记排在前面，列表和实际传送共用同一体力公式。
static int DrawMarkers(float x,float z)
{
    DrawRectangle(0,0,GetScreenWidth(),GetScreenHeight(),{4,13,23,160});
    Tile(233,91,814,538);
    auto& list=marks[mountain];
    int count=int(list.size());
    int pages=std::max(1,(count+4)/5);
    markPage=std::min(markPage,pages-1);
    Label(266,118,TextFormat("%s   /   我的标记",routes[mountain].name),28,paper);
    Label(835,124,TextFormat("当前体力  %.1f",run.energy),20,teal);
    Label(266,163,"传送消耗取决于距离、海拔、高差和负重。使用后本局不计徒步纪录。",18,muted);
    if (!count) { CenterText(640,346,"还没有标记。攀登时按 F 保存当前位置。",22,muted); }
    for (int j=0;j<5;j++)
    {
        int i=count-1-markPage*5-j;
        if (i<0) { break; }
        Marker p=list[i];
        float y=205.f+66*j,dist=hypotf(x-p.x,z-p.z);
        float cost=TravelCost(x,z,p);
        Box(264,y,752,58,panel);
        Label(280,y+6,TextFormat("标记 %02d    海拔 %.0f m    相距 %.0f m",i+1,AltitudeAt(p.x,p.z)*routes[mountain].peak,dist),19,paper);
        Label(280,y+31,TextFormat("位置   X %.1f    Z %.1f",p.x,p.z),16,muted);
        Label(644,y+17,TextFormat("体力 -%.0f",cost),19,gold);
        bool enough=run.energy>cost;
        if (Button(765,y+8,126,42,dist<.1f?"已到达":enough?"传送":"体力不足",true,enough && dist>=.1f)) { return i; }
        if (Button(906,y+8,96,42,"删除"))
        {
            list.erase(list.begin()+i);
            if (!SaveProgress()) { list.insert(list.begin()+i,p); NotifyClimb("保存失败"); return -2; }
            break;
        }
    }
    if (Button(265,554,110,44,"上一页",false,markPage>0)) { markPage--; }
    CenterText(446,565,TextFormat("%d / %d",markPage+1,pages),19,paper);
    if (Button(517,554,110,44,"下一页",false,markPage+1<pages)) { markPage++; }
    if (Button(817,554,198,44,"继续攀登") || IsKeyPressed(KEY_ESCAPE)) { return -2; }
    return -1;
}

static bool DrawBackpack(bool shop)
{
    static int sellCount=1;
    static char saleNote[128]={};
    const int* items=shop?pack:run.items;
    DrawRectangle(0,0,GetScreenWidth(),GetScreenHeight(),{4,13,23,158});
    Tile(254,158,772,404);
    SymbolUI(BagIcon,290,192,34,gold);
    Label(336,193,"登山背包",28);
    if (shop)
    {
        GoldCoin(589,210,10);
        Label(609,199,TextFormat("%d 金币",coins),19,gold);
    }
    Label(770,200,TextFormat("负重   %.2f / 10 kg",Weight(items)),19,teal);
    Meter(292,246,694,Weight(items)/10,teal);
    bool modal=bagItem>=0;
    // 商店用六个格子显示全部装备，攀登时保留原四个快捷物资格。
    float step=shop?117.f:177.f;
    for (int i=0;i<(shop?6:4);i++)
    {
        float x=292+i*step,w=shop?109.f:163.f,cx=x+w*.5f;
        Rectangle cell=RectUI(x,275,w,166);
        bool hover=!modal && items[i]>0 && UIHit(cell);
        Color tint=items[i]?accents[i]:muted;
        Box(x,275,w,166,hover?Color{52,78,99,255}:panel);
        if (hover) { DrawRectangleRoundedLinesEx(cell,.12f,6,2*scaleUI,tint); }
        if (shop)
        {
            ShopIcon(i,cx-22,299,44,items[i]?tint:Fade(muted,.35f));
            CenterText(cx,354,supplies[i],19,items[i]?paper:muted);
            CenterText(cx,392,items[i]?TextFormat("x%d",items[i]):"未持有",18,items[i]>limit[i]?gold:tint);
        }
        else
        {
            SymbolUI(i,x+55,295,52,tint);
            CenterText(x+81,355,TextFormat("%s  x%d",supplies[i],run.items[i]),20,paper);
            const char* state=!run.items[i]?"无物资":run.equipped[i]?TextFormat("快捷键   %s",KeyLabel(settings.keys[i+6])):"背包内";
            CenterText(x+81,399,state,17,tint);
        }
        if (hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        {
            bagItem=i;
            sellCount=1;
            bagNote="";
            uiClick.store(true);
        }
    }
    if (!shop && run.items[4]) { Label(293,452,run.guiding?"V  引导仪已开启   0.80 kg":"V  引导仪已携带   0.80 kg",17,gold); }
    if (!shop && run.items[5])
    {
        int left=int(ceilf(run.battery));
        Label(601,452,TextFormat("L  头灯   %.2f kg    剩余 %02d:%02d",kg[5],left/60,left%60),17,gold);
    }
    const char* tip=shop?"点击物品选择售出数量，按原价的一半回收。":"点击物品调整快捷栏，放回背包不改变负重。";
    Label(293,489,bagNote[0]?bagNote:tip,17,muted);
    if (!modal)
    {
        return Button(792,475,194,51,shop?"关闭背包":"关闭背包   E",true) || IsKeyPressed(KEY_ESCAPE);
    }

    DrawRectangle(0,0,GetScreenWidth(),GetScreenHeight(),{4,13,23,176});
    Tile(401,210,478,300);
    int i=bagItem;
    ShopIcon(i,437,242,41,accents[i]);
    Label(495,248,supplies[i],25);
    // 只有基地允许售出，取消或保存失败时不改变持有量。
    if (shop)
    {
        int unit=price[i]/2;
        Label(673,248,TextFormat("持有 %d 件",pack[i]),19,muted);
        if (Button(792,232,55,42,"X") || IsKeyPressed(KEY_ESCAPE)) { bagItem=-1; return false; }
        Label(438,306,"售出数量",21,paper);
        if (Button(577,297,44,43,"-",false,sellCount>1)) { sellCount--; }
        if (Button(705,297,44,43,"+",false,sellCount<pack[i])) { sellCount++; }
        if (Button(761,297,82,43,"全部",false,sellCount<pack[i])) { sellCount=pack[i]; }
        CenterText(663,307,TextFormat("%d",sellCount),21,paper);
        int total=unit*sellCount;
        Label(438,363,TextFormat("单价 %d 金币",unit),19,muted);
        CenterText(737,360,TextFormat("收回 %d 金币",total),22,gold);
        if (Button(435,420,192,54,"取消")) { bagItem=-1; }
        if (Button(647,420,196,54,"确认售出",true))
        {
            pack[i]-=sellCount;
            coins+=total;
            if (SaveProgress())
            {
                std::snprintf(saleNote,sizeof(saleNote),"已售出 %s x%d    金币 +%d",supplies[i],sellCount,total);
                bagNote=saleNote;
            }
            else
            {
                pack[i]+=sellCount;
                coins-=total;
                bagNote="存档失败，交易已取消";
            }
            bagItem=-1;
        }
        return false;
    }
    if (!bagBinding)
    {
        if (Button(792,232,55,42,"X") || IsKeyPressed(KEY_ESCAPE)) { bagItem=-1; return false; }
        const char* effects[]={"恢复 32 点体力","体温回升 1.4°C","生火取暖 24 秒","穿上后降温减缓 38%"};
        Label(438,308,effects[i],19,muted);
        Label(438,352,run.equipped[i]?TextFormat("当前快捷键   %s",KeyLabel(settings.keys[i+6])):"当前在背包内",19,teal);
        if (Button(435,420,192,54,"携带",true))
        {
            bagBinding=true;
            bagKey=settings.keys[i+6];
            bagNote="";
        }
        if (Button(647,420,196,54,"放回背包",false,run.equipped[i]))
        {
            run.equipped[i]=false;
            if (i==3) { run.coatOn=false; }
            bagItem=-1;
        }
        return false;
    }

    // 只在确认时更新按键。物资之间允许互换，移动和休息键不能被覆盖。
    int k=GetKeyPressed();
    if (IsKeyPressed(KEY_ESCAPE) || Button(435,420,192,54,"取消"))
    {
        bagBinding=false;
        bagNote="";
        return false;
    }
    if (k)
    {
        if (!CanBind(k)) { bagNote="此键已保留或不可用，请换一个键。"; }
        else if (std::find(settings.keys,settings.keys+6,k)!=settings.keys+6)
        {
            bagNote="按键已用于移动或休息，请换一个键。";
        }
        else { bagKey=k; bagNote=""; }
    }
    int other=-1;
    for (int j=0;j<4;j++)
    {
        if (i!=j && settings.keys[6+j]==bagKey) { other=j; }
    }
    Label(438,306,"按下新的快捷键，或直接确认",19,paper);
    Box(734,289,106,51,panel);
    CenterText(787,301,KeyLabel(bagKey),23,gold);
    Label(438,358,bagNote[0]?bagNote:other<0?"支持数字、字母、空格及左侧修饰键":
        TextFormat("确认后将与%s互换快捷键",supplies[other]),17,muted);
    if (Button(647,420,196,54,"确认携带",true,!bagNote[0]))
    {
        if (other>=0) { settings.keys[6+other]=settings.keys[6+i]; }
        settings.keys[6+i]=bagKey;
        run.equipped[i]=true;
        if (i==3) { run.coatOn=true; }
        bagNote=SaveSettings()?"已携带，快捷键已保存":"已携带，快捷键仅本次有效";
        bagItem=-1;
        bagBinding=false;
    }
    return false;
}

// 世界 -Z 为北，+X 为东。罗盘只显示当前朝向和剩余高度。
static void DrawCompass(float top,Vector3 forward)
{
    const char* dirs[]={"N","NE","E","SE","S","SW","W","NW"};
    float heading=atan2f(forward.x,-forward.z)*RAD2DEG;
    if (heading<0) { heading+=360; }
    // 去掉整条背景，单独给文字描边，白雪和天空前仍可辨认。
    // Box(383,top,514,46,{7,20,33,142});
    auto compassText=[](float x,float y,const char* text,float size,Color tint,bool blackOutline=false)
    {
        Color outline=blackOutline?BLACK:Fade(ink,tint.a/300.f);
        /* 描边和正文共用一次宽度测量。
        CenterText(x-1,y,text,size,outline);
        CenterText(x+1,y,text,size,outline);
        CenterText(x,y-1,text,size,outline);
        CenterText(x,y+1,text,size,outline);
        CenterText(x,y,text,size,tint);
        */
        float left=x-MeasureTextEx(uiFont,text,size,1).x*.5f;
        Label(left-1,y,text,size,outline);
        Label(left+1,y,text,size,outline);
        Label(left,y-1,text,size,outline);
        Label(left,y+1,text,size,outline);
        Label(left,y,text,size,tint);
    };
    int mid=int(heading/5);
    for (int i=mid-13;i<=mid+13;i++)
    {
        float offset=(i*5-heading)*4;
        if (fabsf(offset)>244) { continue; }
        float px=640+offset;
        int angle=(i*5+360)%360;
        bool major=angle%45==0;
        Color tint=Fade(paper,1-Smooth(214,245,fabsf(offset)));
        Box(px-2,top+3,major?4.f:3.f,major?13.f:angle%15==0?10.f:7.f,Fade(ink,tint.a/420.f));
        Box(px-1,top+4,major?2.f:1.f,major?11.f:angle%15==0?8.f:5.f,tint);
        if (angle%15==0)
        {
            compassText(px,top+18,major?dirs[angle/45]:TextFormat("%d",angle),major?19.f:15.f,tint);
        }
    }
    DrawTriangle(UIPos(631,top-4),UIPos(640,top+11),UIPos(649,top-4),ink);
    DrawTriangle(UIPos(633,top-3),UIPos(640,top+8),UIPos(647,top-3),paper);
    /* 不再用金色指针透露推荐路线。
    float delta=turn*RAD2DEG;
    float mark=640+Clamp(delta*4,-246,246);
    if (fabsf(delta)>61.5f)
    {
        float side=delta>0?1.f:-1.f;
        DrawLineEx(UIPos(mark-side*9,top+34),UIPos(mark,top+42),3*scaleUI,gold);
        DrawLineEx(UIPos(mark-side*9,top+50),UIPos(mark,top+42),3*scaleUI,gold);
    }
    else
    {
        DrawCircleV(UIPos(mark,top+43),7*scaleUI,ink);
        DrawCircleV(UIPos(mark,top+43),5*scaleUI,gold);
        DrawCircleV(UIPos(mark,top+43),2*scaleUI,ink);
    }
    */
    // Box(521,top+54,238,25,{7,20,33,182});
    /* 仅下方导航提示去掉描边，保留罗盘刻度样式。
    compassText(640,top+57,TextFormat("%03d°    %s    还需爬升 %.0f m",int(heading+.5f)%360,bearing,
        routes[mountain].peak-run.alt),15,gold);
    */
    // 原金色提示改为白字黑描边，刻度保持原样。
    // CenterText(640,top+57,TextFormat("%03d°    %s    还需爬升 %.0f m",int(heading+.5f)%360,bearing,
    //     routes[mountain].peak-run.alt),23,gold);
    // compassText(640,top+57,TextFormat("%03d°    %s    还需爬升 %.0f m",int(heading+.5f)%360,bearing,
    //     routes[mountain].peak-run.alt),23,WHITE,true);
    compassText(640,top+42,TextFormat("%03d°    还需攀爬 %.0f m",int(heading+.5f)%360,
        routes[mountain].peak-run.alt),23,WHITE,true);
}

static Texture2D trailMap{};
// 先在旧底图覆盖范围内准备下一张，全部就绪再一起切换坐标和纹理。
static float mapX=0,mapZ=startZ;
static void BuildTrailMap(float centerX=0,float centerZ=startZ,bool gradual=false)
{
    // 原每次同步重建整张底图并重新分配显存。
    // if (trailMap.id) { UnloadTexture(trailMap); }
    const auto& profile=profiles[mountain];
    // Image map=GenImageColor(224,int(profile.length+96)*2,BLANK);
    // float north=WorldZ(-106)-48;
    // mapX=roundf(centerX); mapZ=roundf(centerZ);
    // Image map=GenImageColor(224,224,BLANK);
    static std::vector<Color> pixels(224*224);
    static int row=0;
    static float nextX=0,nextZ=0;
    Image map{pixels.data(),224,224,1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
    if (!gradual || row==0 || fabsf(centerX-nextX)>12 || fabsf(centerZ-nextZ)>12)
    {
        nextX=roundf(centerX); nextZ=roundf(centerZ);
        row=0;
    }
    float north=nextZ-56;
    // 普通行走每帧采样四行。首次进山和跨区传送立即完成。
    // for (int j=0;j<map.height;j++)
    int end=gradual?std::min(row+4,map.height):map.height;
    for (int j=row;j<end;j++)
    {
        float z=north+j*.5f;
        WaterSection water=WaterAt(z);
        float last=Height(nextX-56.5f,z);
        for (int i=0;i<map.width;i++)
        {
            float x=nextX+(i-112)*.5f,h=Height(x,z);
            Color c=ColorLerp({41,83,71,255},{133,138,98,255},Smooth(0,profile.woods,h/profile.rise));
            c=ColorLerp(c,{185,208,220,255},Smooth(profile.snow-.15f,profile.snow+.1f,h/profile.rise));
            float slope=Clamp((h-last)*.44f,-.31f,.25f);
            if (fabsf(h-5*roundf(h/5))<.21f) { slope-=.13f; }
            ((Color*)map.data)[j*map.width+i]=ColorBrightness(c,slope);
            if (water.width>0 && h<water.level && fabsf(x-water.x)<water.width+.3f)
            {
                ((Color*)map.data)[j*map.width+i]=ColorLerp({51,147,176,255},{76,123,97,255},water.marsh);
            }
            last=h;
        }
    }
    row=end;
    if (row<map.height) { return; }
    row=0;
    mapX=nextX; mapZ=nextZ;
    // 只用散石部分的碰撞体，其余地物按各自的形状绘制。
    // for (const auto& r:rocks)
    for (size_t k=0;k<mapRockCount;k++)
    {
        const auto& r=rocks[k];
        int u=int(112+(r.x-mapX)*2),v=int((r.z-north)*2);
        if (u<-16 || u>240 || v<-16 || v>240) { continue; }
        int radius=std::max(1,int(r.r*2));
        ImageDrawCircle(&map,u,v,radius,{52,64,70,255});
        ImageDrawCircle(&map,u,v-1,radius/2,{130,144,143,255});
    }
    for (const auto& tree:trees)
    {
        int u=int(112+(tree.x-mapX)*2),v=int((tree.z-north)*2);
        if (u<-4 || u>228 || v<-4 || v>228) { continue; }
        ImageDrawCircle(&map,u+1,v+1,3,{19,45,42,255});
        ImageDrawCircle(&map,u,v,3,mountain==3?Color{178,90,40,255}:Color{30,86,60,255});
        ImageDrawCircle(&map,u-1,v-1,2,mountain==3?Color{239,161,68,255}:Color{93,154,91,255});
    }
    for (Rectangle r:baseFootprints)
    {
        if (fabsf(r.x-mapX)>72 || fabsf(r.y-mapZ)>72) { continue; }
        ImageDrawRectangle(&map,int(112+(r.x-mapX)*2),int((r.y-north)*2),
            int(ceilf(r.width*2)),int(ceilf(r.height*2)),{180,143,98,255});
    }
    /* 移除小地图上连续的金色山道，让玩家自己选路。
    for (int j=96;j<map.height-96;j++)
    {
        int i=int(112+Trail(north+j*.5f)*2);
        ImageDrawCircle(&map,i,j,3,ink);
    }
    for (int j=96;j<map.height-96;j++)
    {
        int i=int(112+Trail(north+j*.5f)*2);
        ImageDrawCircle(&map,i,j,1,gold);
    }
    */
    if (trailMap.id) { UpdateTexture(trailMap,map.data); }
    else
    {
        trailMap=LoadTextureFromImage(map);
        SetTextureFilter(trailMap,TEXTURE_FILTER_BILINEAR);
    }
    // 像素缓存由 pixels 复用，不再单独释放。
    // UnloadImage(map);
}

static void DrawTrailMap(float right,float top,float x,float z,Vector3 forward)
{
    float cx=right-97,cy=top+80;
    Tile(right-194,top,194,184);
    // Rectangle src{112+2*x-60,2*(z-WorldZ(-106)+48)-48,120,96};
    // if (fabsf(x-mapX)>25 || fabsf(z-mapZ)>31) { BuildTrailMap(x,z); }
    float dx=fabsf(x-mapX),dz=fabsf(z-mapZ);
    if (dx>13 || dz>19) { BuildTrailMap(x,z,dx<=25 && dz<=31); }
    Rectangle src{112+2*(x-mapX)-60,112+2*(z-mapZ)-48,120,96};
    DrawTexturePro(trailMap,src,RectUI(cx-90,cy-72,180,144),{0,0},0,WHITE);
    // 地图每米显示三个界面像素，图标裁切到地图边缘。
    Rectangle clip=RectUI(cx-90,cy-72,180,144);
    BeginScissorMode(int(clip.x),int(clip.y),int(clip.width),int(clip.height));
    auto project=[&](Vector3 p){return Vector2{cx+3*(p.x-x),cy+3*(p.z-z)};};
    // 保留边缘半个图标，完全在裁剪区外的标记不再提交。
    auto outside=[&](Vector2 p){return fabsf(p.x-cx)>101 || fabsf(p.y-cy)>84;};
    for (Vector3 house:{Vector3{-7,0,startZ-4},mapHouse})
    {
        Vector2 p=project(house);
        if (outside(p)) { continue; }
        Box(p.x-9,p.y-7,18,14,ink);
        Box(p.x-8,p.y-6,16,12,{159,73,45,255});
        Box(p.x-8,p.y-6,16,5,{232,147,99,255});
    }
    Vector2 tent=project(mapCamp);
    DrawTriangle(UIPos(tent.x-9,tent.y+6),UIPos(tent.x+9,tent.y+6),UIPos(tent.x,tent.y-9),ink);
    DrawTriangle(UIPos(tent.x-6,tent.y+4),UIPos(tent.x+6,tent.y+4),UIPos(tent.x,tent.y-6),gold);
    for (Vector3 post:posts)
    {
        Vector2 p=project(post);
        if (outside(p)) { continue; }
        float side=post.x<Trail(post.z)?-1.f:1.f;
        Box(p.x-1,p.y-11,2,12,ink);
        Box(p.x+(side<0?-9:0),p.y-11,9,6,ink);
        Box(p.x+(side<0?-8:1),p.y-10,7,4,{255,119,48,255});
    }
    if (run.fuel>0)
    {
        Vector2 fire=project(run.fire);
        DrawCircleV(UIPos(fire.x,fire.y),3*scaleUI,gold);
        SymbolUI(FireIcon,fire.x-10,fire.y-21,20,accents[2]);
    }
    // 地图固定北向，玩家位于中心，三角尖指向当前视线。
    auto at=[&](float along,float side)
    {
        return UIPos(cx+along*forward.x-side*forward.z,cy+along*forward.z+side*forward.x);
    };
    float end=WorldZ(-106);
    float fx=cx+3*(Trail(end)-x),fy=cy+3*(end-z);
    for (Marker m:marks[mountain])
    {
        Vector2 p=project({m.x,0,m.z});
        if (outside(p)) { continue; }
        DrawCircleV(UIPos(p.x,p.y),5*scaleUI,ink);
        DrawCircleV(UIPos(p.x,p.y),3*scaleUI,teal);
    }
    /* 仅显示视野内的峰旗，不再沿地图边缘提示方向。
    if (fy<cy-60)
    {
        fx=cx+(fx-cx)*60/(cy-fy);
        fy=cy-60;
    }
    */
    if (fabsf(fx-cx)<80 && fabsf(fy-cy)<72)
    {
        // DrawLineEx(UIPos(fx,fy+6),UIPos(fx,fy-10),2*scaleUI,ink);
        StrokeUI(UIPos(fx,fy+6),UIPos(fx,fy-10),2*scaleUI,ink);
        DrawTriangle(UIPos(fx,fy-10),UIPos(fx,fy-1),UIPos(fx+11,fy-6),gold);
    }
    EndScissorMode();
    DrawCircleV(UIPos(cx,cy),7*scaleUI,ink);
    DrawTriangle(at(10,0),at(-5,-6),at(-5,6),paper);
    DrawTriangle(at(7,0),at(-4,-4),at(-4,4),teal);
    Box(cx-85,top+13,22,22,ink);
    CenterText(cx-74,top+14,"N",17,paper);
    SymbolUI(PeakIcon,right-180,top+155,21,gold);
    Label(right-151,top+157,"海拔",16,muted);
    CenterText(right-59,top+155,TextFormat("%.0f m",run.alt),19,paper);
}

static Vector2 RouteDirection(float x,float z)
{
    // 暴雪中指向前方山路，接近终点时直接指向峰旗。
    // 引导仪只给峰顶方位，不沿山道逐段导航。
    // float ahead=fmaxf(WorldZ(-106),z-6);
    float ahead=WorldZ(-106);
    return Vector2Normalize({Trail(ahead)-x,ahead-z});
}

static void DrawClimbHUD(float z,float x,Vector3 forward,int weatherIcon,const char* skyName,bool automatic,bool locked,bool hud)
{
    /* 取消相对山道的转向提示。
    Vector2 route=RouteDirection(x,z);
    float turn=atan2f(route.x,-route.y)-atan2f(forward.x,-forward.z);
    turn=atan2f(sinf(turn),cosf(turn));
    */
    /* 原屏幕中央箭头无法贴合地形，改由地表着色器绘制。
    // 与罗盘共用相对转角，屏幕正上方代表前进。独立于 HUD，避免地形遮挡。
    const Color guideRed={245,42,46,56};
    float dx=sinf(turn),dy=-cosf(turn);
    float scale=fminf(GetScreenWidth()/1280.f,GetScreenHeight()/720.f);
    auto arrowPoint=[&](float along,float side)
    {
        return Vector2{GetScreenWidth()*.5f+(along*dx-side*dy)*scale,
                       GetScreenHeight()*.5f+(along*dy+side*dx)*scale};
    };
    DrawLineEx(arrowPoint(-94,0),arrowPoint(56,0),12*scale,guideRed);
    DrawTriangle(arrowPoint(104,0),arrowPoint(56,-22),arrowPoint(56,22),guideRed);
    */
    if (!hud) { return; }
    // const char* bearing=fabsf(turn)>2.35f?"转身":turn>.35f?"向右":turn<-.35f?"向左":"直行";
    /* 原纯文字面板改为图标仪表和物资快捷栏。
    Box(520,24,240,49,ink);
    Label(539,37,TextFormat("%s    还需爬升 %.0f m",bearing,routes[mountain].peak-run.alt),20,gold);
    Box(25,24,333,174,ink);
    Label(44,40,routes[mountain].name,24);
    Label(174,43,TextFormat("%.0f / %d m",run.alt,routes[mountain].peak),19,gold);
    Meter(45,77,290,run.alt/routes[mountain].peak,gold);
    Label(44,94,TextFormat("体力  %.0f",ceilf(run.energy)),19,run.energy<22?gold:paper);
    Label(189,94,TextFormat("体温  %.1f C",run.temp),19,run.temp<34?gold:paper);
    Meter(45,125,127,run.energy/100,teal);
    Meter(190,125,145,(run.temp-32)/5,run.temp<34?gold:teal);
    Label(44,150,TextFormat("负重 %.2f kg    已用时 %02d:%02d",Weight(run.items),int(run.seconds)/60,int(run.seconds)%60),17,muted);
    Box(895,24,361,89,ink);
    Label(914,39,TextFormat("E  能量棒 %d     Q  热饮 %d",run.items[0],run.items[1]),19);
    Label(914,75,TextFormat("F  生火包 %d     保暖衣 %s",run.items[2],run.items[3]?"已穿":"无"),18,muted);
    Box(298,645,684,51,ink);
    Label(318,660,run.resting?"空格  继续攀登":"空格  原地休息",19,gold);
    Label(510,660,"WASD  行走    Shift  快跑    H  隐藏    M  主界面",18);
    */
    float left=22-ox/scaleUI,right=1258+ox/scaleUI,top=22-oy/scaleUI,bottom=698+oy/scaleUI;
    // 海拔与导航固定在上方，箭头随玩家朝向旋转。
    Tile(left,top,274,91);
    SymbolUI(PeakIcon,left+14,top+12,30,gold);
    Label(left+52,top+15,routes[mountain].name,22,paper);
    CenterText(left+202,top+18,TextFormat("%.0f / %d m",run.alt,routes[mountain].peak),16,gold);
    float progress=Clamp(run.alt/routes[mountain].peak,0,1);
    Meter(left+19,top+55,236,progress,gold);
    for (int j=1;j<4;j++) { Box(left+18+59*j,top+53,2,10,ink); }
    DrawCircleV(UIPos(left+19+236*progress,top+58),5*scaleUI,paper);
    Label(left+18,top+68,"起点",14,muted);
    Label(left+225,top+68,"峰顶",14,muted);
    /* 原圆形导航由横向方位刻度和路线标记替代。
    Tile(532,top,216,65);
    Vector2 center=UIPos(569,top+32);
    DrawRing(center,21*scaleUI,23*scaleUI,0,360,48,Fade(muted,.52f));
    float u=sinf(turn),v=-cosf(turn);
    auto arrow=[&](float a,float b){return UIPos(569+a*u-b*v,top+32+a*v+b*u);};
    DrawTriangle(arrow(17,0),arrow(-9,-9),arrow(-4,0),gold);
    DrawTriangle(arrow(17,0),arrow(-4,0),arrow(-9,9),gold);
    Label(606,top+10,bearing,19,gold);
    Label(606,top+36,TextFormat("还需爬升 %.0f m",routes[mountain].peak-run.alt),15,paper);
    */
    // if (settings.compass) { DrawCompass(top,forward,turn,bearing); }
    if (settings.compass) { DrawCompass(top,forward); }
    // 默认停靠时为性能面板留出空间，拖走后小地图恢复原位。
    float mapTop=top;
    if (settings.showFPS && statsDocked) { mapTop=(statsRect.y+statsRect.height-oy)/scaleUI+6; }
    if (settings.map) { DrawTrailMap(right,mapTop,x,z,forward); }

    float weatherY=settings.map?mapTop+192:mapTop;
    Tile(right-194,weatherY,194,91);
    SymbolUI(weatherIcon,right-181,weatherY+14,35,weatherIcon==SunIcon?gold:paper);
    Label(right-135,weatherY+10,skyName,19,paper);
    Label(right-135,weatherY+36,automatic?"自动天气":"固定天气",14,muted);
    CenterText(right-43,weatherY+21,TextFormat("%.1f°C",run.air),19,run.air<0?teal:paper);
    int minute=int(GameHour()*60)%1440;
    bool night=minute<360 || minute>=1080;
    SymbolUI(ClockIcon,right-179,weatherY+62,18,muted);
    Label(right-151,weatherY+61,TextFormat("%02d:%02d   %s",minute/60,minute%60,night?"夜间降温":"白天"),17,night?teal:paper);

    // 状态条只读，低体力和低体温时转为橙红色。
    Tile(left,bottom-170,279,170);
    if (run.resting || (run.recovery>0 && run.energy<100))
    {
        Label(left+17,bottom-157,run.energy>=100?"体力已满":
            TextFormat("%s  +%.1f / 秒",run.resting?"休息恢复":"原地恢复",run.recovery),17,teal);
    }
    else
    {
        Label(left+17,bottom-157,TextFormat("步速 %.0f%%    体力 -%.2f / 米",run.pace*100,run.cost),
            17,run.pace<.75f?gold:paper);
    }
    for (int i=0;i<2;i++)
    {
        float y=bottom-122+39*i;
        float t=i?Clamp((run.temp-32)/5,0,1):run.energy/100;
        Color c=(i?run.temp<34:run.energy<22)?Color{255,119,79,255}:i?accents[1]:teal;
        SymbolUI(i?TempIcon:BoltIcon,left+12,y,26,c);
        Label(left+45,y-1,i?"体温":"体力",16,muted);
        Label(left+192,y-2,i?TextFormat("%.1f°C",run.temp):TextFormat("%.0f%%",ceilf(run.energy)),18,paper);
        Meter(left+46,y+20,211,t,c);
        for (int k=1;k<5;k++) { Box(left+45+42.2f*k,y+20,2,6,ink); }
    }
    Box(left+16,bottom-43,247,1,{111,146,167,100});
    SymbolUI(BagIcon,left+16,bottom-33,21,muted);
    Label(left+44,bottom-32,TextFormat("%.2f kg",Weight(run.items)),17,paper);
    SymbolUI(ClockIcon,left+151,bottom-33,20,muted);
    Label(left+180,bottom-32,TextFormat("%02d:%02d",int(run.seconds)/60,int(run.seconds)%60),17,paper);

    Tile(right-330,bottom-137,204,35);
    CenterText(right-228,bottom-129,"F  标记     G  传送",18,teal);
    if (run.items[4])
    {
        Tile(right-172,bottom-179,172,35);
        CenterText(right-86,bottom-171,run.guiding?"V  关闭引导仪":"V  开启引导仪",18,gold);
    }
    if (run.items[5])
    {
        float bx=right-330,by=bottom-179;
        Color lampColor=run.battery<=30?accents[2]:run.lampOn?gold:muted;
        Tile(bx,by,151,35);
        Label(bx+9,by+5,run.lampOn?"L  头灯 开":"L  头灯 关",16,lampColor);
        CenterText(bx+118,by+5,TextFormat("%.0f%%",ceilf(run.battery*100/lampSeconds)),16,lampColor);
        Box(bx+9,by+26,133,3,panel);
        if (run.battery>0) { Box(bx+9,by+26,133*run.battery/lampSeconds,3,lampColor); }
    }
    Tile(right-119,bottom-137,119,35);
    SymbolUI(BagIcon,right-108,bottom-131,22,gold);
    Label(right-77,bottom-129,"E  背包",17,paper);
    for (int i=0;i<4;i++)
    {
        float sx=right-330+84*i,sy=bottom-95;
        bool present=run.items[i]>0 && run.equipped[i];
        Color c=present?accents[i]:Color{114,133,150,255};
        Tile(sx,sy,78,95);
        int key=settings.keys[i+6];
        bool wide=key>KEY_Z || key==KEY_SPACE;
        Box(sx+5,sy+8,wide?37.f:24.f,21,present?c:panel);
        CenterText(sx+(wide?23.5f:17.f),sy+10,present?KeyLabel(key):"-",wide?13.f:16.f,present?ink:muted);
        const char* amount=i<3?TextFormat("x%d",run.items[i]):(run.coatOn?"已穿":"未穿");
        CenterText(sx+58,sy+10,present?amount:(run.items[i]?"包内":"无"),15,present?paper:muted);
        SymbolUI(i,sx+22,sy+31,34,c);
        CenterText(sx+39,sy+71,supplies[i],16,present?paper:muted);
    }
    Tile(538,bottom-49,204,49);
    Box(552,bottom-38,55,27,gold);
    CenterText(579,bottom-34,KeyLabel(settings.keys[5]),16,ink);
    Label(624,bottom-35,run.resting?"继续攀登":"原地休息",18,paper);
    if (settings.tips && (run.seconds<10 || !locked))
    {
        Tile(412,bottom-91,456,34);
        const int* k=settings.keys;
        CenterText(640,bottom-83,TextFormat("%s %s %s %s 行走    %s 快跑    H 隐藏    Esc 暂停",
            KeyLabel(k[0]),KeyLabel(k[2]),KeyLabel(k[1]),KeyLabel(k[3]),KeyLabel(k[4])),16,muted);
    }

    const char* tip=nullptr;
    // 休息状态单独显示，避免取暖或低温提示覆盖标题。
    // if (run.resting) { tip="休息中   体力恢复，体温下降"; }
    // if (run.warm) { tip=TextFormat("%s   火堆取暖  %.0f 秒",run.resting?"休息中":"体温恢复",ceilf(run.fuel)); }
    if (run.resting)
    {
        float cy=(GetScreenHeight()*.67f-oy)/scaleUI;
        const char* detail="体力恢复，体温下降";
        if (run.warm) { detail=TextFormat("火堆取暖  %.0f 秒",ceilf(run.fuel)); }
        else if (run.temp<34) { detail="体温过低   喝热饮或生火取暖"; }
        Tile(466,cy-42,348,84);
        CenterText(640,cy-35,"休息中",34,gold);
        CenterText(640,cy+5,detail,22,paper);
    }
    else if (run.warm) { tip=TextFormat("体温恢复   火堆取暖  %.0f 秒",ceilf(run.fuel)); }
    else if (run.temp<34) { tip="体温过低   喝热饮或生火取暖"; }
    else if (run.energy<22 && !run.resting) { tip="体力不足   休息或吃能量棒"; }
    // else if (z<=WorldZ(-106)+3 && fabsf(x-Trail(WorldZ(-106)))>=2.8f) { tip="靠近橙色峰旗完成登顶"; }
    if (run.falling) { tip="正在滑落！"; }
    if (tip)
    {
        Tile(455,bottom-146,370,46);
        CenterText(640,bottom-134,tip,19,gold);
    }
    if (run.notice && run.noticeTime>0)
    {
        Tile(471,top+81,338,42);
        CenterText(640,top+92,run.notice,18,teal);
        Meter(490,top+119,300,run.noticeTime/2.4f,teal);
    }
    if (run.temp<34 || run.energy<18)
    {
        Color warning=run.temp<34?accents[1]:accents[2];
        warning=Fade(warning,.23f+.09f*sinf(run.seconds*4));
        DrawRectangleGradientV(0,GetScreenHeight()-95,GetScreenWidth(),95,Fade(warning,0),warning);
    }
}

/* 原结算面板改为显示路线、登顶记录和本局统计的结算卡。
static int DrawResult()
{
    DrawRectangle(0,0,GetScreenWidth(),GetScreenHeight(),{6,15,25,145});
    Box(363,144,554,432,ink);
    bool won=run.alt==routes[mountain].peak;
    Label(406,181,won?"攀登成功":"攀登失败",38,won?teal:gold);
    Label(406,241,TextFormat("%s   /   %s",routes[mountain].name,run.outcome),23);
    Label(406,297,TextFormat("最高海拔   %.0f / %d m",run.best,routes[mountain].peak),23);
    Label(406,345,TextFormat("攀爬高度   %.0f m      用时  %02d:%02d",run.alt,int(run.seconds)/60,int(run.seconds)%60),21,muted);
    Label(406,389,TextFormat("剩余体力   %.0f / 100    体温  %.1f C",run.energy,run.temp),21,muted);
    if (Button(405,476,225,58,"再试一次",true)) { return 1; }
    if (Button(649,476,225,58,"回到主界面")) { return 2; }
    return 0;
}

*/

static int DrawPause()
{
    DrawRectangle(0,0,GetScreenWidth(),GetScreenHeight(),{5,14,22,165});
    if (guide) { DrawGuide(); return 0; }
    Tile(380,91,520,538);
    CenterText(640,129,"攀登暂停",35,paper);
    CenterText(640,181,TextFormat("%s    /    %.0f m    /    %02d:%02d",routes[mountain].name,run.alt,int(run.seconds)/60,int(run.seconds)%60),19,teal);
    if (Button(424,228,432,56,"继续攀登",true)) { return 3; }
    if (Button(424,300,207,50,"攀登手册")) { guide=true; }
    // 切换全屏保留 F11，按钮改为完整设置入口。
    // if (Button(649,300,207,50,"切换全屏")) { ToggleBorderlessWindowed(); }
    if (Button(649,300,207,50,"游戏设置")) { OpenSettings(); }
    Label(426,386,"音量",20);
    static bool dragging=false;
    if (dragging && !IsMouseButtonDown(MOUSE_BUTTON_LEFT))
    {
        dragging=false;
        SaveSettings();
    }
    if (UIHit(RectUI(492,377,290,40)) && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) { dragging=true; }
    if (dragging)
    {
        settings.master=int(roundf(100*Clamp((GetMousePosition().x-UIPos(500,0).x)/(272*scaleUI),0,1)));
        if (IsAudioDeviceReady()) { SetMasterVolume(settings.master*.01f); }
    }
    float volume=settings.master*.01f;
    Meter(500,394,272,volume,teal);
    DrawCircleV(UIPos(500+272*volume,397),8*scaleUI,paper);
    Label(799,386,TextFormat("%.0f%%",100*volume),19);
    Box(424,440,432,1,Fade(muted,.34f));
    CenterText(640,464,"重新出发或返回选山将结束本次攀登",17,muted);
    // 暂停页重开也明确本局租用费用。
    // if (Button(424,510,207,52,"重新出发")) { return 1; }
    // if (Button(424,510,207,52,!pack[4]?"重新出发":coins>=guidePrice?"重开  -20 金币":"不带引导仪重开")) { return 1; }
    // 已购买装备不再按局收费。
    // if (Button(424,510,207,52,!GearCost()?"重新出发":coins>=GearCost()?TextFormat("重开  -%d 金币",GearCost()):"无付费装备重开")) { return 1; }
    if (Button(424,510,207,52,"重新出发")) { return 1; }
    if (Button(649,510,207,52,"返回选山")) { return 2; }
    CenterText(640,585,"Esc   继续攀登",15,muted);
    return 0;
}

static int DrawResult()
{
    DrawRectangle(0,0,GetScreenWidth(),GetScreenHeight(),{6,15,25,143});
    bool won=run.alt==routes[mountain].peak;
    Color accent=won?gold:accents[2];
    int seconds=int(ceilf(run.seconds));
    Tile(286,110,708,500);
    Postcard(mountain,321,154);
    Label(548,157,won?"成功登顶":"攀登失败",40,accent);
    Label(550,227,TextFormat("%s    /    %d m",routes[mountain].name,routes[mountain].peak),23);
    const char* reason=run.outcome;
    if (won) { reason=run.newBest?(recordSaved?"刷新本地登顶记录":"登顶成功，记录仅本次有效"):"已抵达橙色峰旗"; }
    Label(550,275,reason,20,won?teal:paper);
    Meter(550,320,393,run.best/routes[mountain].peak,accent);
    const char* names[]={"最高海拔","已攀高度","行进距离","用时","剩余体力","体温"};
    float heights[]={run.best,run.alt,run.distance};
    for (int i=0;i<6;i++)
    {
        float x=322.f+i%3*216,y=365.f+i/3*54;
        Label(x,y,names[i],17,muted);
        const char* value=i<3?TextFormat("%.0f m",heights[i]):i==3?TextFormat("%02d:%02d",seconds/60,seconds%60):
            i==4?TextFormat("%.0f%%",run.energy):TextFormat("%.1f°C",run.temp);
        Label(x+87,y-2,value,21);
    }
    const char* hint=run.energy<=0?TextFormat("下次在体力见底前按 %s 休息，或按 %s 吃能量棒。",
        KeyLabel(settings.keys[5]),KeyLabel(settings.keys[6])):"下次带上保暖衣，在火堆附近休息。";
    if (run.drop>=6 || run.falling) { hint="避开陡崖，按 F 标记安全落脚点。"; }
    // CenterText(640,472,won?TextFormat("本地最佳    %02d:%02d",bestTimes[mountain]/60,bestTimes[mountain]%60):hint,18,teal);
    const char* reward=run.teleported?"登顶 +30 金币    传送不计入徒步纪录":TextFormat("登顶 +30 金币    徒步最佳 %02d:%02d",bestTimes[mountain]/60,bestTimes[mountain]%60);
    CenterText(640,472,won?(recordSaved?reward:"记录仅本次有效"):hint,18,teal);
    // if (Button(322,520,304,56,"再试一次",true)) { return 1; }
    // if (Button(322,520,304,56,!pack[4]?"再试一次":coins>=guidePrice?"再试一次   -20 金币":"重试（不带引导仪）",true)) { return 1; }
    // if (Button(322,520,304,56,!GearCost()?"再试一次":coins>=GearCost()?TextFormat("再试一次   -%d 金币",GearCost()):"重试（不带付费装备）",true)) { return 1; }
    if (Button(322,520,304,56,"再试一次",true)) { return 1; }
    if (Button(648,520,304,56,"回到主界面") || IsKeyPressed(KEY_ESCAPE)) { return 2; }
    return 0;
}
