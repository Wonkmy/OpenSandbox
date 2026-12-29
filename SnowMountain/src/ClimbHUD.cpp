#include "ClimbHUD.h"
#include "Climb.h"
#include "Multiplayer.h"
#include "MountainUI.h"
#include "Progression.h"
#include "Settings.h"
#include "Trial.h"
#include "raymath.h"
#include <algorithm>
#include <cmath>
#include <vector>

// 最新标记排在前面，列表和实际传送共用同一体力公式。
int DrawMarkers(float x,float z)
{
    DrawRectangle(0,0,GetScreenWidth(),GetScreenHeight(),{4,13,23,160});
    MenuPanel(233,91,814,538,Banner::Survey,89);
    auto& list=CurrentMarks();
    int count=int(list.size());
    int pages=std::max(1,(count+4)/5);
    markPage=std::min(markPage,pages-1);
    Label(266,118,TextFormat("%s   /   我的标记",routes[mountain].name),28,paper);
    Label(835,124,TextFormat("当前体力  %.1f",run.energy),20,teal);
    Label(266,163,multiplayer?"标记仅自己可见，退出房间后清除。传送消耗体力。":run.trial?"试玩标记仅本局有效。传送仍会消耗体力，退出后清除。":
        "传送消耗受距离、海拔、高差和负重影响。传送后不计徒步纪录，登顶奖励按步行距离计算。",16,muted);
    if (!count) { CenterText(640,346,"还没有标记。攀登时按 F 保存当前位置。",22,muted); }
    for (int j=0;j<5;j++)
    {
        int i=count-1-markPage*5-j;
        if (i<0) { break; }
        Marker p=list[i];
        float y=205.f+66*j,ground;
        bool valid=MarkerGround(p,ground);
        // 同一水平位置的洞内、洞顶可分别传送。
        float dist=hypotf(hypotf(x-p.x,z-p.z),p.y==unknownMarkerY?0.f:run.footY-p.y);
        float cost=TravelCost(x,z,p);
        Box(264,y,752,58,panel);
        Label(280,y+6,TextFormat("标记 %02d    海拔 %.0f m    相距 %.0f m",i+1,AltitudeAt(p.x,p.z,p.y)*routes[mountain].peak,dist),19,paper);
        Label(280,y+31,TextFormat("位置   X %.1f    Z %.1f",p.x,p.z),16,muted);
        Label(644,y+17,TextFormat("体力 -%.0f",cost),19,gold);
        bool enough=run.energy>cost;
        const char* action=!valid?"无法抵达":dist<.1f?"已到达":enough?"传送":"体力不足";
        if (Button(765,y+8,126,42,action,true,valid && enough && dist>=.1f)) { return i; }
        if (Button(906,y+8,96,42,"删除"))
        {
            list.erase(list.begin()+i);
            if (!multiplayer && !run.trial && !SaveProgress()) { list.insert(list.begin()+i,p); NotifyClimb("保存失败"); return -2; }
            break;
        }
    }
    if (Button(265,554,110,44,"上一页",false,markPage>0)) { markPage--; }
    CenterText(446,565,TextFormat("%d / %d",markPage+1,pages),19,paper);
    if (Button(517,554,110,44,"下一页",false,markPage+1<pages)) { markPage++; }
    if (Button(817,554,198,44,"继续攀登") || IsKeyPressed(KEY_ESCAPE)) { return -2; }
    return -1;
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

void ReleaseTrailMap()
{
    if (trailMap.id) { UnloadTexture(trailMap); trailMap={}; }
}

// 先在旧底图覆盖范围内准备下一张，全部就绪再一起切换坐标和纹理。
static float mapX=0,mapZ=startZ;
void BuildTrailMap(float centerX,float centerZ,bool gradual)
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
    Vector3 slopeSample;
    for (int j=row;j<end;j++)
    {
        float z=north+j*.5f;
        WaterSection water=WaterAt(z);
        // 小地图直接读取场景地表网格，避免每帧重新计算岩柱和冰川裂缝。
        float last=SurfaceAt(nextX-56.5f,z,slopeSample);
        for (int i=0;i<map.width;i++)
        {
            float x=nextX+(i-112)*.5f,h=SurfaceAt(x,z,slopeSample);
            Color c=ColorLerp({41,83,71,255},{133,138,98,255},Smooth(0,profile.woods,h/profile.rise));
            if (mountain==2) { c=ColorLerp({98,97,61,255},{174,115,79,255},Smooth(0,44,h)); }
            if (mountain==3) { c=ColorLerp({119,77,44,255},{151,128,74,255},Smooth(0,72,h)); }
            if (mountain==4) { c=ColorLerp({69,87,84,255},{108,138,158,255},Smooth(0,58,h)); }
            if (mountain==4) { c=ColorLerp(c,{164,218,237,255},IceTongue(x,z)); }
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
    // for (Vector3 house:{Vector3{-7,0,startZ-4},mapHouse})
    // Vector3 houses[]={{-7,0,startZ-4},mapHouse,lakeHut};
    Vector3 houses[]={mapStation,mapHouse,lakeHut};
    for (int i=0;i<(mountain==1?3:2);i++)
    {
        Vector3 house=houses[i];
        if (house.y==noGround) { continue; }
        Vector2 p=project(house);
        if (outside(p)) { continue; }
        Box(p.x-9,p.y-7,18,14,ink);
        Box(p.x-8,p.y-6,16,12,{159,73,45,255});
        Box(p.x-8,p.y-6,16,5,{232,147,99,255});
    }
    if (mapCamp.y!=noGround)
    {
        Vector2 tent=project(mapCamp);
        DrawTriangle(UIPos(tent.x-9,tent.y+6),UIPos(tent.x+9,tent.y+6),UIPos(tent.x,tent.y-9),ink);
        DrawTriangle(UIPos(tent.x-6,tent.y+4),UIPos(tent.x+6,tent.y+4),UIPos(tent.x,tent.y-6),gold);
    }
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
    Vector2 flag=project(summitPoint);
    float fx=flag.x,fy=flag.y;
    if (run.trial)
    {
        // 地图与实际围栏使用相同的边界。营地附近能看见路牌方位，不标登顶路线。
        const auto& a=trialAreas[mountain];
        Vector2 corner=project({a.left,0,startZ-a.end});
        DrawRectangleLinesEx(RectUI(corner.x,corner.y,3*(a.right-a.left),3*(a.end-a.entry)),1.5f*scaleUI,gold);
        Vector2 p=project(trialSign);
        if (hypotf(x-trialSign.x,z-trialSign.z)<60)
        {
            float factor=fmaxf(1,fmaxf(fabsf(p.x-cx)/79,fabsf(p.y-cy)/61));
            p={cx+(p.x-cx)/factor,cy+(p.y-cy)/factor};
        }
        if (!outside(p))
        {
            DrawCircleV(UIPos(p.x,p.y),9*scaleUI,ink);
            SymbolUI(LockIcon,p.x-7,p.y-7,14,gold);
        }
    }
    for (Marker m:CurrentMarks())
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
    Box(cx+55,top+13,28,22,ink);
    CenterText(cx+69,top+14,"M",17,teal);
    SymbolUI(PeakIcon,right-180,top+155,21,gold);
    Label(right-151,top+157,"海拔",16,muted);
    CenterText(right-59,top+155,TextFormat("%.0f m",run.alt),19,paper);
}

Vector2 RouteDirection(float x,float z)
{
    // 暴雪中指向前方山路，接近终点时直接指向峰旗。
    // 引导仪只给峰顶方位，不沿山道逐段导航。
    // float ahead=fmaxf(WorldZ(-106),z-6);
    // float ahead=WorldZ(-106); // 原来的固定峰位只服务于程序地形。
    return Vector2Normalize({summitPoint.x-x,summitPoint.z-z});
}

void DrawClimbHUD(float z,float x,Vector3 forward,int weatherIcon,const char* skyName,bool automatic,bool locked,bool hud)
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
    Label(right-135,weatherY+36,multiplayer?"房间同步":automatic?"自动天气":"固定天气",14,muted);
    CenterText(right-43,weatherY+21,TextFormat("%.1f°C",run.air),19,run.air<0?teal:paper);
    int minute=int(GameHour()*60)%1440;
    bool night=minute<360 || minute>=1080;
    SymbolUI(ClockIcon,right-179,weatherY+62,18,muted);
    Label(right-151,weatherY+61,TextFormat("%02d:%02d   %s",minute/60,minute%60,night?(multiplayer?"夜间":"夜间降温"):"白天"),17,night?teal:paper);

    // 状态条只读，低体力和低体温时转为橙红色。
    float lift=multiplayer?39.f:0.f;
    Tile(left,bottom-170+lift,279,170-lift);
    if (run.resting || (run.recovery>0 && run.energy<100))
    {
        Label(left+17,bottom-157+lift,run.energy>=100?"体力已满":
            TextFormat("%s  +%.1f / 秒",run.resting?"休息恢复":"原地恢复",run.recovery),17,teal);
    }
    else
    {
        // 快跑的读数也按基础步行速度换算，随起步和低体力减速同步变化。
        float speed=run.pace*Lerp(walkSpeed,sprintSpeed,run.sprint)/walkSpeed;
        Label(left+17,bottom-157+lift,TextFormat("%s %.0f%%    体力 -%.2f / 米",run.sprint>0?"快跑":"步速",speed*100,run.cost),
            17,run.pace<.75f?gold:paper);
    }
    for (int i=0;i<(multiplayer?1:2);i++)
    {
        float y=bottom-122+lift+39*i;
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
    Label(left+44,bottom-32,multiplayer?"免费物资":TextFormat("%.2f kg",Weight(run.items)),17,paper);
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
        if (multiplayer) { CenterText(bx+118,by+6,"常供电",15,lampColor); }
        else
        {
            CenterText(bx+118,by+5,TextFormat("%.0f%%",ceilf(run.battery*100/LampCapacity())),16,lampColor);
            Box(bx+9,by+26,133,3,panel);
            if (run.battery>0) { Box(bx+9,by+26,133*run.battery/LampCapacity(),3,lampColor); }
        }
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
    if (!multiplayer)
    {
        Tile(538,bottom-49,204,49);
        Box(552,bottom-38,55,27,gold);
        CenterText(579,bottom-34,KeyLabel(settings.keys[5]),16,ink);
        Label(624,bottom-35,run.resting?"继续攀登":"原地休息",18,paper);
    }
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
        // CenterText(640,cy-35,"休息中",34,gold);
        CenterText(640,cy-35,run.camping?"露营中":"休息中",34,gold);
        if (run.camping && !run.warm && run.temp>=34) { detail="帐篷挡风，体温缓慢下降"; }
        CenterText(640,cy+5,detail,22,paper);
    }
    else if (multiplayer && run.warm) { tip=TextFormat("火堆附近恢复加快  %.0f 秒",ceilf(run.fuel)); }
    else if (run.warm) { tip=TextFormat("体温恢复   火堆取暖  %.0f 秒",ceilf(run.fuel)); }
    else if (run.temp<34) { tip="体温过低   喝热饮或生火取暖"; }
    else if (run.energy<22 && !run.resting) { tip=multiplayer?"体力不足   停下恢复或补充能量":"体力不足   休息或吃能量棒"; }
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
