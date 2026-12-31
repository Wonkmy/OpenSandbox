#include "MountainUI.h"
#include "MountainMap.h"
#include "Multiplayer.h"
#include "Progression.h"
#include "BaseShop.h"
#include "Climb.h"
#include "Landscape.h"
#include "RenderStats.h"
#include "ResourcePack.h"
#include "Settings.h"
#include "Trial.h"
#include "Wind.h"
#include "raymath.h"
#include "external/glad.h"
#include <algorithm>
#include <cmath>
#include <vector>
#include <string>

Font uiFont;
bool guide=false,quitDemo=false;
bool journalOpen=false,albumTab=false;
static int mapId=-1;
static double disconnectNoticeUntil=0;

void ShowDisconnectNotice()
{
    // 选山时也可能关服，不能把多人地图或弹窗带回单机主界面。
    mapId=-1;
    guide=packing=false;
    EnableCursor();
    disconnectNoticeUntil=GetTime()+4;
}

// 原暂停音量现与设置页共用 settings.master。
// static float volume=.68f;
float scaleUI,ox,oy;

void FilterUIFont(Font& font)
{
    auto& tex=font.texture;
    if (!tex.id || tex.id==GetFontDefault().texture.id || tex.mipmaps>1) { return; }
    // 54 像素字形缩成小字时先平均笔画覆盖率。字形间单侧留白 4 像素，
    // 最多采样到 1/4 层，绘制时收窄透明边，避免把邻字采进来。
    GenTextureMipmaps(&tex);
    SetTextureFilter(tex,TEXTURE_FILTER_TRILINEAR);
    SetTextureWrap(tex,TEXTURE_WRAP_CLAMP);
    glBindTexture(GL_TEXTURE_2D,tex.id);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAX_LEVEL,2);
    glTexParameterf(GL_TEXTURE_2D,GL_TEXTURE_LOD_BIAS,-.35f);
    glBindTexture(GL_TEXTURE_2D,0);
    font.glyphPadding=1;
}

void LoadMountainFont()
{
    const char* text="°²·、。一上下不与丛东两严个中临为主义之也买于互些交亮人仅仍从仓付以仪件价任休优会传伤位低住体余作佳使例供侧保信修倒值偏停充先光兔入全关内册再写冰决准减出击刃分切初删判别到制刷前剩力功加动助励勿包化北区升半单卖占卡即原去及双反发取受变口只可台右叶吃各合同后向吧启吸吹员呼和品响售商喝囊回围固图在地场均块坠坡垂域基堆塔境增壁声处备复外多夜大天太失头奇奖如始委子字存它安完定实客容密寒察寸对寻导封将小少尚就尺尽局屏展山岩岭岸峡峰崖崽巅川巡左差已币布帐带帧常幕干平并幼序库应底店度座建开式引张强归当录影往征待徒得心快总恢息悬情惊意感慢憩憾戏成我或战戴所手才扎打托扣找把投抗折护报抵拉拍拔拥择拾拿持挂指按挑挡捕换捷探接控推提搜搭携摄撬操擦攀支收改放效敏数整文斗断新方旁旗无旧旱时明易星显晃晕景晰晴暂暖暴更最月有服朗期木未本朵机权杉材束条来松板极林枚果架染柔查柱标栏根格框桌档检棒模横橙次款正此步段母每比气水求池沉没沿法注活流浅测浏海消淡深清渐温渲游湖湾湿源溪溯滑滚满滩漫潭潮瀑火灯灵点烧热焦然照燃燥爬片版牌牧物狐独狼猎獭率玩环现瓶生用由电甸画界畔留登白的盏盖盘目直相省看眩着石硬确碍碎示票离秋种秒移程稍穹空穿窗窜立站算箭箱篷米粒粮索红约级纪纵线终结绕绘给继续绿缓缘缝缩罗置羊群而耗耳背能脉脊脚脱腰自至色节芦花苇草荐荒获菜营落蓝薄藏蛇蛙蜥蜴蝴蝶融行衣补表袋被裂装西要见观觅视览角解警计认让议记设证识试该详语请读调谷负败货质购贴费资赚赤走起超越足跌跑距跟路踪身转轮载较输辨边达过近返还这进远连迹追退送适选透逐途速遇遗遮避部配酬释里重野量金鉴针钟银锁键锯镜长门闭间阔阴附际降限陡除险随隐隔障难雨雪零雾需露静靠面音页顶项顺预领颜额风飘飞食饮饰首高鸟鹭鹿默鼠齿！（），";
    int n=0;
    int* codes=LoadCodepoints(text,&n);
    std::vector<int> chars(codes,codes+n);
    UnloadCodepoints(codes);
    // 随包字体为旧界面子集。把手柄、改键和联机操作补进同一份字表。
    for (char32_t ch:U"手柄摇杆死区十字吹哨多人三脚架昵称断线重试系统切换确认视角放大缩小照片组合使用其他拨动键盘鼠标按住无法互换占用设置已修改快捷栏滚轮左右选中物品格首尾循环当前执行共享篝火添柴瞄准熄灭附近已有选中房间内的已达上限请靠近后重试没有剩余生火包打开背包携带并在前方空地稍再停步恢复秒每消耗燃烧救援手势轮盘（多人）")
    {
        if (ch && std::find(chars.begin(),chars.end(),int(ch))==chars.end()) { chars.push_back(int(ch)); ++n; }
    }
    for (char32_t ch:U"丢扔出物资拾取捡起地面已被他人拿走背包数量上限没有可转让装备工具无法操作空地换个位置再试稍后放满镐子长按瞄准修理度庇护所木屋开放进门室内挡风避雪暴低温失温减缓恢复炉火燃料添加点燃熄灭秒供暖取暖共享全员靠近正前方完成朝向补充体力热饮消耗生火包交互加速下降会请并重达仅能剩余携带或已经修好登顶换址")
    {
        if (ch && std::find(chars.begin(),chars.end(),int(ch))==chars.end()) { chars.push_back(int(ch)); }
    }
    for (int c=32;c<=126;c++) { chars.push_back(c); }
    // raylib 逐字线性查找，先放罗盘和调试面板频繁使用的数字及英文。
    std::rotate(chars.begin(),chars.begin()+n,chars.end());
#ifdef SNOW_PACKED_TERRAIN
    auto bytes=ReadResource("Summit.ttf");
    if (bytes.empty()) { TraceLog(LOG_ERROR,"Missing font in SnowMountain.pak"); return; }
    uiFont=LoadFontFromMemory(".ttf",bytes.data(),int(bytes.size()),54,chars.data(),int(chars.size()));
#else
    const char* font=FileExists("C:/Windows/Fonts/Deng.ttf")?"C:/Windows/Fonts/Deng.ttf":"C:/Windows/Fonts/simhei.ttf";
    if (FileExists("Summit.ttf")) { font="Summit.ttf"; }
    uiFont=LoadFontEx(font,54,chars.data(),int(chars.size()));
#endif
    int glyph=uiFont.glyphs && uiFont.glyphCount>0?GetGlyphIndex(uiFont,U'柄'):-1;
    if (glyph<0 || glyph>=uiFont.glyphCount || uiFont.glyphs[glyph].value!=U'柄' || !uiFont.glyphs[glyph].advanceX ||
        GetGlyphInfo(uiFont,U'篝').value!=U'篝' || GetGlyphInfo(uiFont,U'柴').value!=U'柴' ||
        GetGlyphInfo(uiFont,U'救').value!=U'救' || GetGlyphInfo(uiFont,U'援').value!=U'援' ||
        GetGlyphInfo(uiFont,U'势').value!=U'势' || GetGlyphInfo(uiFont,U'盘').value!=U'盘' ||
        GetGlyphInfo(uiFont,U'镐').value!=U'镐' || GetGlyphInfo(uiFont,U'庇').value!=U'庇')
    {
        for (const char* file:{"C:/Windows/Fonts/Deng.ttf","C:/Windows/Fonts/simhei.ttf","C:/Windows/Fonts/msyh.ttc"})
        {
            if (!FileExists(file)) { continue; }
            Font full=LoadFontEx(file,54,chars.data(),int(chars.size()));
            if (!full.texture.id || full.texture.id==GetFontDefault().texture.id) { continue; }
            UnloadFont(uiFont);
            uiFont=full;
            break;
        }
    }
    // SetTextureFilter(uiFont.texture,TEXTURE_FILTER_BILINEAR); // 直接缩小会漏掉细笔画。
    FilterUIFont(uiFont);
    // raylib 在 TTF 图集右下角预留 3×3 白块。只取中心区域，细线也用原图层。
    // 文字、图标和面板共用纹理；回退到默认字体时沿用 raylib 自己的白块。
    Texture2D atlas=uiFont.texture;
    if (atlas.id && atlas.id!=GetFontDefault().texture.id && atlas.width>=3 && atlas.height>=3)
    {
        SetShapesTexture(atlas,{atlas.width-1.625f,atlas.height-1.625f,.25f,.25f});
    }
}

void LayoutUI()
{
    scaleUI=fminf(GetScreenWidth()/1280.f,GetScreenHeight()/720.f);
    if (!frontMenu && (screen==Climbing || screen==Entering))
    {
        scaleUI*=settings.hudScale*.01f;
        scaleUI*=climbHudFactor;
    }
    ox=(GetScreenWidth()-1280*scaleUI)/2;
    oy=(GetScreenHeight()-720*scaleUI)/2;
}
Rectangle RectUI(float x,float y,float w,float h)
{
    return {ox+x*scaleUI,oy+y*scaleUI,w*scaleUI,h*scaleUI};
}
void Box(float x,float y,float w,float h,Color c)
{
    if (frontMenu && w>=45 && h>=28)
    {
        if (ColorIsEqual(c,panel)) { c={35,57,61,231}; }
        if (ColorIsEqual(c,ink)) { c={12,29,34,240}; }
        DrawInk(Ink::Panel,x-2,y-2,w+4,h+4,c);
        return;
    }
    if (frontMenu && w>80 && h<=2) { DrawInk(Ink::Line,x,y,w,h+1,c); return; }
    DrawRectangleRounded(RectUI(x,y,w,h),.12f,6,c);
}
void Label(float x,float y,const char* s,float size,Color c)
{
    if (frontMenu)
    {
        if (ColorIsEqual(c,paper)) { c=ivory; }
        else if (ColorIsEqual(c,teal)) { c=sage; }
        else if (ColorIsEqual(c,gold)) { c=apricot; }
        else if (ColorIsEqual(c,muted)) { c={171,190,184,255}; }
    }
    Vector2 pos=UIPos(x,y);
    if (frontMenu || screen==Climbing || screen==Entering) { pos={roundf(pos.x),roundf(pos.y)}; }
    DrawTextEx(uiFont,s,pos,size*scaleUI,scaleUI,c);
}
// 调试面板使用窗口坐标，独立于 HUD 缩放，弹窗和 H 键都不改变其层级。
Rectangle statsRect{};
bool statsDocked=true;
static bool statsCaptured=false;
void UpdateRenderPanel(bool mouseFree)
{
    static bool dragging=false;
    static Vector2 grab{};
    if ((!settingsOpen || binding<0) && !EditingNickname() && Pressed(ActStats))
    {
        settings.showFPS=!settings.showFPS;
        if (settingsOpen) { draft.showFPS=settings.showFPS; }
        SaveSettings();
    }
    statsCaptured=false;
    // 录入按键时不让确认键拖动面板，其他界面可用手柄拖动。
    bool allowDrag=mouseFree && IsWindowFocused() && (!settingsOpen || binding<0);
    if (!settings.showFPS || !allowDrag || !MenuHeld())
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
    Vector2 mouse=MenuPointer();
    bool over=allowDrag && CheckCollisionPointRec(mouse,statsRect);
    if (over && MenuClick())
    {
        dragging=true;
        grab={mouse.x-statsRect.x,mouse.y-statsRect.y};
    }
    if (dragging)
    {
        if (mouse.x!=statsRect.x+grab.x || mouse.y!=statsRect.y+grab.y) { statsDocked=false; }
        statsRect.x=mouse.x-grab.x;
        statsRect.y=mouse.y-grab.y;
    }
    statsRect.x=Clamp(statsRect.x,0,w-statsRect.width);
    statsRect.y=Clamp(statsRect.y,0,h-statsRect.height);
    statsCaptured=over || dragging;
}

// 用设计坐标保存虚拟光标，缩放窗口时不移动系统鼠标。
static bool padActive=false;
static Vector2 padPosition={640,360};
static float padMoveX=0;

void UpdateMenuPointer()
{
    padMoveX=0;
    // 暂停、背包、地图等游戏内界面也使用同一个虚拟光标。
    padActive=UsingPad() && IsWindowFocused();
    if (!padActive || (settingsOpen && binding>=0)) { return; }
    Vector2 stick=MenuStick();
    float length=Vector2Length(stick);
    if (length<.001f) { return; }
    float amount=length;
#if 0 // 旧版只读 0 号手柄，且只在前台菜单响应，现由 PollControls 统一处理。
    if (!IsGamepadAvailable(0) || !IsWindowFocused() || Vector2LengthSqr(GetMouseDelta())>0 ||
        IsMouseButtonPressed(MOUSE_BUTTON_LEFT) || IsMouseButtonPressed(MOUSE_BUTTON_RIGHT))
    {
        padActive=false;
        return;
    }
    Vector2 stick={GetGamepadAxisMovement(0,GAMEPAD_AXIS_LEFT_X),GetGamepadAxisMovement(0,GAMEPAD_AXIS_LEFT_Y)};
    float length=Vector2Length(stick);
    if (length<.22f)
    {
        if (IsGamepadButtonPressed(0,GAMEPAD_BUTTON_RIGHT_FACE_DOWN) ||
            IsGamepadButtonPressed(0,GAMEPAD_BUTTON_RIGHT_FACE_RIGHT)) { padActive=true; }
        return;
    }
    padActive=true;
    float amount=Clamp((length-.22f)/.78f,0.f,1.f);
#endif
    float step=amount*(150+800*amount)*fminf(GetFrameTime(),.04f)/length;
    float last=padPosition.x;
    // HUD 可独立缩放，攀登时按窗口实际边缘限制光标，缩小后仍能移到最下排。
    float edgeX=screen==Climbing?-ox/scaleUI:0;
    float edgeY=screen==Climbing?-oy/scaleUI:0;
    padPosition.x=Clamp(last+stick.x*step,edgeX,1280-edgeX);
    padPosition.y=Clamp(padPosition.y+stick.y*step,edgeY,720-edgeY);
    padMoveX=(padPosition.x-last)*scaleUI;
}

Vector2 MenuPointer()
{
    return padActive?UIPos(padPosition.x,padPosition.y):GetMousePosition();
}
float MenuDragX() { return padActive?padMoveX:GetMouseDelta().x; }
bool MenuClick()
{
    return IsMouseButtonPressed(MOUSE_BUTTON_LEFT) || (EditingNickname()?PadPressed(ActConfirm):Pressed(ActConfirm));
}
bool MenuHeld()
{
    return IsMouseButtonDown(MOUSE_BUTTON_LEFT) || (EditingNickname()?PadHeld(ActConfirm):Held(ActConfirm));
}
bool MenuBack()
{
    if (EditingNickname()) { return IsKeyPressed(KEY_ESCAPE) || PadPressed(ActBack); }
    return Pressed(ActBack);
}
void DrawMenuPointer()
{
    if (!padActive) { return; }
    Vector2 p=MenuPointer();
    float r=(MenuHeld()?7.f:10.f)*scaleUI;
    DrawRing(p,r-2*scaleUI,r+2*scaleUI,0,360,40,ink);
    DrawRing(p,r-scaleUI,r+scaleUI,0,360,40,ivory);
    DrawCircleV(p,2.2f*scaleUI,apricot);
    // 攀登中仅悬停查看名称，不在快捷栏上覆盖菜单的确认、返回提示。
    if (screen!=Climbing && (!settingsOpen || binding<0))
    {
        CenterText(640,696,TextFormat("%s  确认      %s  返回",PadLabel(settings.pads[ActConfirm]),PadLabel(settings.pads[ActBack])),15,ivory);
    }
}

bool UIHit(Rectangle rect)
{
    Vector2 p=MenuPointer();
    bool captured=padActive?settings.showFPS && CheckCollisionPointRec(p,statsRect):statsCaptured;
    return !captured && CheckCollisionPointRec(p,rect);
}

void DrawRenderPanel(int width,int height,int triangles,int vertices,int meshes,int snow)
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
    text(213,7,Shortcut(ActStats),15,muted);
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

bool Button(float x,float y,float w,float h,const char* s,bool accent,bool enabled,bool interactive)
{
    Rectangle r=RectUI(x,y,w,h);
    bool hover=interactive && enabled && UIHit(r);
    // 单独的箭头和加减号只画圆头笔画，仍用整个按钮区域响应点击。
    if ((s[0]=='<' || s[0]=='>' || s[0]=='+' || s[0]=='-') && s[1]=='\0')
    {
        Color color=!enabled?Color{83,106,110,255}:hover?apricot:frontMenu?ivory:paper;
        float half=fminf(r.width,r.height)*.24f;
        float cx=r.x+r.width*.5f,cy=r.y+r.height*.5f;
        float radius=1.9f*scaleUI;
        if (s[0]=='+' || s[0]=='-')
        {
            DrawRectangleRounded({cx-half,cy-radius,2*half,2*radius},1.f,6,color);
            if (s[0]=='+') { DrawRectangleRounded({cx-radius,cy-half,2*radius,2*half},1.f,6,color); }
        }
        else
        {
            float dx=(s[0]=='>'?1.f:-1.f)*half*.54f;
            Vector2 top={cx-dx,cy-half},tip={cx+dx,cy},bottom={cx-dx,cy+half};
            StrokeUI(top,tip,2*radius,color);
            StrokeUI(tip,bottom,2*radius,color);
            DrawCircleV(top,radius,color);
            DrawCircleV(tip,radius,color);
            DrawCircleV(bottom,radius,color);
        }
        bool pressed=hover && MenuClick();
        if (pressed) { uiClick.store(true); }
        return pressed;
    }
    if (frontMenu)
    {
        // 手绘按钮只改变笔触与颜色，命中区域和焦点不随悬停变化。
        Color fill=accent?(hover?ivory:apricot):(hover?Color{60,88,86,255}:Color{36,58,61,245});
        if (!enabled) { fill={36,52,54,174}; }
        DrawInk(accent?Ink::Brush:Ink::Panel,x-2,y-1,w+4,h+2,fill);
        if (enabled && !accent) { DrawInk(Ink::Frame,x-1,y-1,w+2,h+2,Fade(ivory,hover?.72f:.20f)); }
        float size=h>=55?22.f:h>=40?19.f:17.f;
        float span=MeasureTextEx(uiFont,s,size,1).x;
        if (span>w-14 && span>0) { size*=std::max(1.f,w-14)/span; }
        CenterText(x+w*.5f,y+(h-size)*.5f-1,s,size,!enabled?Fade(muted,.72f):accent?ink:hover?WHITE:ivory);
        bool pressed=hover && MenuClick();
        if (pressed) { uiClick.store(true); }
        return pressed;
    }
    Box(x,y,w,h,!enabled?panel:accent?(hover?paper:gold):(hover?Color{56,86,110,255}:panel));
    if (enabled && w>55)
    {
        DrawRectangleRoundedLinesEx(r,.12f,6,scaleUI,hover?paper:Fade(paper,.22f));
        if (accent) { Box(x+8,y+h-4,w-16,2,{173,96,31,135}); }
    }
    float width=MeasureTextEx(uiFont,s,22,1).x;
    Label(x+(w-width)/2,y+(h-22)/2,s,22,!enabled?muted:accent?ink:paper);
    bool pressed=hover && MenuClick();
    if (pressed) { uiClick.store(true); }
    return pressed;
}
// 底栏的辅助操作只用手绘图标与短文字，把实色笔刷留给主按钮。
bool MenuLink(float x,float y,float w,const char* text,Emblem icon)
{
    bool hover=UIHit(RectUI(x,y,w,54));
    Color color=hover?apricot:ivory;
    float left=x+(w-34-MeasureTextEx(uiFont,text,18,1).x)*.5f;
    DrawEmblem(icon,left,y+13,27,hover?apricot:sage);
    Label(left+34,y+17,text,18,color);
    if (hover) { DrawInk(Ink::Line,x+10,y+48,w-20,4,apricot); }
    if (!hover || !MenuClick()) { return false; }
    uiClick.store(true);
    return true;
}

void Meter(float x,float y,float w,float value,Color c)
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
Vector2 UIPos(float x,float y) { return {ox+x*scaleUI,oy+y*scaleUI}; }
void Tile(float x,float y,float w,float h)
{
    if (frontMenu)
    {
        DrawInk(Ink::Panel,x-2,y-2,w+4,h+4,{15,34,40,244});
        DrawInk(Ink::Frame,x,y,w,h,Fade(sage,.24f));
        return;
    }
    Box(x,y+3,w,h,{4,13,22,66});
    Box(x,y,w,h,{11,26,40,218});
    DrawRectangleRoundedLinesEx(RectUI(x,y,w,h),.12f,6,scaleUI,{192,225,242,62});
}
void CenterText(float x,float y,const char* text,float size,Color c)
{
    Label(x-MeasureTextEx(uiFont,text,size,1).x*.5f,y,text,size,c);
}
// DrawLineEx 使用三角带。改用同尺寸的矩形，保持图标、卡片和文本的四边形批次。
void StrokeUI(Vector2 start,Vector2 end,float thickness,Color c)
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

void SymbolUI(int id,float x,float y,float size,Color c)
{
    if ((screen==Climbing || screen==Entering) && DrawHudIcon(id,x,y,size,c)) { return; }
    if (frontMenu)
    {
        if (id>=BarIcon && id<=CoatIcon) { DrawEmblem(Emblem(id),x,y,size,c); return; }
        if (id==PeakIcon || id==LockIcon || id==BagIcon)
        {
            DrawEmblem(id==PeakIcon?Emblem::Peak:id==BagIcon?Emblem::Bag:Emblem::Lock,x,y,size,c);
            return;
        }
    }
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
        case LockIcon:
            dot(16,11,8,c); dot(16,11,5,ink);
            rect(8,11,3,6,c); rect(21,11,3,6,c);
            rect(5,14,22,16,c); dot(16,20,2.5f,ink); rect(15,21,2,5,ink);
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

void GoldCoin(float x,float y,float r)
{
    DrawCircleV(UIPos(x,y),r*scaleUI,gold);
    DrawCircleV(UIPos(x,y),r*.74f*scaleUI,{183,111,32,255});
    DrawCircleV(UIPos(x,y),r*.54f*scaleUI,gold);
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
void Postcard(int id,float x,float y,bool banner)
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
            if (layer==3 && id==2)
            {
                h-=fabsf(j-94.f)*.58f;
                // 岩柱两侧高，中间留出透光的谷口。
                for (Vector3 column:{Vector3{16,62,13},Vector3{41,88,8},Vector3{143,74,9},Vector3{170,49,12}})
                {
                    float d=fabsf(j-column.x);
                    h=fminf(h,column.y+90*Smooth(column.z*.72f,column.z*1.26f,d)+a*.41f);
                }
                tint=ColorLerp(near[id],{229,121,76,255},.19f+.21f*Noise(j*.12f,14.f));
            }
            if (id==3 && layer==2 && h>122)
            {
                // 山脚横贯一线冰湖，前景的暖色林梢从两岸向湖面收拢。
                StrokeUI(p(j+.5f,122),p(j+.5f,h+2),1.22f*unit,Color{134,175,186,255});
            }
            if (id==4 && layer==2)
            {
                float d=fabsf(j-94.f);
                h-=fmaxf(0,58-d)*.48f;
                tint=ColorLerp(near[4],{189,232,246,255},.31f+.56f*(1-Smooth(4,65,d)));
            }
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
                if (id==3)
                {
                    if ((j>67 && j<117) || (!banner && (j<10 || j>178))) { continue; }
                    Color leaf=ColorLerp({146,52,30,255},{250,170,50,255},.5f+.5f*Hash(j,3));
                    StrokeUI(p(j,h+2),p(j,h-size*.74f),1.2f*unit,tint);
                    DrawCircleV(p(j,h-size*.69f),size*.31f*unit,leaf);
                }
                else { DrawTriangle(p(j-3,h+2),p(j+6,h+2),p(j+1,h-size),tint); }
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
    MenuPanel(286,83,708,554,Banner::Survey,88,.13f);
    SymbolUI(PeakIcon,324,117,40,gold);
    if (frontMenu) { DrawMenuHeading(381,121,"攀登手册",31); }
    else { Label(381,121,"攀登手册",31,paper); }
    // Label(327,184,"从木门出发，跟随方向针穿过林线与雪线，靠近橙色峰旗登顶。",19,muted);
    Label(327,166,"绕过岩壁与断谷，靠近峰旗登顶。夜间降温，注意保暖。",18,muted);
    Label(327,191,"留意预警。落石时横向避让，寒潮时离岸，白障时找背风坡或扎营。",17,gold);
    auto key=[](int i){ return Shortcut(i); };
    // TextFormat 只保留最近几次的结果，手册中的多组按键需要各自保存。
    const std::string keys[]={TextFormat("%s %s %s %s / %s",key(0),key(2),key(1),key(3),key(4)),key(5),
        TextFormat("%s / %s",key(ActPrevSlot),key(ActNextSlot)),key(ActUseSlot),key(ActBag),TextFormat("%s / %s",key(ActPause),key(ActFullscreen)),TextFormat("%s / %s",key(ActHUD),key(ActCursor))};
    const char* tips[]={"移动与快跑，停步可缓慢恢复体力","原地休息或继续，休息时注意失温","切换快捷栏选中格，首尾循环","使用选中物品，或执行选中操作","打开背包，选择携带或放回物资","暂停或继续，切换全屏","隐藏界面，释放或锁定鼠标"};
    for (int j=0;j<7;j++)
    {
        float y=222.f+37*j;
        Box(326,y,151,32,panel);
        CenterText(401,y+6,keys[j].c_str(),fminf(17,137.f/MeasureTextEx(uiFont,keys[j].c_str(),17,1).x*17),teal);
        Label(505,y+5,tips[j],18);
    }
    // 压缩原手册行距以保留生存说明和新探险键位。
    // Label(327,486,"F 标记    G 消耗体力传送    V 指示峰顶方位    L 开关头灯（开灯耗电）",17,teal);
    // Label(327,516,"坠崖、体力耗尽或体温降至 32°C 将失败。登顶奖励 30 金币。",18,gold);
    Label(327,482,TextFormat("%s 停步看地图   %s 标记   %s 传送   头灯和引导仪在快捷栏中使用",key(ActMap),key(ActMark),key(ActTravel)),15,teal);
    Label(327,504,TextFormat("%s 手记   %s 收起追踪   %s 摄影   %s 露营   %s 长按搜寻",key(ActJournal),key(ActTrack),key(ActCamera),key(ActCamp),key(ActUse)),15,teal);
    Label(327,526,"坠崖、体力耗尽或体温降至 32°C 将失败。徒步登顶奖励 30 金币。",16,gold);
    if (Button(490,551,300,54,"返回",true) || MenuBack()) { guide=false; }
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
bool DrawMenu(int& choice)
{
    // static int mapId=-1; // 移至文件内，断线时也能关闭地图。
    // if (!MountainUnlocked(choice)) { choice=0; packing=false; } // 锁定山峰允许进入试玩准备页。
    if (choice<0 || choice>=5) { choice=0; packing=false; }
    if (multiplayer && !PickingOnlineMountain())
    {
        mapId=-1;
        return DrawOnlineMenu(choice);
    }
    if (packing) { return DrawBaseShop(choice); }
    // 原渐变与局部横幅改为贯穿大厅的整幅版画。
    // DrawBanner(multiplayer?Banner::Signal:Banner::Summit,0,-30,1280,205,.13f);
    DrawEmblem(Emblem::Crest,66,39,77);
    DrawMenuHeading(154,43,"雪境之巅",42);
    Label(157,97,"S N O W   M O U N T A I N",13,sage);
    DrawInk(Ink::Line,70,136,1140,3,Fade(ivory,.25f));
    int completed=0;
    // for (int t:bestTimes) { if (t>0) { completed++; } }
    for (bool done:reached) { if (done) { completed++; } }
#if 0 // 旧标题与模式标签重复，改为上方的印章式字标。
    Label(70,39,"雪境之巅",52);
    // 当前模式已由中间的选中按钮标明。
    if (multiplayer) { Label(74,105,"S N O W   M O U N T A I N",14,Fade(muted,.72f)); }
    else
    {
#ifdef SNOW_PACKED_TERRAIN
        Label(74,107,"S N O W   M O U N T A I N    /    单人游戏",16,paper);
#else
        Label(74,107,"S N O W   M O U N T A I N    /    单人试玩版",16,paper);
#endif
    }
    // 以画面中线对称排布，调试面板停靠时只压缩右侧信息区。
#endif
    constexpr float modeWidth=154,halfGap=5;
    bool compact=settings.showFPS && statsDocked;
    float badgeX=compact?816.f:966.f;
    // 选服弹窗和无服遮罩共用同一组卡片，弹窗下的所有点击都禁用。
    bool blocked=multiplayer && LobbyBlocked();
    bool active=mapId<0 && !guide && !blocked;
    auto modeTab=[&](float x,const char* text,bool selected)
    {
        bool hover=active && UIHit(RectUI(x,51,modeWidth,65));
        Color color=selected?apricot:hover?ivory:muted;
        CenterText(x+modeWidth*.5f,66,text,24,color);
        if (selected || hover) { DrawInk(Ink::Line,x+19,102,modeWidth-38,selected?7:3,color); }
        if (hover && !selected && MenuClick()) { uiClick.store(true); return true; }
        return false;
    };
    if (modeTab(640-halfGap-modeWidth,"单人模式",!multiplayer))
    {
        ExitMultiplayer(choice);
        return false;
    }
    if (modeTab(640+halfGap,"多人模式",multiplayer))
    {
        disconnectNoticeUntil=0;
        OpenMultiplayer(choice);
        return false;
    }
    // 原 DrawRealmSwitch(badgeX,active) 现在与昵称和选服弹窗统一绘制。
    if (!multiplayer)
    {
        if (GetTime()<disconnectNoticeUntil) { CenterText(640,118,"连接中断，已退出多人模式",18,gold); }
        DrawEmblem(Emblem::Summit,badgeX+(compact?8:10),compact?63:55,compact?28:46,apricot);
        Label(badgeX+(compact?44:65),65,TextFormat("已登顶    %d / 5",completed),compact?16:18);
        float barX=badgeX+(compact?19:67),barWidth=compact?18.f:25.f;
        for (int i=0;i<5;i++) { DrawInk(Ink::Line,barX+(barWidth+6)*i,94,barWidth,5,reached[i]?apricot:Fade(muted,.44f)); }
    }
    if (guide) { DrawGuide(); return false; }
    bool grayCards=multiplayer && BeginOfflineCards();
    for (int i=0;i<5;i++)
    {
        float x=70.f+232*i;
        // 锁定卡仍显示正式解锁条件，选择后只能购买单次试玩。
        bool locked=!MountainUnlocked(i);
        // bool over=!locked && !packing && UIHit(RectUI(x,154,212,402));
        bool selected=!grayCards && i==choice;
        // 卡片在单人和联机时使用相同构图，悬停只描边；点详情不改变选择。
        // 调试面板最下沿在 178，停靠时为最后一张卡留出空间。
        float y=compact?(selected?181.f:184.f):(selected?159.f:172.f);
        bool over=active && UIHit(RectUI(x,y,212,372));
        DrawInk(Ink::Panel,x-3,y+4,218,376,{4,12,14,130});
        DrawInk(Ink::Panel,x-3,y-2,218,376,selected?Color{26,52,53,255}:Color{17,35,40,255});
        DrawPrint(i,RectUI(x+4,y+4,204,219));
        if (locked) { DrawRectangleRec(RectUI(x+4,y+4,204,219),{6,21,26,128}); }
        DrawInk(Ink::Brush,x+11,y+14,41,27,{10,30,37,219});
        CenterText(x+31,y+18,TextFormat("%02d",i+1),17,ivory);
        if (locked)
        {
            DrawEmblem(Emblem::Lock,x+85,y+66,42);
            CenterText(x+106,y+116,"尚未解锁",18,ivory);
            DrawInk(Ink::Brush,x+41,y+164,130,36,ink);
            GoldCoin(x+59,y+182,9);
            Label(x+76,y+172,TextFormat("%d  试玩一次",trialAreas[i].price),16,apricot);
        }
        else if (!multiplayer && hasBestEnd[i])
        {
            DrawInk(Ink::Brush,x+11,y+175,102,32,ink);
            CenterText(x+62,y+182,"BEST END",16,apricot);
        }
        DrawInk(Ink::Frame,x-3,y-3,218,378,selected?apricot:over?ivory:Fade(ivory,.27f));
        if (selected) { DrawInk(Ink::Line,x+5,y-3,202,7,apricot); }
        if (DrawMapBadge(i,x+89,y+12,active)) { mapId=i; }
        else if (over && MenuClick())
        {
            choice=i; uiClick.store(true);
            if (multiplayer) { BrowseRooms(); }
        }

        DrawMenuHeading(x+16,y+234,routes[i].name,28,selected?apricot:locked?muted:ivory);
        Label(x+126,y+241,TextFormat("%d m",routes[i].peak),17,muted);
        Label(x+18,y+272,routes[i].note,17,Fade(ivory,.72f));
        DrawInk(Ink::Line,x+16,y+304,180,3,Fade(sage,.32f));
        if (locked)
        {
            int required=i==2?(hasBestEnd[0]?1:0):i-1;
            bool both=i==2 && !hasBestEnd[0] && !hasBestEnd[1];
            CenterText(x+106,y+316,both?"雾杉峰、银脊山":TextFormat("需在%s达成",routes[required].name),16,muted);
            CenterText(x+106,y+340,both?"均达成 BEST END":"BEST END",16,apricot);
        }
        else if (multiplayer)
        {
            int online=OnlinePlayers(i);
            Color c=online>0?sage:muted;
            DrawEmblem(Emblem::Party,x+15,y+324,26,c);
            Label(x+49,y+329,online<0?"服务器未连接":TextFormat("%d 人在线",online),17,c);
            if (online>=0)
            {
                Color arrow=selected?apricot:over?ivory:Fade(muted,.6f);
                StrokeUI(UIPos(x+179,y+332),UIPos(x+185,y+338),2*scaleUI,arrow);
                StrokeUI(UIPos(x+185,y+338),UIPos(x+179,y+344),2*scaleUI,arrow);
            }
        }
        else
        {
            DrawEmblem(Emblem::Flag,x+14,y+325,24,reached[i]?sage:muted);
            Label(x+42,y+329,bestTimes[i]?TextFormat("徒步最佳  %02d:%02d",bestTimes[i]/60,bestTimes[i]%60):
                reached[i]?"已登顶":"尚未登顶",16,reached[i]?sage:muted);
        }
#if 0 // 原小幅程序卡面与逐条参数，由版画和二级详情替代。
        // 多人卡片精简参数后缩短卡身，点击范围随之收紧。
        float y=(selected?154.f:168.f)+(multiplayer?24.f:0.f);
        float cardHeight=multiplayer?338.f:389.f;
        Rectangle card=RectUI(x,y,212,cardHeight);
        bool over=active && !packing && UIHit(multiplayer?card:RectUI(x,154,212,402));
        // if (over && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) { choice=i; uiClick.store(true); }
        // 先处理地图点击，查看其他山峰时保留原选山状态。
        // 悬停只改变描边，点击选中后才上移。
        // float y=selected?154.f:over?160.f:168.f;
        Tile(x,y,212,cardHeight);
        if (selected || over)
        {
            // 悬停描边向内收，避免外轮廓变大。
            // DrawRectangleRoundedLinesEx(RectUI(x,y,212,389),.12f,8,2*scaleUI,selected?gold:paper);
            Rectangle border=selected?card:RectUI(x+2,y+2,208,cardHeight-4);
            DrawRectangleRoundedLinesEx(border,.12f,8,2*scaleUI,selected?gold:paper);
        }
        Postcard(i,x+12,y+12);
        if (locked)
        {
            DrawRectangleRec(RectUI(x+12,y+12,188,184),{5,15,26,154});
            SymbolUI(LockIcon,x+86,y+68,40,paper);
            CenterText(x+106,y+117,"尚未解锁",18,paper);
            Box(x+45,y+151,122,32,ink);
            GoldCoin(x+62,y+167,9);
            Label(x+80,y+157,TextFormat("%d  试玩一次",trialAreas[i].price),16,gold);
        }
        else if (!multiplayer && hasBestEnd[i])
        {
            // 右上角留给地图，结局移至编号下方。
            // Box(x+106,y+21,84,23,ink);
            // CenterText(x+148,y+25,"BEST END",15,gold);
            Box(x+21,y+64,84,23,ink);
            CenterText(x+63,y+68,"BEST END",15,gold);
        }
        if (DrawMapBadge(i,x+80,y+20,active)) { mapId=i; }
        else if (over && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        {
            choice=i; uiClick.store(true);
            if (multiplayer) { BrowseRooms(); }
        }
        Label(x+17,y+210,routes[i].name,28,selected?gold:locked?muted:paper);
        if (multiplayer)
        {
            // 详细参数收进右上角地图，只有在线的山脉显示亮色人数。
            Label(x+125,y+216,TextFormat("%d m",routes[i].peak),17,muted);
            Label(x+19,y+248,routes[i].note,16,Fade(muted,.78f));
            Box(x+18,y+280,176,1,Fade(muted,.22f));
            int online=OnlinePlayers(i);
            if (online>=0)
            {
                Color status=online?teal:Fade(muted,.68f);
                DrawCircleV(UIPos(x+24,y+308),4*scaleUI,status);
                Label(x+37,y+299,TextFormat("%d 人在线",online),17,status);
                Color arrow=selected?gold:over?paper:Fade(muted,.55f);
                StrokeUI(UIPos(x+182,y+302),UIPos(x+188,y+308),2*scaleUI,arrow);
                StrokeUI(UIPos(x+188,y+308),UIPos(x+182,y+314),2*scaleUI,arrow);
            }
            continue;
        }
        Label(x+125,y+216,TextFormat("%d m",routes[i].peak),17,paper);
        Label(x+19,y+246,routes[i].note,18,muted);
        // 纵深按整个山群的南北跨度计算，原 profiles[i].length 只量到了峰旗。
        Label(x+19,y+272,TextFormat("纵深 %.0f m   峰顶 %.0f°C",MountainMapDepth(i),profiles[i].topTemp),15,paper);
        Label(x+19,y+295,TextFormat("占地约 %d m²",MountainMapArea(i)),16,teal);
        Box(x+18,y+323,176,1,Fade(muted,.4f));
        if (locked)
        {
            if (i==2 && !hasBestEnd[0] && !hasBestEnd[1])
            {
                CenterText(x+106,y+332,"雾杉峰、银脊山",17,paper);
                CenterText(x+106,y+354,"均达成 BEST END",16,gold);
            }
            else
            {
                int required=i==2?(hasBestEnd[0]?1:0):i-1;
                CenterText(x+106,y+332,TextFormat("需在%s达成",routes[required].name),17,paper);
                CenterText(x+106,y+354,"BEST END",16,gold);
            }
            continue;
        }
        // 原多人底栏 CenterText(x+106,y+343,MountainPopulation(i),17,teal) 已移到上方精简卡片。
        SymbolUI(ClockIcon,x+18,y+342,20,reached[i]?teal:muted);
        Label(x+48,y+342,bestTimes[i]?TextFormat("徒步最佳  %02d:%02d",bestTimes[i]/60,bestTimes[i]%60):reached[i]?"已登顶":"尚未登顶",17,reached[i]?teal:muted);
#endif
    }
    if (grayCards) { EndShaderMode(); }
    if (mapId>=0)
    {
        if (DrawMountainMap(mapId)) { mapId=-1; }
        return false;
    }
    if (multiplayer)
    {
        /* 大厅底栏已合并昵称、头像、设置和相册。
        DrawRoomEntry(choice);
        if (Button(70,608,180,52,"游戏设置")) { OpenSettings(); }
        if (Button(266,608,155,52,"修改造型")) { EditOnlineProfile(); }
        if (Button(1030,608,180,52,"退出联机") || IsKeyPressed(KEY_ESCAPE)) { ExitMultiplayer(choice); }
        */
        DrawLobbyControls(choice);
        return false;
    }
    if (!packing)
    {
        bool trial=!MountainUnlocked(choice);
        CenterText(640,568,trial?TextFormat("余额 %d 金币    试玩不计进度，确认出发时扣费",coins):
            "同一局完成 4 项委托并登顶，即可达成 BEST END",17,muted);
        if (MenuLink(70,603,180,"攀登手册",Emblem::Compass)) { guide=true; }
        if (MenuLink(265,603,164,"游戏设置",Emblem::Settings)) { OpenSettings(); }
        const char* enter=trial?TextFormat("准备试玩    /    %s",routes[choice].name):TextFormat("前往补给站    /    %s",routes[choice].name);
        if (Button(469,596,342,67,enter,true)) { packing=true; }
        if (MenuLink(844,603,164,TextFormat("探险手记  %s",Shortcut(ActJournal)),Emblem::Journal) || Pressed(ActJournal)) { journalOpen=true; albumTab=false; }
        if (MenuLink(1040,603,170,"退出游戏",Emblem::Leave)) { quitDemo=true; }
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

ClimbAction DrawPause()
{
    DrawRectangle(0,0,GetScreenWidth(),GetScreenHeight(),{5,14,22,165});
    if (multiplayer) { return DrawRoomPanel(false); }
    if (guide) { DrawGuide(); return ClimbAction::Idle; }
    MenuPanel(380,91,520,538,Banner::Camp,111);
    CenterText(640,129,"攀登暂停",35,paper);
    CenterText(640,181,TextFormat("%s    /    %.0f m    /    %02d:%02d",routes[mountain].name,run.alt,int(run.seconds)/60,int(run.seconds)%60),19,teal);
    if (Button(424,228,432,56,"继续攀登",true)) { return ClimbAction::Resume; }
    if (Button(424,300,207,50,"攀登手册")) { guide=true; }
    // 切换全屏保留 F11，按钮改为完整设置入口。
    // if (Button(649,300,207,50,"切换全屏")) { ToggleBorderlessWindowed(); }
    if (Button(649,300,207,50,"游戏设置")) { OpenSettings(); }
    Label(426,386,"音量",20);
    static bool dragging=false;
    if (dragging && !MenuHeld())
    {
        dragging=false;
        SaveSettings();
    }
    if (UIHit(RectUI(492,377,290,40)) && MenuClick()) { dragging=true; }
    if (dragging)
    {
        settings.master=int(roundf(100*Clamp((MenuPointer().x-UIPos(500,0).x)/(272*scaleUI),0,1)));
        if (IsAudioDeviceReady()) { SetMasterVolume(settings.master*.01f); }
    }
    float volume=settings.master*.01f;
    Meter(500,394,272,volume,teal);
    DrawCircleV(UIPos(500+272*volume,397),8*scaleUI,paper);
    Label(799,386,TextFormat("%.0f%%",100*volume),19);
    Box(424,440,432,1,Fade(muted,.34f));
    if (run.trial)
    {
        CenterText(640,450,"单次试玩    /    不记录探险进度",18,gold);
        CenterText(640,477,"退出后仍需解锁，再次试玩需重新购票。",16,muted);
        if (Button(424,510,432,52,"结束试玩并返回选山")) { return ClimbAction::ReturnToMenu; }
        CenterText(640,585,TextFormat("%s   继续漫游",Shortcut(ActBack)),15,muted);
        return ClimbAction::Idle;
    }
    // CenterText(640,464,"重新出发或返回选山将结束本次攀登",17,muted);
    CenterText(640,450,TextFormat("本局委托  %d / 4     奖励  +%d 金币",run.jobsDone,run.jobGold),18,teal);
    CenterText(640,477,run.jobsDone==4?"现在结束可达成满载而归，登顶可达成最佳结局":"现在结束将遗憾折返，重开会重置委托",16,muted);
    // 暂停页重开也明确本局租用费用。
    // if (Button(424,510,207,52,"重新出发")) { return 1; }
    // if (Button(424,510,207,52,!pack[4]?"重新出发":coins>=guidePrice?"重开  -20 金币":"不带引导仪重开")) { return 1; }
    // 已购买装备不再按局收费。
    // if (Button(424,510,207,52,!GearCost()?"重新出发":coins>=GearCost()?TextFormat("重开  -%d 金币",GearCost()):"无付费装备重开")) { return 1; }
    if (Button(424,510,207,52,"重新出发")) { return ClimbAction::Retry; }
    // if (Button(649,510,207,52,"返回选山")) { return 2; }
    if (Button(649,510,207,52,"结束探险"))
    {
        // 主动结束单独结算，既不算生存失败，也不写入登顶纪录。
        run.returned=true;
        run.outcome=run.jobsDone==4?"完成全部委托，安全下山":"本次主动折返，期待下次登顶";
        screen=Result;
        return ClimbAction::Idle;
    }
    CenterText(640,585,TextFormat("%s   继续攀登",Shortcut(ActBack)),15,muted);
    return ClimbAction::Idle;
}

ClimbAction DrawResult()
{
    DrawRectangle(0,0,GetScreenWidth(),GetScreenHeight(),{6,15,25,143});
    if (multiplayer) { return DrawRoomPanel(true); }
    bool won=run.alt==routes[mountain].peak;
    // Color accent=won?gold:accents[2];
    bool all=run.jobsDone==4;
    Color accent=won?gold:run.returned && all?teal:accents[2];
    // 最佳结局和解锁使用同一次登顶判定，不受历史通关记录影响。
    const char* ending=won?(run.bestEnding?"征服山巅":"成功登顶"):run.returned?(all?"满载而归":"遗憾折返"):"探险失败";
    const char* rank=won?(run.bestEnding?"BEST END":"GOOD END"):run.returned?(all?"NORMAL END":"BAD END"):"FAILED";
    if (run.trial) { ending="试玩结束"; rank="PREVIEW"; accent=gold; }
    int seconds=int(ceilf(run.seconds));
    MenuPanel(286,110,708,500,Banner::Summit,127);
    Postcard(mountain,321,154);
    // Label(548,157,won?"成功登顶":"攀登失败",40,accent);
    Label(548,157,ending,40,accent);
    Label(765,172,rank,20,accent);
    Label(550,227,TextFormat("%s    /    %d m",routes[mountain].name,routes[mountain].peak),23);
    const char* reason=run.outcome;
    if (won) { reason=run.newBest?(recordSaved?"刷新本地登顶记录":"登顶成功，记录仅本次有效"):"已抵达橙色峰旗"; }
    if (run.unlockedMountain>=0)
    {
        reason=TextFormat("新山峰已解锁    %s",routes[run.unlockedMountain].name);
    }
    else if (run.bestEnding && mountain<2 && !MountainUnlocked(2))
    {
        reason=TextFormat("再达成%s BEST END 即可解锁星落峰",routes[1-mountain].name);
    }
    Label(550,275,run.trial?run.outcome:reason,20,won?teal:paper);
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
    if (run.trial)
    {
        CenterText(640,459,"本次漫游已结束，未计入奖励、图鉴或登顶纪录。",17,teal);
        CenterText(640,487,mountain==2?"雾杉峰和银脊山均达成 BEST END 后可正式进入":
            TextFormat("%s达成 BEST END 后可正式进入",routes[mountain-1].name),17,gold);
        if (Button(475,520,330,56,"返回选山",true) || MenuBack()) { return ClimbAction::ReturnToMenu; }
        return ClimbAction::Idle;
    }
    const char* hint=run.energy<=0?TextFormat("下次在体力见底前按 %s 休息，或选中能量棒按 %s 使用。",
        Shortcut(ActRest),Shortcut(ActUseSlot)):"下次带上保暖衣，在火堆附近休息。";
    if (run.drop>=6 || run.falling) { hint=TextFormat("避开陡崖，按 %s 标记安全落脚点。",Shortcut(ActMark)); }
    // CenterText(640,472,won?TextFormat("本地最佳    %02d:%02d",bestTimes[mountain]/60,bestTimes[mountain]%60):hint,18,teal);
    // 原结算固定显示登顶 +30，现使用本局实际到账数。
    const char* reward=run.teleported?TextFormat("登顶 +%d 金币    传送不计入徒步纪录",run.summitGold):
        TextFormat("登顶 +%d 金币    徒步最佳 %02d:%02d",run.summitGold,bestTimes[mountain]/60,bestTimes[mountain]%60);
    // CenterText(640,472,won?(recordSaved?reward:"记录仅本次有效"):hint,18,teal);
    CenterText(640,459,TextFormat("委托 %d / 4    委托 +%d    本局合计 +%d 金币    余额 %d",run.jobsDone,run.jobGold,coins-run.startCoins,coins),17,gold);
    const char* footer=won?(recordSaved?reward:"记录仅本次有效"):run.returned?"已获得的奖励和拍摄的照片会保留":hint;
    bool unclaimed=SurveyReady(mountain) && !research[mountain].claimed;
    if (unclaimed && (won || run.returned) && (!won || recordSaved))
    {
        footer=won?TextFormat("登顶 +%d 金币    返回选山后按 %s 领取调查奖励 %d 金币",run.summitGold,Shortcut(ActJournal),surveyReward):
            TextFormat("返回选山后按 %s 领取调查奖励 %d 金币",Shortcut(ActJournal),surveyReward);
    }
    CenterText(640,487,footer,17,teal);
    // if (Button(322,520,304,56,"再试一次",true)) { return 1; }
    // if (Button(322,520,304,56,!pack[4]?"再试一次":coins>=guidePrice?"再试一次   -20 金币":"重试（不带引导仪）",true)) { return 1; }
    // if (Button(322,520,304,56,!GearCost()?"再试一次":coins>=GearCost()?TextFormat("再试一次   -%d 金币",GearCost()):"重试（不带付费装备）",true)) { return 1; }
    if (Button(322,520,304,56,"再试一次",true)) { return ClimbAction::Retry; }
    if (Button(648,520,304,56,"回到主界面") || MenuBack()) { return ClimbAction::ReturnToMenu; }
    return ClimbAction::Idle;
}
