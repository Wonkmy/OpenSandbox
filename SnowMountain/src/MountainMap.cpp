#include "MountainMap.h"
#include "Controls.h"
#include "Climb.h"
#include "Multiplayer.h"
#include "ResourcePack.h"
#include "ClimbSession.h"
#include "Landscape.h"
#include "MountainMesh.h"
#include "TerrainCache.h"
#include "MountainUI.h"
#include "Wind.h"
#include "raymath.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

struct MountainMap
{
    Texture2D image{};
    Rectangle bounds{};
    Vector2 origin{}; // 裁剪后左上角的世界 x、z，以米为单位。
    int area=0;
    Vector2 summit{};
    int id=-1;
};
static MountainMap maps[5];
// 单独缓存当前山的攀登图，选山预览仍保留完整分区和峰标。
static MountainMap fieldMap;

// 迷雾按世界坐标记录，和地图窗口、缩放以及个人标记无关。
static constexpr int fogCell=4;
static constexpr Color mapBackground={17,39,54,255};
struct MapExploration
{
    Rectangle region{};
    int cols=0,rows=0,lastX=-100,lastZ=-100;
    std::vector<unsigned char> revealed;
    Texture2D mask{};
    std::string path,header;
    bool changed=false,redraw=true;
    double nextSave=0;
};
static MapExploration fog;

// 保留原地图网格原点的对齐方式，自由雕刻扩大的外轮廓按整格扩展。
static Rectangle FieldBounds()
{
    Rectangle r=MountainBounds(mountain),b=SurfaceBounds();
    float x=r.x-fogCell*ceilf(fmaxf(0,r.x-b.x)/fogCell);
    float z=r.y-fogCell*ceilf(fmaxf(0,r.y-b.y)/fogCell);
    return {x,z,ceilf(fmaxf(r.x+r.width,b.x+b.width)-x),ceilf(fmaxf(r.y+r.height,b.y+b.height)-z)};
}

void BeginMapExploration()
{
    fog.region=FieldBounds();
    fog.cols=int(ceilf(fog.region.width/fogCell));
    fog.rows=int(ceilf(fog.region.height/fogCell));
    fog.revealed.assign(fog.cols*fog.rows,0);
    // 试玩没有存档路径，既不继承也不写入正式探索记录。
    if (run.trial || multiplayer) { fog.path.clear(); return; }
    fog.path=TextFormat(SNOW_SAVE("exploration_%02d.bin"),mountain+1);
    fog.header=TextFormat("Map1 %d %d %d %d %d",int(fog.region.x),int(fog.region.y),fog.cols,fog.rows,fogCell);
    fog.nextSave=GetTime()+15;
    std::ifstream file(fog.path,std::ios::binary);
    std::string header;
    if (!std::getline(file,header)) { return; }
    if (header==fog.header)
    {
        file.read(reinterpret_cast<char*>(fog.revealed.data()),fog.revealed.size());
        if (!file) { std::fill(fog.revealed.begin(),fog.revealed.end(),0); }
    }
    else
    {
        // 改模导致地图尺寸变化时，按世界坐标迁移旧探索记录。
        std::istringstream fields(header);
        std::string tag;
        int x,z,cols,rows,cell;
        if (!(fields>>tag>>x>>z>>cols>>rows>>cell) || tag!="Map1" || cell!=fogCell ||
            cols<=0 || rows<=0 || cols>16384 || rows>16384) { return; }
        std::vector<unsigned char> row(cols);
        for (int j=0;j<rows;j++)
        {
            if (!file.read(reinterpret_cast<char*>(row.data()),cols)) { break; }
            int tz=j+(z-int(fog.region.y))/cell;
            if (tz<0 || tz>=fog.rows) { continue; }
            for (int i=0;i<cols;i++)
            {
                int tx=i+(x-int(fog.region.x))/cell;
                if (tx>=0 && tx<fog.cols) { fog.revealed[tz*fog.cols+tx]=row[i]; }
            }
        }
    }
}

void SaveMapExploration()
{
    if (!fog.changed || fog.path.empty()) { return; }
    fog.nextSave=GetTime()+15;
    // 先写临时文件，避免中途退出破坏上一次的探索记录。
    std::string temp=fog.path+".tmp";
    std::ofstream file(temp,std::ios::binary);
    file<<fog.header<<'\n';
    file.write(reinterpret_cast<const char*>(fog.revealed.data()),fog.revealed.size());
    file.close();
    std::error_code error;
    if (file) { std::filesystem::rename(temp,fog.path,error); }
    if (!file || error)
    {
        TraceLog(LOG_WARNING,"Cannot save map exploration: %s",fog.path.c_str());
        return;
    }
    fog.changed=false;
}

void EndMapExploration()
{
    SaveMapExploration();
    if (fog.mask.id) { UnloadTexture(fog.mask); }
    fog={};
    // 回到选山时沿用已测绘的二维投影，菜单不提前加载三维场景。
    if (fieldMap.image.id && fieldMap.id>=0)
    {
        auto& preview=maps[fieldMap.id];
        if (preview.image.id) { UnloadTexture(preview.image); }
        preview=fieldMap;
        fieldMap={};
    }
}

void ExploreMap(float x,float z)
{
    if (fog.revealed.empty()) { return; }
    int cx=int(floorf((x-fog.region.x)/fogCell)),cz=int(floorf((z-fog.region.y)/fogCell));
    if (cx==fog.lastX && cz==fog.lastZ) { return; }
    fog.lastX=cx; fog.lastZ=cz;
    // 每次只揭开落脚点周围约 28 米，最外侧 8 米渐变。传送不连接两点。
    constexpr int radius=28/fogCell;
    for (int j=std::max(0,cz-radius);j<=std::min(fog.rows-1,cz+radius);j++)
    {
        for (int i=std::max(0,cx-radius);i<=std::min(fog.cols-1,cx+radius);i++)
        {
            auto& value=fog.revealed[j*fog.cols+i];
            if (value==255) { continue; }
            float distance=hypotf(float(i-cx),float(j-cz))*fogCell;
            auto clear=static_cast<unsigned char>(255.f*(1.f-Smooth(20,28,distance)));
            if (clear>value)
            {
                value=clear;
                fog.changed=fog.redraw=true;
            }
        }
    }
    if (fog.changed && !fog.path.empty() && GetTime()>=fog.nextSave) { SaveMapExploration(); }
}

// 仅开图且探索范围改变时上传遮罩，不在行走时生成纹理。
static void UpdateMapMask()
{
    if (!fog.redraw || fog.revealed.empty()) { return; }
    std::vector<Color> pixels(fog.revealed.size(),mapBackground);
    for (size_t i=0;i<pixels.size();i++) { pixels[i].a=static_cast<unsigned char>(255-fog.revealed[i]); }
    if (fog.mask.id) { UpdateTexture(fog.mask,pixels.data()); }
    else
    {
        Image image{pixels.data(),fog.cols,fog.rows,1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
        fog.mask=LoadTextureFromImage(image);
        if (!fog.mask.id) { return; }
        SetTextureFilter(fog.mask,TEXTURE_FILTER_BILINEAR);
        SetTextureWrap(fog.mask,TEXTURE_WRAP_CLAMP);
    }
    fog.redraw=false;
}

// 分区颜色沿用各山的植被、岩层和积雪色调。
static Color BandColor(int id,int band)
{
    constexpr Color low[]={{33,99,87,255},{61,107,85,255},{120,70,53,255},{111,66,70,255},{38,75,107,255}};
    constexpr Color mid[]={{119,174,128,255},{140,184,146,255},{219,152,98,255},{222,152,90,255},{100,166,195,255}};
    if (band<=3) { return ColorLerp(low[id],mid[id],band/3.f); }
    return ColorLerp(mid[id],{224,241,250,255},(band-3)/4.f);
}

static void UploadMap(MountainMap& map,Image image)
{
    if (map.image.id) { UnloadTexture(map.image); }
    map.image=LoadTextureFromImage(image);
    UnloadImage(image);
    if (map.image.id)
    {
        GenTextureMipmaps(&map.image);
        SetTextureFilter(map.image,TEXTURE_FILTER_TRILINEAR);
        SetTextureWrap(map.image,TEXTURE_WRAP_CLAMP);
    }
}

#ifdef SNOW_TERRAIN_IO
bool TransferFieldMap(TerrainIO& io)
{
    // 只存地表投影，个人迷雾、标记和朝向在游戏中照常叠加。
    auto& map=fieldMap;
    if (!io.Field(map.area) || !io.Field(map.bounds) || !io.Field(map.origin) || map.area<=0) { return false; }
    Rectangle region=FieldBounds();
    int width=int(region.width),height=int(region.height);
    size_t bytes=size_t(width)*height*sizeof(Color);
    if (width<=0 || height<=0 || bytes>INT_MAX || (io.reading && bytes>io.remaining)) { return false; }
    if (io.reading)
    {
        Image image=GenImageColor(width,height,BLANK);
        if (!image.data) { return false; }
        if (!io.Block(image.data,bytes)) { UnloadImage(image); return false; }
        map.id=mountain;
        map.summit={summitPoint.x,summitPoint.z};
        UploadMap(map,image);
        return map.image.id!=0;
    }
    if (!map.image.id || map.image.width!=width || map.image.height!=height) { return false; }
    Image image=LoadImageFromTexture(map.image);
    bool saved=image.data && image.format==PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 && io.Block(image.data,bytes);
    UnloadImage(image);
    return saved;
}
#endif

static void BuildMap(int id,bool loaded=false)
{
    auto& map=loaded?fieldMap:maps[id];
    const int length=int(profiles[id].length);
#if 0 // 旧图只量到峰旗，漏掉了山麓、背坡和外围的支峰。
    // 外坡最大半宽为 94 + 9 + 17 米。按每一行的实际偏移取图幅。
    float west=0,east=0;
    for (int row=0;row<length;row++)
    {
        float center=MassifOffset(id,startZ-length+row+.5f);
        west=fminf(west,center-120);
        east=fmaxf(east,center+120);
    }
    west=floorf(west);
    int width=int(ceilf(east)-west);
    Image image=GenImageColor(width,length,BLANK);
#endif
    Rectangle region=loaded?FieldBounds():MountainBounds(id);
    float west=region.x,north=region.y;
    int width=int(region.width),height=int(region.height);
    Image image=GenImageColor(width,height,BLANK);
    if (!image.data) { return; }
    auto* pixels=static_cast<Color*>(image.data);

    // 只取几十米范围内的平均海拔。图上不绘制步道、坡度、可通行性或交互物。
    // 攀登中只看大范围高低起伏，避免最亮的一小圈直接暴露峰旗位置。
    // constexpr int cell=20;
    const int cell=loaded?40:20;
    const int radius=cell/2;
    int cols=width/cell+2,rows=height/cell+2;
    std::vector<float> heights(cols*rows);
    // 初次选山仍然只生成二维概览。进山后，海拔分区从已加载的实际地表重新采样。
    auto sample=[&](float x,float z)
    {
        float y=loaded?Height(x,z):Height(x,z,id);
        return y==noGround?0.f:y;
    };
    map.id=id;
    map.summit=loaded?Vector2{summitPoint.x,summitPoint.z}:Vector2{summitX[id],startZ-length};
    float base=loaded?baseElevation:sample(0,startZ);
    float rise=fmaxf(1,(loaded?summitPoint.y:sample(map.summit.x,map.summit.y))-base);
    for (int j=0;j<rows;j++)
    {
        for (int i=0;i<cols;i++)
        {
            float total=0;
            for (int dy=-radius;dy<=radius;dy+=radius)
            {
                float z=north+j*cell+dy;
                for (int dx=-radius;dx<=radius;dx+=radius)
                {
                    total+=sample(west+i*cell+dx,z);
                }
            }
            heights[j*cols+i]=Clamp((total/9-base)/rise,0,1);
        }
    }

    // 一像素对应一平方米。支峰交叠处只统计一次，空谷不补齐。
    Color bands[8];
    for (int i=0;i<8;i++) { bands[i]=BandColor(id,loaded?i/2*2:i); }
    int first=width,last=0,top=height,bottom=0;
    map.area=0;
    for (int row=0;row<height;row++)
    {
        float s=startZ-north-row-.5f;
        float fy=(row%cell+.5f)/cell;
        float inset=0;
        for (int col=0;col<width;col++)
        {
            float x=west+col+.5f;
            // 原 inset=MountainRim(id,x,s,t)-fabsf(x-center) 只能画单条山脊。
            // 远离轮廓时复用相邻采样，靠近边缘逐米取值，五张图仅首次生成。
            if (loaded && HasMountainMesh())
            {
                // 攀登图只显示露天投影，不画洞内通路和上下层连接关系。
                inset=OnMountain(x,startZ-s,0)?2.f:-1.f;
            }
            else if (col%4==0 || fabsf(inset)<14) { inset=MountainInset(id,x,s); }
            if (inset<0) { continue; }
            map.area++;
            first=std::min(first,col);
            last=std::max(last,col);
            top=std::min(top,row);
            bottom=std::max(bottom,row);
            float fx=(col%cell+.5f)/cell;
            int k=row/cell*cols+col/cell;
            float altitude=Lerp(Lerp(heights[k],heights[k+1],fx),
                                Lerp(heights[k+cols],heights[k+cols+1],fx),fy);
            Color tint=bands[std::min(7,int(altitude*8))];
            if (inset<1.1f) { tint=ColorLerp(tint,paper,.55f); }
            pixels[row*width+col]=tint;
        }
    }
    if (!map.area) { UnloadImage(image); return; }
    // map.peakX=summitX[id]-west-first; // 原版峰旗始终在图的上边沿。
    map.bounds={float(first),float(top),float(last-first+1),float(bottom-top+1)};
    map.origin={west+first,north+top};
    UploadMap(map,image);
}

void RefreshMountainMap()
{
    if (fieldMap.image.id) { UnloadTexture(fieldMap.image); }
    fieldMap={};
    BuildMap(mountain,true);
}

int MountainMapArea(int id)
{
    return maps[id].area;
}

float MountainMapDepth(int id)
{
    return maps[id].bounds.height;
}

void UnloadMountainMaps()
{
    EndMapExploration();
    if (fieldMap.image.id) { UnloadTexture(fieldMap.image); }
    fieldMap={};
    for (auto& map:maps)
    {
        if (map.image.id) { UnloadTexture(map.image); }
        map={};
    }
}

bool DrawMapBadge(int id,float x,float y,bool interactive)
{
    const auto& map=maps[id];
    if (!map.area) { BuildMap(id); }
    // 缩略图、文案和展开箭头共用点击区，打开详情不改变已选山脉。
    constexpr float width=112,height=36;
    Rectangle button=RectUI(x,y,width,height);
    bool hover=interactive && UIHit(button);
    DrawInk(Ink::Brush,x-1,y,width+2,height,hover?Color{35,76,75,255}:Color{9,29,34,220});
    if (hover) { DrawInk(Ink::Frame,x,y,width,height,ivory); }
    if (map.image.id)
    {
        float scale=fminf(22/map.bounds.width,24/map.bounds.height);
        float w=map.bounds.width*scale,h=map.bounds.height*scale;
        DrawTexturePro(map.image,map.bounds,RectUI(x+16-w*.5f,y+18-h*.5f,w,h),{0,0},0,WHITE);
    }
    // 原“地图”容易被当成静态标签，改为明确的操作提示。
    CenterText(x+60,y+10,"查看详情",16,paper);
    Color arrow=hover?apricot:sage;
    Vector2 tip=UIPos(x+103,y+14);
    StrokeUI(UIPos(x+94,y+23),tip,2*scaleUI,arrow);
    StrokeUI(UIPos(x+95,y+14),tip,2*scaleUI,arrow);
    StrokeUI(tip,UIPos(x+103,y+22),2*scaleUI,arrow);
    if (hover && MenuClick()) { uiClick.store(true); return true; }
    return false;
}

bool DrawMountainMap(int id,const ClimbSession* play)
{
    const auto& map=play?fieldMap:maps[id];
    if (!map.area) { BuildMap(id,play!=nullptr); }
    const auto& route=routes[id];
    DrawRectangle(0,0,GetScreenWidth(),GetScreenHeight(),{4,12,22,192});
    if (frontMenu)
    {
        MenuPanel(183,69,914,582,Banner::Survey,145,.21f);
        DrawInk(Ink::Frame,203,89,498,542,Fade(sage,.72f));
    }
    else
    {
        Box(183,69,914,582,ink);
        DrawBanner(Banner::Survey,713,88,360,120,.11f);
    }
    Rectangle frame=RectUI(207,93,490,534);
    DrawRectangleRec(frame,mapBackground);
    DrawRectangleLinesEx(frame,scaleUI,Fade(muted,.35f));
    if (play) { UpdateMapMask(); }
    // 遮罩不可用时也不显示未探索的地形。
    if (map.image.id && (!play || fog.mask.id))
    {
        // 北向上，横纵使用相同米制比例。峰标只标位置，不连接出发点。
        float west=map.origin.x,north=map.origin.y;
        float east=west+map.bounds.width,south=north+map.bounds.height;
        // 允许走到山体投影之外。必要时扩展图幅，不能把玩家或标记吸附到边界。
        if (play)
        {
            west=fminf(west,play->x); east=fmaxf(east,play->x);
            north=fminf(north,play->z); south=fmaxf(south,play->z);
            const auto& marksHere=CurrentMarks();
            for (const Marker& mark:marksHere)
            {
                west=fminf(west,mark.x); east=fmaxf(east,mark.x);
                north=fminf(north,mark.z); south=fmaxf(south,mark.z);
            }
        }
        float scale=fminf(384/(east-west),410/(south-north));
        auto project=[&](float x,float z) {
            return Vector2{452+(x-(west+east)*.5f)*scale,353+(z-(north+south)*.5f)*scale};
        };
        float w=map.bounds.width*scale,h=map.bounds.height*scale;
        Vector2 corner=project(map.origin.x,map.origin.y);
        Rectangle dest=RectUI(corner.x,corner.y,w,h);
        DrawTexturePro(map.image,map.bounds,dest,{0,0},0,WHITE);
        if (play)
        {
            // 与底图使用相同的裁剪原点。网格、玩家箭头和个人标记画在遮罩上方。
            Rectangle src={map.bounds.x/fogCell,map.bounds.y/fogCell,map.bounds.width/fogCell,map.bounds.height/fogCell};
            DrawTexturePro(fog.mask,src,dest,{0,0},0,WHITE);
        }
        float grid=50*scale;
        for (float x=452-std::floor(244/grid)*grid;x<696;x+=grid)
        {
            StrokeUI(UIPos(x,94),UIPos(x,626),scaleUI,Fade(paper,.09f));
        }
        for (float y=353-std::floor(259/grid)*grid;y<626;y+=grid)
        {
            StrokeUI(UIPos(208,y),UIPos(696,y),scaleUI,Fade(paper,.09f));
        }
        // 精确峰标只在选山时展示，不能和玩家朝向同时出现在全山图上。
        if (!play)
        {
            Vector2 peak=project(map.summit.x,map.summit.y);
            DrawCircleV(UIPos(peak.x,peak.y),12*scaleUI,ink);
            DrawTriangle(UIPos(peak.x,peak.y-8),UIPos(peak.x-7,peak.y+5),UIPos(peak.x+7,peak.y+5),gold);
            Box(peak.x-24,peak.y-39,48,23,ink);
            CenterText(peak.x,peak.y-37,"峰顶",17,gold);
        }
        else
        {
            // 只读本山个人标记，试玩时 CurrentMarks 只返回当次的临时标记。
            Vector2 here=project(play->x,play->z);
            const auto& marksHere=CurrentMarks();
            int hover=-1;
            Vector2 mouse=MenuPointer();
            float closest=100*scaleUI*scaleUI;
            for (int i=0;i<int(marksHere.size());i++)
            {
                const auto& mark=marksHere[i];
                Vector2 p=project(mark.x,mark.z);
                Vector2 center=UIPos(p.x,p.y);
                float r=Vector2DistanceSqr(p,here)<144?14.f:6.f;
                // 空心标记保留底下的地形和相邻标记。悬停编号与 G 列表一致。
                DrawRing(center,(r-4)*scaleUI,(r+1.5f)*scaleUI,0,360,24,ink);
                DrawRing(center,(r-2.5f)*scaleUI,r*scaleUI,0,360,24,teal);
                float distance=Vector2DistanceSqr(mouse,center);
                if (distance<closest) { closest=distance; hover=i; }
            }
            // 大山的图幅比例小，避免位置箭头完全盖住起点已探索的区域。
            float arrowScale=Clamp(scale*1.5f,.55f,1.f);
            // 与右上角小地图共用相机的水平朝向，视角俯仰不会改变箭头。
            auto at=[&](float forward,float side) {
                forward*=arrowScale;
                side*=arrowScale;
                return UIPos(here.x+forward*play->flat.x-side*play->flat.z,
                             here.y+forward*play->flat.z+side*play->flat.x);
            };
            DrawCircleV(at(0,0),10*scaleUI*arrowScale,ink);
            DrawTriangle(at(16,0),at(-9,-10),at(-9,10),ink);
            DrawTriangle(at(13,0),at(-7,-7),at(-7,7),paper);
            DrawTriangle(at(8,0),at(-5,-4),at(-5,4),teal);
            if (hover>=0)
            {
                Vector2 p=project(marksHere[hover].x,marksHere[hover].z);
                Box(p.x-41,p.y-42,82,23,ink);
                CenterText(p.x,p.y-40,TextFormat("标记 %02d",hover+1),16,teal);
            }
        }
        CenterText(242,112,"N",20,paper);
        DrawTriangle(UIPos(242,138),UIPos(231,169),UIPos(242,162),paper);
        DrawTriangle(UIPos(242,138),UIPos(242,162),UIPos(253,169),teal);
        for (int i=0;i<4;i++)
        {
            DrawRectangleRec(RectUI(232+i*25*scale,588,25*scale,6),i%2?teal:paper);
        }
        Label(232,597,"0",15,paper);
        CenterText(232+100*scale,597,"100 m",15,paper);
        Label(558,591,"每格 50 m",17,muted);
    }
    else { CenterText(452,344,"地图暂不可用",22,muted); }

    Label(737,112,TextFormat("0%d    /    山脉平面图",id+1),19,teal);
    if (frontMenu) { DrawMenuHeading(735,147,route.name,42); }
    else { Label(735,147,route.name,42,paper); }
    Box(738,211,312,1,Fade(muted,.25f));
    Label(738,234,"主山体占地",18,muted);
    Label(738,262,TextFormat("约 %d m²",map.area),30,paper);
    Label(738,304,"全山水平投影   /   1 单位 = 1 米",15,muted);
    if (play)
    {
        Label(738,357,"当前海拔",18,muted);
        Label(738,385,TextFormat("%.0f m",run.alt),28,gold);
        Label(738,421,multiplayer?"探索仅本房间有效":run.trial?"试玩探索仅本次有效":"峰顶方位请使用引导仪查看",16,muted);
    }
    else
    {
        Label(738,357,"峰顶方位    /    相对出发点",18,muted);
        float angle=atan2f(map.summit.x,startZ-map.summit.y)*RAD2DEG;
        if (fabsf(angle)<=90) { Label(738,385,TextFormat("北偏%s %.1f°",angle<0?"西":"东",fabsf(angle)),28,gold); }
        else { Label(738,385,TextFormat("方位 %.1f°",angle<0?angle+360:angle),28,gold); }
        // 单人和多人都在详情里查看地形参数。
        Label(738,421,TextFormat("纵深 %.0f m     峰顶 %.0f°C",MountainMapDepth(id),profiles[id].topTemp),17,muted);
    }
    Label(738,454,"海拔分区",18,muted);
    if (play)
    {
        Box(882,456,20,14,mapBackground);
        DrawRectangleLinesEx(RectUI(882,456,20,14),scaleUI,Fade(muted,.45f));
        Label(910,454,"未探索",16,muted);
    }
    int step=play?2:1;
    for (int i=0;i<8;i+=step) { DrawRectangleRec(RectUI(738+i*39,484,39*step-1,10),BandColor(id,i)); }
    Label(738,503,"0 m",17,muted);
    CenterText(894,503,TextFormat("%d m",route.peak/2),17,muted);
    const char* altitude=TextFormat("峰顶 %d m",route.peak);
    Label(1049-MeasureTextEx(uiFont,altitude,18,1).x,502,altitude,18,paper);
    if (play)
    {
        DrawTriangle(UIPos(749,533),UIPos(741,549),UIPos(757,549),paper);
        Label(766,532,"我的位置",17,paper);
        DrawCircleV(UIPos(900,542),6*scaleUI,teal);
        DrawCircleV(UIPos(900,542),3.5f*scaleUI,ink);
        Label(917,532,TextFormat("我的标记  %d",int(CurrentMarks().size())),17,paper);
    }
    const char* close=play?TextFormat("继续攀登    %s / %s",Shortcut(ActMap),Shortcut(ActBack)):TextFormat("返回选山    %s",Shortcut(ActBack));
    return Button(738,567,312,55,close) || MenuBack() || IsMouseButtonPressed(MOUSE_BUTTON_RIGHT);
}
