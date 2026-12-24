#include "UiLayout.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iterator>

static const Color mint{95,241,220,255}, ink{10,26,40,255};
static int selected=-1, firstLayer=0;
static std::string fileName="demo.json", status="Ready";
static bool snap=true, preview=false, refresh=false;
static Texture2D reference{};
static float opacity=.4f;

static bool Button(float x,float y,float w,const char* s)
{
    return GuiButton({x,y,w,32},s)!=0;
}

// 编辑时使用独立缓冲，回车或失焦后再提交，允许暂时删空数字或 ID。
struct Field
{
    char buf[1024]{};
    bool editing=false;
    bool Edit(Rectangle r,const std::string& value)
    {
        if (!editing) { std::snprintf(buf,sizeof(buf),"%s",value.c_str()); }
        return UiTextBox(r,buf,sizeof(buf),&editing);
    }
};
static Field fields[16];

static void Select(int i)
{
    selected=i;
    for (auto& f:fields) { f.editing=false; }
}

static int Number(int key,float x,float y,const char* label,int value,int minValue,int maxValue)
{
    TextAt(x,y+6,label);
    auto& f=fields[key];
    if (f.Edit({x+44,y,84,32},std::to_string(value)))
    {
        char* end=nullptr;
        long n=std::strtol(f.buf,&end,10);
        if (end!=f.buf && !*end && n>=minValue && n<=maxValue) { return int(n); }
        status=TextFormat("Range: %d - %d",minValue,maxValue);
    }
    return value;
}

static void Properties(float x)
{
    TextAt(x,88,"组件属性",mint,21);
    if (selected<0) { TextAt(x,138,"请选择组件"); return; }
    auto& items=uiLayout.components;
    auto& c=items[selected];
    TextAt(x+160,90,c.type.c_str(),GOLD);
    auto edit=[&](int key,float y,const char* label,const std::string& value)
    {
        TextAt(x,y+6,label);
        return fields[key].Edit({x+84,y,192,32},value);
    };
    if (edit(0,130,"组件 ID",c.id))
    {
        std::string id=fields[0].buf;
        if (!UiValidId(id) || (c.id!=id && getCom(id))) { status="ID 无效或重复"; }
        else { c.id=id; status="ID: "+id; refresh=true; }
    }
    if (edit(1,172,"文字",c.text)) { c.text=fields[1].buf; refresh=true; }
    auto& r=c.rect;
    r.x=float(Number(2,x,220,"X",int(r.x),-100000,100000));
    r.y=float(Number(3,x+148,220,"Y",int(r.y),-100000,100000));
    r.width=float(Number(4,x,262,"宽",int(r.width),1,100000));
    r.height=float(Number(5,x+148,262,"高",int(r.height),1,100000));
    c.fontSize=Number(6,x,304,"字号",c.fontSize,1,500);
    c.slice=Number(7,x+148,304,"边距",c.slice,0,4096);
    if (edit(8,352,"颜色",TextFormat("#%08X",(unsigned)ColorToInt(c.color))) && !UiColor(fields[8].buf,c.color))
    { status="Use #RRGGBB or #RRGGBBAA"; }
    if (edit(9,394,"背景",TextFormat("#%08X",(unsigned)ColorToInt(c.background))) && !UiColor(fields[9].buf,c.background))
    { status="Use #RRGGBB or #RRGGBBAA"; }
    if (edit(10,436,"图片",c.image)) { c.image=fields[10].buf; }
    if (edit(11,478,"字体",c.font)) { c.font=fields[11].buf; }
    TextAt(x,523,"九宫格边距  0 = 无",mint,16);
    TextAt(x,548,"Shift + 拖入图片    /    TTF",mint,16);
    if (Button(x,588,132,"水平居中")) { r.x=roundf((uiLayout.width-r.width)/2); }
    if (Button(x+144,588,132,"垂直居中")) { r.y=roundf((uiLayout.height-r.height)/2); }
    if (Button(x,630,84,"上移") && selected+1<int(items.size()))
    {
        std::swap(items[selected],items[selected+1]);
        Select(selected+1);
    }
    if (Button(x+96,630,84,"下移") && selected>0)
    {
        std::swap(items[selected],items[selected-1]);
        Select(selected-1);
    }
    if (Button(x+192,630,84,"删除"))
    {
        items.erase(items.begin()+selected);
        Select(-1);
    }
}

static void Toolbox(float height)
{
    TextAt(20,88,"组件",mint,21);
    auto& items=uiLayout.components;
    for (int i=0;i<int(std::size(uiTypes));++i)
    {
        if (Button(20+104.f*(i%2),124+40.f*(i/2),96,uiTypes[i]))
        {
            UiComponent c;
            c.type=uiTypes[i];
            int n=1;
            do { c.id=c.type+std::to_string(n++); } while (getCom(c.id));
            if (i<2 || c.type=="CheckBox") { c.text=c.type; }
            if (c.type=="Panel" || c.type=="Image") { c.rect={0,0,240,160}; }
            if (c.type=="ListView") { c.text="One;Two;Three;Four;Five;Six"; c.rect.height=144; }
            if (c.type=="Slider") { c.value=.5f; c.rect.height=22; }
            c.rect.x=roundf((uiLayout.width-c.rect.width)/2);
            c.rect.y=roundf((uiLayout.height-c.rect.height)/2);
            items.push_back(c);
            Select(int(items.size())-1);
            firstLayer=0;
        }
    }
    TextAt(20,300,"图层",mint,21);
    int visible=int((height-534)/36);
    int count=int(items.size());
    if (CheckCollisionPointRec(GetMousePosition(),{18,330,204,float(visible*36)}))
    {
        firstLayer-=int(GetMouseWheelMove());
    }
    firstLayer=std::clamp(firstLayer,0,std::max(0,count-visible));
    for (int row=0;row<visible && row+firstLayer<count;++row)
    {
        int i=count-1-firstLayer-row;
        float y=334+36.f*row;
        if (Button(20,y,200,items[i].id.c_str())) { Select(i); }
        if (selected==i) { DrawRectangleLinesEx({20,y,200,32},2,GOLD); }
    }
    TextAt(20,height-196,"设计稿尺寸",mint);
    uiLayout.width=Number(12,20,height-166,"宽",uiLayout.width,1,100000);
    uiLayout.height=Number(13,20,height-126,"高",uiLayout.height,1,100000);
    GuiCheckBox({20,height-77,18,18},"吸附  8 px",&snap);
}

static void Canvas(Rectangle area)
{
    static float zoom=1;
    static Vector2 pan{},start{};
    static Rectangle before{};
    static bool drag=false,resize=false;
    auto& items=uiLayout.components;
    Vector2 m=GetMousePosition();
    bool inside=CheckCollisionPointRec(m,area);
    if (inside && !preview)
    {
        zoom=std::clamp(zoom*powf(1.12f,GetMouseWheelMove()),.25f,5.f);
        if (IsMouseButtonDown(MOUSE_BUTTON_RIGHT))
        {
            Vector2 d=GetMouseDelta();
            pan.x+=d.x; pan.y+=d.y;
        }
    }
    if (IsKeyPressed(KEY_HOME)) { zoom=1; pan={}; }
    float fit=std::min((area.width-44)/uiLayout.width,(area.height-44)/uiLayout.height);
    float k=fit*(preview ? 1 : zoom);
    float w=k*uiLayout.width,h=k*uiLayout.height;
    Rectangle canvas{area.x+(area.width-w)/2+(preview ? 0 : pan.x),
                     area.y+(area.height-h)/2+(preview ? 0 : pan.y),w,h};
    BeginScissorMode(int(area.x),int(area.y),int(area.width),int(area.height));
    DrawRectangleRec(canvas,ink);
    if (!preview && reference.id)
    {
        DrawTexturePro(reference,{0,0,float(reference.width),float(reference.height)},canvas,{},0,Fade(WHITE,opacity));
    }
    EndScissorMode();
    UiDrawCanvas(canvas,preview,area);
    BeginScissorMode(int(area.x),int(area.y),int(area.width),int(area.height));
    DrawRectangleLinesEx(canvas,1,Fade(mint,.5f));
    if (preview) { drag=false; EndScissorMode(); return; }

    // 从屏幕坐标还原成设计稿像素，缩放后拖动也写入同一套坐标。
    Vector2 p{(m.x-canvas.x)/k,(m.y-canvas.y)/k};
    if (inside && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
    {
        resize=false;
        if (selected>=0)
        {
            auto r=items[selected].rect;
            resize=fabsf(p.x-r.x-r.width)*k<9 && fabsf(p.y-r.y-r.height)*k<9;
        }
        if (!resize)
        {
            int hit=-1;
            for (int i=int(items.size())-1;i>=0;--i)
            {
                if (CheckCollisionPointRec(p,items[i].rect)) { hit=i; break; }
            }
            Select(hit);
        }
        drag=selected>=0;
        if (drag) { start=p; before=items[selected].rect; }
    }
    if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT) || selected<0) { drag=false; }
    if (selected>=0)
    {
        auto& r=items[selected].rect;
        if (drag && (p.x!=start.x || p.y!=start.y))
        {
            float step=snap && !IsKeyDown(KEY_LEFT_ALT) ? 8.f : 1.f;
            auto align=[&](float n) { return roundf(n/step)*step; };
            if (resize)
            {
                r.width=std::max(1.f,align(before.width+p.x-start.x));
                r.height=std::max(1.f,align(before.height+p.y-start.y));
            }
            else
            {
                r.x=align(before.x+p.x-start.x);
                r.y=align(before.y+p.y-start.y);
            }
        }
        Rectangle box{canvas.x+r.x*k,canvas.y+r.y*k,r.width*k,r.height*k};
        DrawRectangleLinesEx(box,2,mint);
        DrawRectangleRec({box.x+box.width-6,box.y+box.height-6,12,12},GOLD);
        DrawTextEx(uiFont,TextFormat("%.0f, %.0f    %.0f x %.0f",r.x,r.y,r.width,r.height),
                   {box.x,box.y-21},16,1,mint);
    }
    TextAt(area.x+12,area.y+8,TextFormat("%.0f%%    Home  /  FIT",k*100),mint,15);
    EndScissorMode();
}

static void OpenLayout(const std::string& path)
{
    if (!UiLoad(path)) { status=uiError; return; }
    fileName=path;
    Select(-1);
    firstLayer=0;
    preview=false;
    if (reference.id) { UnloadTexture(reference); reference={}; }
    status="Loaded: "+path;
}

static void DropFile(const std::string& path)
{
    if (IsFileExtension(path.c_str(),".json")) { OpenLayout(path); return; }
    bool font=IsFileExtension(path.c_str(),".ttf") || IsFileExtension(path.c_str(),".otf");
    if (font || IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT))
    {
        if (selected<0) { status="请先选择组件"; return; }
        namespace fs=std::filesystem;
        std::error_code ec;
        auto base=fs::absolute(fs::u8path(fileName),ec).parent_path();
        auto relative=fs::u8path(path).lexically_relative(base);
        auto name=relative.generic_u8string();
        std::string asset=relative.empty() ? path : std::string(name.begin(),name.end());
        auto& c=uiLayout.components[selected];
        if (font) { c.font=asset; }
        else { c.image=asset; }
        status=asset;
        return;
    }
    // 效果图只用于编辑对照，不写入游戏布局。
    Texture2D t=LoadTexture(path.c_str());
    if (!t.id) { status="Invalid image"; return; }
    if (reference.id) { UnloadTexture(reference); }
    reference=t;
    status=TextFormat("参考图  %d x %d",t.width,t.height);
}

int main()
{
    SetConfigFlags(FLAG_WINDOW_RESIZABLE);
    InitWindow(1320,820,"RayUi Editor");
    SetWindowMinSize(1100,740);
    SetTargetFPS(60);
    SetExitKey(KEY_NULL);
    if (!FileExists("demo.json")) { ChangeDirectory(TextFormat("%s../../../",GetApplicationDirectory())); }
    OpenLayout("demo.json");
    if (!uiFont.texture.id) { UiRefreshFonts(); }
    std::vector<UiComponent> backup;
    while (!WindowShouldClose())
    {
        if (refresh) { UiRefreshFonts(); refresh=false; }
        if (IsFileDropped())
        {
            FilePathList files=LoadDroppedFiles();
            if (!preview && files.count) { DropFile(files.paths[0]); }
            UnloadDroppedFiles(files);
        }
        float w=float(GetScreenWidth()),h=float(GetScreenHeight());
        bool open=false,create=false,removeReference=false;
        BeginDrawing();
        ClearBackground({5,15,25,255});
        if (!preview)
        {
            DrawRectangle(0,64,240,int(h)-64,ink);
            DrawRectangle(int(w)-316,64,316,int(h)-64,ink);
            Properties(w-296);
            Toolbox(h);
        }
        // 先处理属性输入再处理画布点击，避免切换组件时丢失编辑值。
        Rectangle area{240,64,w-556,h-102};
        Canvas(area);

        DrawRectangle(0,0,int(w),64,ink);
        TextAt(20,19,"RayUi",mint,26);
        if (!preview)
        {
            if (fields[14].Edit({120,16,252,32},fileName)) { fileName=fields[14].buf; }
            create=Button(384,16,76,"新建");
            open=Button(470,16,76,"打开");
            if (Button(556,16,76,"保存"))
            {
                if (!IsFileExtension(fileName.c_str(),".json")) { status="Use a .json file"; }
                else { status=UiSave(fileName) ? "已保存 "+fileName : uiError; }
            }
            TextAt(656,22,"参考图",mint);
            GuiSliderBar({728,24,110,16},nullptr,nullptr,&opacity,0,1);
            removeReference=Button(850,16,104,"移除");
        }
        else { TextAt(120,22,"预览    /    ESC",mint); }
        if (Button(w-124,16,104,preview ? "退出预览" : "预览") || (preview && IsKeyPressed(KEY_ESCAPE)))
        {
            // 预览中的输入、滑条等操作不改写设计稿。
            if (preview) { uiLayout.components=std::move(backup); }
            else { backup=uiLayout.components; }
            preview=!preview;
        }
        DrawRectangle(0,int(h)-38,int(w),38,{13,36,51,255});
        TextAt(18,h-28,status.c_str(),GOLD,16);
        TextAt(w-532,h-28,"拖入参考图 / JSON    |    Alt  1 px    |    Home  FIT",mint,16);
        EndDrawing();
        // 在本帧绘制提交之后再释放旧字体和贴图。
        if ((removeReference || create) && reference.id) { UnloadTexture(reference); reference={}; }
        if (create)
        {
            UiReleaseLayout();
            fileName="untitled.json";
            Select(-1);
            status="New";
        }
        if (open) { OpenLayout(fileName); }
    }
    if (reference.id) { UnloadTexture(reference); }
    UiReleaseLayout();
    UnloadUi();
    CloseWindow();
}
