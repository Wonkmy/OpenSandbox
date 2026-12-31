#include "ClimbHUD.h"
#include "Climb.h"
#include "Campfire.h"
#include "Multiplayer.h"
#include "MountainUI.h"
#include "Progression.h"
#include "Settings.h"
#include "Trial.h"
#include "Whistle.h"
#include "FieldCamp.h"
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
    if (!count) { CenterText(640,346,TextFormat("还没有标记。攀登时按 %s 保存当前位置。",Shortcut(ActMark)),22,muted); }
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
    if (Button(817,554,198,44,"继续攀登") || MenuBack()) { return -2; }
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
    // 只在附近的小地图显示庇护所，不在全山图标路线。
    if (multiplayer) for (const auto& lodge:fieldCamp.lodges)
    {
        const auto& h=lodge.hut;
        if (!h.placed) { continue; }
        Vector2 p=project({h.x,h.y,h.z});
        if (!outside(p))
        {
            Color tint=h.repair<100?gold:teal;
            Box(p.x-9,p.y-6,18,15,ink);
            DrawTriangle(UIPos(p.x-11,p.y-5),UIPos(p.x+11,p.y-5),UIPos(p.x,p.y-12),tint);
            Box(p.x-5,p.y,10,3,tint);
            Box(p.x-1.5f,p.y-3.5f,3,10,tint);
        }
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
    const char* mapKey=Shortcut(ActMap);
    float keyWidth=Clamp(MeasureTextEx(uiFont,mapKey,16,1).x+10,28,79);
    Box(cx+83-keyWidth,top+13,keyWidth,22,ink);
    CenterText(cx+83-keyWidth*.5f,top+15,mapKey,16,teal);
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

// 左上角状态卡保留旧版体力、体温和步速计算，只更换定位和底行信息。
float DrawClimbVitals(float left,float top)
{
    // float height=multiplayer?131.f:170.f; // 多人也恢复体温条。
    float height=170.f;
    float bottom=top+height;
    Tile(left,top,274,height);
    if (multiplayer && run.sheltered)
    {
        Label(left+17,top+13,run.stoveWarm?TextFormat("炉火取暖   %.0f 秒   停步 +10 / 秒",ceilf(fieldCamp.lodges[fieldCamp.focus].seconds)):
            "庇护所内   避风雪，炉火已熄灭",16,run.stoveWarm?gold:teal);
    }
    else if (multiplayer && run.warm && GetTime()<run.fireHintUntil)
    {
        Label(left+17,top+13,"共享篝火   停步恢复 +8 / 秒",17,gold);
    }
    else if (multiplayer && run.blizzard>.5f && !run.warm && run.temp>32.f)
    {
        Label(left+17,top+13,run.coatOn?"暴风雪   保暖衣减缓失温":"暴风雪   体温快速下降",17,gold);
    }
    else if (run.resting || (run.recovery>0 && run.energy<100))
    {
        Label(left+17,top+13,run.energy>=100?"体力已满":
            TextFormat("%s  +%.1f / 秒",run.resting?"休息恢复":multiplayer && run.warm?"篝火恢复":"原地恢复",run.recovery),17,teal);
    }
    else
    {
        // 快跑的读数也按基础步行速度换算，随起步和低体力减速同步变化。
        float speed=run.pace*Lerp(walkSpeed,sprintSpeed,run.sprint)/walkSpeed;
        Label(left+17,top+13,TextFormat("%s %.0f%%    体力 -%.2f / 米",run.sprint>0?"快跑":"步速",speed*100,run.cost),
            17,run.pace<.75f?gold:paper);
    }
    for (int i=0;i<2;i++)
    {
        float y=top+48+39*i;
        float t=i?Clamp((run.temp-32)/5,0,1):run.energy/100;
        Color c=(i?run.temp<34:run.energy<22)?Color{255,119,79,255}:i?accents[1]:teal;
        SymbolUI(i?TempIcon:BoltIcon,left+12,y,26,c);
        Label(left+45,y-1,i?"体温":"体力",16,muted);
        Label(left+192,y-2,i?TextFormat("%.1f°C",run.temp):TextFormat("%.0f%%",ceilf(run.energy)),18,paper);
        Meter(left+46,y+20,205,t,c);
        for (int k=1;k<5;k++) { Box(left+45+41.f*k,y+20,2,6,ink); }
    }
    Box(left+14,bottom-43,246,1,{111,146,167,100});
    SymbolUI(BagIcon,left+12,bottom-32,19,muted);
    Label(left+35,bottom-31,multiplayer?"免费物资":TextFormat("%.2f kg",Weight(run.items)),15,paper);
    float clock=left+(multiplayer?104.f:154.f);
    // 登顶后用金色山峰代替时钟，显示锁定的首次用时。
    int elapsed=run.summitMs?int(run.summitMs/1000):int(run.seconds);
    SymbolUI(run.summitMs?PeakIcon:ClockIcon,clock,bottom-32,18,run.summitMs?gold:muted);
    Label(clock+22,bottom-31,TextFormat("%02d:%02d",elapsed/60,elapsed%60),15,run.summitMs?gold:paper);
    if (multiplayer)
    {
        const char* album=TextFormat("%s 相册",Shortcut(ActJournal));
        CenterText(left+222,bottom-31,album,fminf(15.f,77.f*15/MeasureTextEx(uiFont,album,15,1).x),teal);
    }
    return bottom+10;
}

// 两根带年轮的短木和加号。联机专用操作，不另设背包库存。
static void DrawWoodIcon(float x,float y,Color tint)
{
    for (int i=0;i<2;++i)
    {
        float px=x+8+i*6,py=y+24+i*11;
        for (float dy:{-4.f,4.f}) { StrokeUI(UIPos(px,py+dy),UIPos(px+22,py-11+dy),2*scaleUI,tint); }
        DrawRing(UIPos(px+22,py-11),3.6f*scaleUI,5.6f*scaleUI,-100,92,12,tint);
        DrawCircleV(UIPos(px,py),6*scaleUI,tint);
        DrawCircleV(UIPos(px,py),4*scaleUI,ink);
        DrawCircleV(UIPos(px,py),1.6f*scaleUI,tint);
    }
    Box(x+36,y+1,2.7f,11,tint);
    Box(x+32,y+5,11,2.7f,tint);
}

// 图标沿用菜单手绘图集。单人最后一格保留休息，多人才显示吹哨。
static void DrawActionBar(float bottom,bool locked)
{
    struct Slot { int action; Emblem icon; const char* name; Color tint; bool available; bool active; };
    Slot slots[]={
        // 原物资独立按键取消。只有后四格同时保留原有非物品操作键。
        {-1,Emblem::Snack,supplies[0],accents[0],true,false},
        {-1,Emblem::Drink,supplies[1],accents[1],true,false},
        {-1,Emblem::Tinder,supplies[2],accents[2],true,false},
        {-1,Emblem::Tinder,"添柴",gold,run.items[2]>0 && run.equipped[2],FireTargeted()},
        {-1,Emblem::Jacket,supplies[3],accents[3],true,run.coatOn},
        {-1,Emblem::Lamp,supplies[5],accents[5],run.items[5]>0 && (multiplayer || run.battery>0),run.lampOn},
        {-1,Emblem::Compass,supplies[4],accents[4],run.items[4]>0,run.guiding},
        {ActMark,Emblem::Flag,"标记",teal,true,false},
        {ActTravel,Emblem::Travel,"传送",teal,true,false},
        {ActBag,Emblem::Bag,"背包",gold,true,false},
        multiplayer?Slot{ActWhistle,Emblem::Whistle,"吹哨",gold,!run.falling,false}:
                    Slot{ActRest,Emblem::Rest,run.resting?"继续攀登":"原地休息",gold,!run.falling,run.resting},
        {-1,Emblem::Pick,"镐子",gold,!run.falling,RepairTargeted()}
    };
    // 原 slots[i] 与物资一一对应。添柴和生火共用第 3 种物资，保暖衣顺延一格。
    for (int i=0;i<4;++i) { slots[i==3?SlotCoat:i].available=run.items[i]>0 && run.equipped[i]; }

    constexpr int count=int(sizeof(slots)/sizeof(slots[0]));
    static_assert(count==SlotCount);
    constexpr float width=72,height=76,gap=6,groupGap=10;
    int shown=multiplayer?count:count-2;
    float start=640-(shown*width+(shown-1)*gap+groupGap)*.5f;
    float y=bottom-height;
    float pos[count]{};
    int selected=run.selectedSlot;
    // 分批画底图、图标和文字，避免每格反复切换图集。
    for (int i=0;i<count;++i)
    {
        if (!multiplayer && (i==SlotWood || i==SlotPick)) { continue; }
        int column=i-(!multiplayer && i>SlotWood);
        float x=pos[i]=start+column*(width+gap)+(i>SlotCoat?groupGap:0);
        auto& slot=slots[i];
        if (!slot.available) { slot.tint={116,136,151,255}; }
        // 以前按 UIHit 判断悬停。现在只跟随本局选中的格子，空格也保留高亮。
        DrawInk(Ink::Panel,x,y,width,height,selected==i?Color{48,48,42,248}:Color{11,26,40,223});
        DrawInk(Ink::Frame,x,y,width,height,selected==i?gold:Fade(muted,.38f));
        if (selected==i) { DrawInk(Ink::Frame,x-2,y-2,width+4,height+4,gold); }
    }
    for (int i=0;i<count;++i)
    {
        if (!multiplayer && i==SlotPick) { continue; }
        if (i==SlotWood)
        {
            if (multiplayer) { DrawWoodIcon(pos[i]+14,y+18,slots[i].tint); }
            continue;
        }
        bool large=i<SlotMark || i==SlotPick;
        float size=large?44.f:40.f;
        DrawEmblem(slots[i].icon,pos[i]+(width-size)*.5f,y+(large?19:27),size,slots[i].tint);
    }
    for (int i=0;i<count;++i)
    {
        if (!multiplayer && (i==SlotWood || i==SlotPick)) { continue; }
        const auto& slot=slots[i];
        float x=pos[i];
        if (slot.action>=0)
        {
            const char* key=Shortcut(slot.action);
            float keyWidth=Clamp(MeasureTextEx(uiFont,key,15,1).x+10,22,45);
            float size=fminf(15.f,(keyWidth-6)*15/MeasureTextEx(uiFont,key,15,1).x);
            Box(x+6,y+6,keyWidth,19,slot.tint);
            CenterText(x+6+keyWidth*.5f,y+6+(19-size)*.5f-1,key,size,ink);
        }
        if (i<3) { CenterText(x+55,y+8,TextFormat("x%d",run.items[i]),14,slot.available?paper:muted); }
        if (slot.active) { DrawCircleV(UIPos(x+61,y+15),3.5f*scaleUI,slot.tint); }
        if (i==SlotLamp && !multiplayer && run.items[5])
        {
            Meter(x+7,y+66,width-14,run.battery/LampCapacity(),run.battery<=30?accents[2]:slot.tint);
        }
    }
    // 原悬停提示和按 Tab 查看名称的方式改为选中格常驻标签。
#if 0
    bool signal=multiplayer && DrawWhistleHint(pos[count-1],y,width,screen==Climbing && locked && !run.falling);
    if (hover>=0)
    {
        const auto& slot=slots[hover];
        const char* state="";
        if (hover<4 && run.items[hover] && !run.equipped[hover]) { state="背包内"; }
        else if (hover==4 && run.items[5] && !multiplayer) { state=TextFormat("%.0f%%",ceilf(run.battery*100/LampCapacity())); }
        else if (!slot.available && hover<6) { state="未携带"; }
        else if (hover==3) { state=run.coatOn?"已穿":"未穿"; }
        else if (hover==4 || hover==5) { state=slot.active?"开":"关"; }
        const char* tip=*state?TextFormat("%s    %s",slot.name,state):slot.name;
        float center=pos[hover]+width*.5f;
        float w=MeasureTextEx(uiFont,tip,17,1).x+30;
        Tile(center-w*.5f,y-44,w,36);
        CenterText(center,y-35,tip,17,paper);
    }
    else if (!signal && settings.tips && (run.seconds<10 || !locked))
    {
        Tile(378,y-43,524,35);
        const char* movement=TextFormat("%s %s %s %s 行走    %s 快跑    %s 释放鼠标    %s 隐藏    %s 暂停",
            Shortcut(ActForward),Shortcut(ActLeft),Shortcut(ActBackward),Shortcut(ActRight),
            Shortcut(ActSprint),Shortcut(ActCursor),Shortcut(ActHUD),Shortcut(ActPause));
        if (!locked) { movement=TextFormat("移到图标上查看名称    %s 锁定视角",Shortcut(ActCursor)); }
        CenterText(640,y-35,movement,fminf(16.f,500.f*16/MeasureTextEx(uiFont,movement,16,1).x),muted);
    }
#endif
    const auto& current=slots[selected];
    const char* state="";
    int item=selected==SlotCoat?3:selected==SlotWood?2:selected;
    if (selected<=SlotCoat && run.items[item] && !run.equipped[item]) { state="背包内"; }
    else if (selected==SlotWood)
    {
        state=!current.available?"没有生火包":FireTargeted()?"+24 秒   生火包 -1":"瞄准篝火";
    }
    else if (selected==SlotFire && multiplayer && current.available) { state="共享篝火"; }
    else if (selected==SlotLamp && run.items[5] && !multiplayer) { state=TextFormat("%.0f%%",ceilf(run.battery*100/LampCapacity())); }
    else if (!current.available && selected<SlotMark) { state="未携带"; }
    else if (selected==SlotCoat) { state=run.coatOn?"已穿":"未穿"; }
    else if (selected==SlotLamp || selected==SlotGuide) { state=current.active?"开":"关"; }
    if (selected==SlotPick) { state="修理庇护所"; }
    if (multiplayer && run.sheltered && current.available && (selected==SlotFire || selected==SlotWood))
    { state=StoveTargeted()?"炉火 +45 秒":"瞄准炉子"; }
    const char* tip=*state?TextFormat("%s  %s",current.name,state):current.name;
    int transferable=TransferItem(selected);
    if (multiplayer && transferable>=0 && run.items[transferable])
    {
        tip=TextFormat("%s   %s 丢出",tip,Shortcut(ActDrop));
    }
    const char* use=Shortcut(ActUseSlot);
    float center=pos[selected]+width*.5f;
    float chip=MeasureTextEx(uiFont,use,15,1).x+12;
    float w=MeasureTextEx(uiFont,tip,18,1).x+chip+31;
    float left=Clamp(center-w*.5f,8.f,1272.f-w);
    Tile(left,y-47,w,36);
    Box(left+9,y-40,chip,22,gold);
    CenterText(left+9+chip*.5f,y-37,use,15,ink);
    Label(left+18+chip,y-39,tip,18,paper);
    DrawTriangle(UIPos(center-6,y-12),UIPos(center,y-5),UIPos(center+6,y-12),gold);

    // 临时反馈单独放在名称上方，收到哨声和生火提示时也看得清当前选择。
    bool signal=multiplayer && DrawWhistleHint(pos[SlotSignal],y,width,screen==Climbing && locked && !run.falling);
    if (!signal && settings.tips && !run.resting && !run.warm && run.temp>=34 && run.energy>=22 &&
        !run.falling && (run.seconds<10 || !locked))
    {
        const char* help=locked?TextFormat("%s / %s 切换物品    %s 使用    %s 快跑    %s 暂停",
            Shortcut(ActPrevSlot),Shortcut(ActNextSlot),use,Shortcut(ActSprint),Shortcut(ActPause)):
            TextFormat("%s 锁定视角",Shortcut(ActCursor));
        float span=fminf(510.f,MeasureTextEx(uiFont,help,16,1).x+28);
        Tile(640-span*.5f,y-89,span,34);
        CenterText(640,y-81,help,fminf(16.f,(span-22)*16/MeasureTextEx(uiFont,help,16,1).x),muted);
    }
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

    // 原左下角状态卡、右下角分散按钮和文字栏改为左上顺排、底部居中图标栏。
#if 0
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
    const char* markKeys=TextFormat("%s 标记   %s 传送",Shortcut(ActMark),Shortcut(ActTravel));
    CenterText(right-228,bottom-129,markKeys,fminf(16.f,190.f*16/MeasureTextEx(uiFont,markKeys,16,1).x),teal);
    if (run.items[4])
    {
        Tile(right-172,bottom-179,172,35);
        CenterText(right-86,bottom-171,TextFormat("%s %s引导仪",Shortcut(ActGuide),run.guiding?"关闭":"开启"),16,gold);
    }
    if (run.items[5])
    {
        float bx=right-330,by=bottom-179;
        Color lampColor=run.battery<=30?accents[2]:run.lampOn?gold:muted;
        Tile(bx,by,151,35);
        const char* lamp=TextFormat("%s 头灯%s",Shortcut(ActLamp),run.lampOn?"开":"关");
        Label(bx+9,by+5,lamp,fminf(14.f,84.f*14/MeasureTextEx(uiFont,lamp,14,1).x),lampColor);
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
    const char* bag=TextFormat("%s 背包",Shortcut(ActBag));
    CenterText(right-44,bottom-128,bag,fminf(14.f,80.f*14/MeasureTextEx(uiFont,bag,14,1).x),paper);
    for (int i=0;i<4;i++)
    {
        float sx=right-330+84*i,sy=bottom-95;
        bool present=run.items[i]>0 && run.equipped[i];
        Color c=present?accents[i]:Color{114,133,150,255};
        Tile(sx,sy,78,95);
        const char* key=Shortcut(ActFood+i);
        bool wide=MeasureTextEx(uiFont,key,16,1).x>21;
        Box(sx+5,sy+8,wide?37.f:24.f,21,present?c:panel);
        CenterText(sx+(wide?23.5f:17.f),sy+10,present?key:"-",wide?fminf(13.f,34.f*13/MeasureTextEx(uiFont,key,13,1).x):16.f,present?ink:muted);
        const char* amount=i<3?TextFormat("x%d",run.items[i]):(run.coatOn?"已穿":"未穿");
        CenterText(sx+58,sy+10,present?amount:(run.items[i]?"包内":"无"),15,present?paper:muted);
        SymbolUI(i,sx+22,sy+31,34,c);
        CenterText(sx+39,sy+71,supplies[i],16,present?paper:muted);
    }
    if (!multiplayer)
    {
        Tile(538,bottom-49,204,49);
        Box(552,bottom-38,55,27,gold);
        CenterText(579,bottom-34,Shortcut(ActRest),14,ink);
        Label(624,bottom-35,run.resting?"继续攀登":"原地休息",18,paper);
    }
    else if (screen==Climbing && locked && !run.falling) { DrawWhistleHint(bottom); }
    if (settings.tips && (run.seconds<10 || !locked))
    {
        Tile(412,bottom-91,456,34);
        const char* movement=TextFormat("%s %s %s %s 行走    %s 快跑    %s 隐藏    %s 暂停",
            Shortcut(ActForward),Shortcut(ActLeft),Shortcut(ActBackward),Shortcut(ActRight),
            Shortcut(ActSprint),Shortcut(ActHUD),Shortcut(ActPause));
        if (!locked) { movement=TextFormat("%s 锁定视角    %s 隐藏    %s 暂停",Shortcut(ActCursor),Shortcut(ActHUD),Shortcut(ActPause)); }
        CenterText(640,bottom-83,movement,
            fminf(16.f,430.f*16/MeasureTextEx(uiFont,movement,16,1).x),muted);
    }

#endif
    DrawActionBar(bottom,locked);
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
    // else if (multiplayer && run.warm) { tip=TextFormat("火堆附近恢复加快  %.0f 秒",ceilf(run.fuel)); }
    // 联机剩余时间跟随实际火堆，底部不再常驻一整行提示。
    else if (!multiplayer && run.warm) { tip=TextFormat("体温恢复   火堆取暖  %.0f 秒",ceilf(run.fuel)); }
    else if (run.temp<34 && !run.stoveWarm) { tip=run.sheltered?"体温过低   请点燃炉火":"体温过低   喝热饮或生火取暖"; }
    else if (run.energy<22 && !run.resting) { tip=multiplayer?"体力不足   停下恢复或补充能量":"体力不足   休息或吃能量棒"; }
    // else if (z<=WorldZ(-106)+3 && fabsf(x-Trail(WorldZ(-106)))>=2.8f) { tip="靠近橙色峰旗完成登顶"; }
    if (run.falling) { tip="正在滑落！"; }
    if (tip)
    {
        Tile(455,bottom-174,370,46);
        CenterText(640,bottom-162,tip,19,gold);
    }
    if (run.notice && run.noticeTime>0)
    {
        Tile(471,top+81,338,42);
        CenterText(640,top+92,run.notice,fminf(18.f,320.f*18/MeasureTextEx(uiFont,run.notice,18,1).x),teal);
        Meter(490,top+119,300,run.noticeTime/2.4f,teal);
    }
    if (run.temp<34 || run.energy<18)
    {
        Color warning=run.temp<34?accents[1]:accents[2];
        warning=Fade(warning,.23f+.09f*sinf(run.seconds*4));
        DrawRectangleGradientV(0,GetScreenHeight()-95,GetScreenWidth(),95,Fade(warning,0),warning);
    }
}
