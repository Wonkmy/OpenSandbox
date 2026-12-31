#include "MountainUI.h"
#include "Gestures.h"
#include "ResourcePack.h"
#include "Climb.h"
#include "rlgl.h"
#include <algorithm>
#include <cmath>
#include <vector>
// NanoSVG 以可写缓冲区解析 SVG，不保留对原文件的引用。

// 只在这个编译单元展开 NanoSVG，游戏循环只绘制缓存后的纹理。
#define NANOSVG_IMPLEMENTATION
#include "vendor/nanosvg/nanosvg.h"
#define NANOSVGRAST_IMPLEMENTATION
#include "vendor/nanosvg/nanosvgrast.h"

bool frontMenu=false;
namespace
{
Texture2D landscape{},strokes{},emblems{},margins{},prints[5]{};
Texture2D gestures{};
Font headings{};
Texture2D fullPrint{};
int fullPrintId=-1;
int density=0;
constexpr const char* sheets[]={"ui_mist.svg","ui_alps.svg","ui_spires.svg","ui_lake.svg","ui_summit.svg"};

Texture2D Raster(NSVGrasterizer* raster,const char* file,int scale,bool grain,bool whiteMask=false)
{
#ifdef SNOW_PACKED_TERRAIN
    auto data=ReadResource(file);
    if (data.empty()) { return {}; }
    data.push_back(0);
    NSVGimage* drawing=nsvgParse(reinterpret_cast<char*>(data.data()),"px",96);
#else
    char* text=LoadFileText(file);
    if (!text) { return {}; }
    NSVGimage* drawing=nsvgParse(text,"px",96);
    UnloadFileText(text);
#endif
    if (!drawing) { return {}; }
    int w=int(drawing->width*scale),h=int(drawing->height*scale);
    if (w<1 || h<1 || w>8192 || h>8192) { nsvgDelete(drawing); return {}; }
    std::vector<unsigned char> pixels(size_t(w)*h*4);
    nsvgRasterize(raster,drawing,0,0,float(scale),pixels.data(),w,h,4*w);
    nsvgDelete(drawing);
    // 白色线稿只用透明度记录笔画，透明区的黑色不能参与缩图，否则细线会变暗、断开。
    if (whiteMask)
    {
        for (size_t i=0;i<pixels.size();i+=4) { pixels[i]=pixels[i+1]=pixels[i+2]=255; }
    }
    if (grain)
    {
        // 固定的细纸纹，只处理插画，不污染透明边缘、字形或游戏随机序列。
        unsigned seed=7129;
        for (size_t p=0;p<pixels.size();p+=4)
        {
            seed=1664525u*seed+1013904223u;
            int grainValue=int(seed>>28)-7;
            for (int i=0;i<3;i++) { pixels[p+i]=(unsigned char)std::clamp(int(pixels[p+i])+grainValue,0,255); }
        }
    }
    Image image{pixels.data(),w,h,1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
    Texture2D tex=LoadTextureFromImage(image);
    if (tex.id)
    {
        SetTextureWrap(tex,TEXTURE_WRAP_CLAMP);
        GenTextureMipmaps(&tex);
        SetTextureFilter(tex,TEXTURE_FILTER_TRILINEAR);
        if (whiteMask) { rlTextureParameters(tex.id,RL_TEXTURE_MIPMAP_BIAS_RATIO,-30); }
    }
    return tex;
}

void LoadHeadings()
{
    // 只为较大的标题保留高分辨率字形，避免为全部汉字建立超大图集。
    std::vector<int> codes;
    for (char32_t c:U"雪境之巅雾杉峰银脊山星落沉月岭天穹基地补给站试玩出发背包自定义形象选择区域游戏服设置攀登手册探险记装备升级摄影图鉴多人相单模式开始当前无可用服务器正在检测进入房间连接中断重连零一二三四五0123456789")
    {
        if (c && std::find(codes.begin(),codes.end(),int(c))==codes.end()) { codes.push_back(int(c)); }
    }
#ifdef SNOW_PACKED_TERRAIN
    auto data=ReadResource("Summit.ttf");
    if (!data.empty()) { headings=LoadFontFromMemory(".ttf",data.data(),int(data.size()),168,codes.data(),int(codes.size())); }
#else
    headings=LoadFontEx("Summit.ttf",168,codes.data(),int(codes.size()));
#endif
    if (headings.texture.id==GetFontDefault().texture.id) { headings={}; }
    if (headings.texture.id)
    {
        GenTextureMipmaps(&headings.texture);
        SetTextureFilter(headings.texture,TEXTURE_FILTER_TRILINEAR);
    }
}

// 背景与卡面等比裁切，宽屏不拉伸山体。
void Cover(Texture2D image,Rectangle dst,Color tint)
{
    if (!image.id || dst.height<=0 || dst.width<=0) { return; }
    float scale=std::max(dst.width/image.width,dst.height/image.height);
    float w=dst.width/scale,h=dst.height/scale;
    DrawTexturePro(image,{(image.width-w)*.5f,(image.height-h)*.5f,w,h},dst,{},0,tint);
}
}

void ReleaseLoadingPrint()
{
    if (fullPrint.id) { UnloadTexture(fullPrint); fullPrint={}; }
    fullPrintId=-1;
}

Texture2D GestureSheet() { return gestures; }

void PrepareMenuImages()
{
    // 加载中途失败返回大厅时，同样释放临时横幅。
    if (fullPrintId>=0) { ReleaseLoadingPrint(); }
    // 仅在窗口跨越分辨率档位时提高精度。缩窗复用已有 mipmap，不反复读盘。
    int wanted=std::clamp(int(std::ceil(std::max(GetScreenWidth()/1280.f,GetScreenHeight()/720.f))),1,4);
    if (wanted<=density) { return; }
    NSVGrasterizer* raster=nsvgCreateRasterizer();
    if (!raster) { return; }
    auto load=[&](Texture2D& dst,const char* file,int factor,bool grain,bool whiteMask=false)
    {
        Texture2D replacement=Raster(raster,file,factor,grain,whiteMask);
        if (replacement.id)
        {
            if (dst.id) { UnloadTexture(dst); }
            dst=replacement;
        }
        else { TraceLog(LOG_WARNING,"Menu illustration unavailable: %s",file); }
    };
    if (!density)
    {
        LoadHeadings();
        load(strokes,"ui_ink.svg",4,false,true);
        load(emblems,"ui_emblems.svg",4,false,true);
        load(gestures,"ui_gestures.svg",4,false);
        load(margins,"ui_margins.svg",4,false);
    }
    load(landscape,"ui_ridge.svg",wanted,true);
    if (!density || wanted>2)
    {
        for (int i=0;i<5;i++) { load(prints[i],sheets[i],std::max(2,wanted),true); }
    }
    nsvgDeleteRasterizer(raster);
    density=wanted;
}

void FreeMenuImages()
{
    ReleaseLoadingPrint();
    if (headings.texture.id) { UnloadFont(headings); headings={}; }
    auto release=[](Texture2D& t){ if (t.id) { UnloadTexture(t); t={}; } };
    release(landscape);
    release(strokes);
    release(emblems);
    release(gestures);
    release(margins);
    for (auto& t:prints) { release(t); }
    density=0;
}

void DrawMenuHeading(float x,float y,const char* title,float size,Color color)
{
    if (!frontMenu || !headings.texture.id) { Label(x,y,title,size,color); return; }
    // 正式版字体为子集，联机专有字缺失时回退到当前界面字体。
    for (const char* p=title;*p;)
    {
        int bytes=0;
        int ch=GetCodepointNext(p,&bytes);
        if (GetGlyphInfo(headings,ch).value!=ch) { Label(x,y,title,size,color); return; }
        p+=bytes;
    }
    Vector2 p=UIPos(x,y);
    DrawTextEx(headings,title,{roundf(p.x),roundf(p.y)},size*scaleUI,scaleUI,color);
}

void DrawMenuBackdrop()
{
    Cover(landscape,{0,0,float(GetScreenWidth()),float(GetScreenHeight())},WHITE);
}

void DrawPrint(int id,Rectangle dest,Color color)
{
    Cover(prints[id],dest,color);
}

void DrawMargin(Banner art,float x,float y,float w,float h,float opacity)
{
    if (!margins.id || opacity<=0) { return; }
    float zoom=std::min(w/420,h/96);
    float band=margins.height*.25f;
    Rectangle src{0,int(art)*band,float(margins.width),band};
    Rectangle dst=RectUI(x+w-420*zoom,y+(h-96*zoom)*.5f,420*zoom,96*zoom);
    DrawTexturePro(margins,src,dst,{},0,Fade(sage,opacity));
}

Texture2D EmblemAtlas() { return emblems; }

void DrawEmblem(Emblem icon,float x,float y,float size,Color color)
{
    if (!emblems.id) { return; }
    int index=int(icon);
    float step=emblems.width*.25f;
    Rectangle src{(index%4)*step,(index/4)*step,step,step};
    Rectangle dst=RectUI(x,y,size,size);
    if (!frontMenu)
    {
        dst.x=roundf(dst.x); dst.y=roundf(dst.y);
        dst.width=dst.height=roundf(dst.width);
    }
    DrawTexturePro(emblems,src,dst,{},0,color);
}

void DrawInk(Ink layer,float x,float y,float w,float h,Color color)
{
    if (w<=0 || h<=0) { return; }
    Rectangle dst=RectUI(x,y,w,h);
    if (!strokes.id)
    {
        if (layer==Ink::Frame) { DrawRectangleLinesEx(dst,scaleUI,color); }
        else { DrawRectangleRec(dst,color); }
        return;
    }
    // 每一行是 256×80 的独立原画。四角保持等比，短控件先收角，再分配中段。
    // 所有切片复用同一组物理像素分界；不能对每块的宽高单独取整。
    float unit=strokes.width/256.f;
    float top=(int(layer)*80+4)*unit;
    // 单笔横线没有需要保留的边角，厚度只有几像素时仍沿用原始笔峰。
    if (layer==Ink::Line)
    {
        DrawTexturePro(strokes,{4*unit,top,248*unit,72*unit},dst,{},0,color);
        return;
    }
    float k=std::min({scaleUI,dst.width/36.f,dst.height/28.f});
    float dx=18*k,dy=14*k;
    float sx[]={4*unit,22*unit,234*unit,252*unit};
    float sy[]={top,top+14*unit,top+58*unit,top+72*unit};
    float px[]={dst.x,dst.x+dx,dst.x+dst.width-dx,dst.x+dst.width};
    float py[]={dst.y,dst.y+dy,dst.y+dst.height-dy,dst.y+dst.height};
    for (float& edge:px) { edge=std::round(edge); }
    for (float& edge:py) { edge=std::round(edge); }
    for (int j=0;j<3;j++) for (int i=0;i<3;i++)
    {
        if (px[i+1]<=px[i] || py[j+1]<=py[j]) { continue; }
        Rectangle src{sx[i],sy[j],sx[i+1]-sx[i],sy[j+1]-sy[j]};
        Rectangle part{px[i],py[j],px[i+1]-px[i],py[j+1]-py[j]};
        DrawTexturePro(strokes,src,part,{},0,color);
    }
}

void DrawLoadingPrint(int id,const char* name,int percent,bool startup)
{
    // 只用选中山脉的二维版画，进度按实际加载阶段传入。
    if (startup) { DrawMenuBackdrop(); }
    else
    {
        // 只为本次选择的山生成全屏尺寸的版画，避免将五张 4K 横幅常驻显存。
        if (fullPrintId!=id)
        {
            ReleaseLoadingPrint();
            fullPrintId=id;
            int zoom=std::clamp(int(std::ceil(std::max(GetScreenWidth()/480.f,GetScreenHeight()/300.f))),1,8);
            if (prints[id].width<480*zoom)
            {
                if (auto* raster=nsvgCreateRasterizer())
                {
                    fullPrint=Raster(raster,sheets[id],zoom,true);
                    nsvgDeleteRasterizer(raster);
                }
            }
        }
        Cover(fullPrint.id?fullPrint:prints[id],{0,0,float(GetScreenWidth()),float(GetScreenHeight())},WHITE);
    }
    DrawRectangleGradientV(0,0,GetScreenWidth(),GetScreenHeight(),{6,19,25,15},{5,17,21,244});
    DrawEmblem(Emblem::Crest,82,415,76,ivory);
    DrawMenuHeading(83,497,name,55);
    if (!startup) { Label(87,561,TextFormat("%d m",routes[id].peak),21,sage); }
#ifdef SNOW_PACKED_TERRAIN
    const char* stage=percent<20?"正在加载材质":percent<89?"正在加载山体":"正在加载光照";
#else
    const char* stage=percent<20?"正在加载材质":percent<76?"正在生成山体":percent<89?"正在布置地物":"正在计算光照";
#endif
    Label(87,608,startup?"正在准备补给站":stage,18,ivory);
    CenterText(1164,600,TextFormat("%d%%",percent),25,apricot);
    DrawInk(Ink::Line,86,643,1108,7,Fade(ivory,.35f));
    if (percent>0) { DrawInk(Ink::Line,86,643,1108*percent*.01f,7,apricot); }
}
