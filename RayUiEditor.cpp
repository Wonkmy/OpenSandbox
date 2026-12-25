#include "UiLayout.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <iterator>

std::string PickUiAsset(void* owner,bool font);
std::string PickUiLayout(void* owner,bool save,const std::string& current);

static const Color mint{95,241,220,255}, ink{10,26,40,255};
static UiLayout editorLayout;
static int selected=-1, firstLayer=0;
static std::string fileName,windowTitle,status="Ready";
static bool saveShortcut=false;
static bool snap=true, preview=false, refresh=false;
static Texture2D reference{};
static float opacity=.4f;
static int picker=0; // 1 文字或图片颜色，2 背景色
static Color original{};
static Vector3 hsv{};
static float alpha=1;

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
        // 快捷键保存时先提交正在输入的属性，避免写入上一次的值。
        if (editing && saveShortcut) { editing=false; return true; }
        if (!editing) { std::snprintf(buf,sizeof(buf),"%s",value.c_str()); }
        return UiTextBox(r,buf,sizeof(buf),&editing);
    }
};
static Field fields[16];

static void Select(int i)
{
    picker=0;
    selected=i;
    for (auto& f:fields) { f.editing=false; }
}

static void Swatch(Rectangle r,Color color)
{
    // 棋盘底纹让透明色也能被看见。
    for (int y=0;y<int(r.height);y+=8)
    {
        for (int x=0;x<int(r.width);x+=8)
        {
            DrawRectangle(int(r.x)+x,int(r.y)+y,8,8,((x+y)/8)%2 ? GRAY : LIGHTGRAY);
        }
    }
    DrawRectangleRec(r,color);
    DrawRectangleLinesEx(r,1,CheckCollisionPointRec(GetMousePosition(),r) ? GOLD : mint);
}

static void ColorRow(float x,float y,const char* label,int key,Color& color)
{
    TextAt(x,y+6,label);
    Rectangle chip{x+84,y,48,32};
    Swatch(chip,color);
    auto& field=fields[7+key];
    if (field.Edit({x+140,y,136,32},TextFormat("#%08X",(unsigned)ColorToInt(color))) &&
        !UiColor(field.buf,color)) { status="Use #RRGGBB or #RRGGBBAA"; }
    // 松开后再展示色盘，避免打开色盘的同一次按压误改颜色。
    if (CheckCollisionPointRec(GetMousePosition(),chip) && IsMouseButtonReleased(MOUSE_BUTTON_LEFT))
    {
        picker=key;
        original=color;
        hsv=ColorToHSV(color);
        alpha=color.a/255.f;
    }
}

static void ColorEditor(float x,Color& color)
{
    TextAt(x,132,picker==1 ? "颜色" : "背景",mint);
    TextAt(x+136,132,TextFormat("#%08X",(unsigned)ColorToInt(color)));
    // 保留 HSV 状态，从黑白色开始调整也能独立选取色相。
    Vector3 old=hsv;
    GuiColorPickerHSV({x,174,244,218},nullptr,&hsv);
    if (old.x!=hsv.x || old.y!=hsv.y || old.z!=hsv.z)
    {
        color=ColorFromHSV(hsv.x,hsv.y,hsv.z);
    }
    TextAt(x,416,TextFormat("不透明度   %.0f%%",alpha*100));
    GuiColorBarAlpha({x,452,272,22},nullptr,&alpha);
    color.a=(unsigned char)roundf(alpha*255);
    TextAt(x,496,"原色");
    TextAt(x+144,496,"当前");
    Swatch({x,524,128,40},original);
    Swatch({x+144,524,128,40},color);
    if (Button(x,590,128,"取消") || IsKeyPressed(KEY_ESCAPE)) { color=original; picker=0; }
    if (Button(x+144,590,128,"应用")) { picker=0; }
}

static void AssetRow(float x,float y,bool font,std::string& path)
{
    TextAt(x,y+6,font ? "字体" : "图片");
    auto& field=fields[font ? 11 : 10];
    if (field.Edit({x+52,y,154,32},path)) { path=field.buf; refresh=true; }
    if (Button(x+212,y,64,"浏览"))
    {
        auto chosen=PickUiAsset(GetWindowHandle(),font);
        if (!chosen.empty())
        {
            path=editorLayout.assetReference(chosen);
            status=path;
            refresh=true;
        }
    }
    if (!path.empty() && CheckCollisionPointRec(GetMousePosition(),{x+52,y,154,32})) { status=path; }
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
    auto& items=editorLayout.components;
    auto& c=items[selected];
    TextAt(x+160,90,c.type.c_str(),GOLD);
    if (picker) { ColorEditor(x,picker==1 ? c.color : c.background); return; }
    auto edit=[&](int key,float y,const char* label,const std::string& value)
    {
        TextAt(x,y+6,label);
        return fields[key].Edit({x+84,y,192,32},value);
    };
    if (edit(0,130,"组件 ID",c.id))
    {
        std::string id=fields[0].buf;
        if (!UiValidId(id) || (c.id!=id && editorLayout.getComponent(id))) { status="ID 无效或重复"; }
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
    // 保留手填色值和路径的能力，增加选色与文件浏览。
    ColorRow(x,352,"颜色",1,c.color);
    ColorRow(x,394,"背景",2,c.background);
    AssetRow(x,436,false,c.image);
    AssetRow(x,478,true,c.font);
    TextAt(x,523,"九宫格边距  0 = 无",mint,16);
    TextAt(x,548,"Shift + 拖入图片    /    TTF",mint,16);
    if (Button(x,588,132,"水平居中")) { r.x=roundf((editorLayout.width-r.width)/2); }
    if (Button(x+144,588,132,"垂直居中")) { r.y=roundf((editorLayout.height-r.height)/2); }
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
    auto& items=editorLayout.components;
    for (int i=0;i<int(std::size(uiTypes));++i)
    {
        if (Button(20+104.f*(i%2),124+40.f*(i/2),96,uiTypes[i]))
        {
            UiComponent c;
            c.type=uiTypes[i];
            int n=1;
            do { c.id=c.type+std::to_string(n++); } while (editorLayout.getComponent(c.id));
            if (i<2 || c.type=="CheckBox") { c.text=c.type; }
            if (c.type=="Panel" || c.type=="Image") { c.rect={0,0,240,160}; }
            if (c.type=="ListView") { c.text="One;Two;Three;Four;Five;Six"; c.rect.height=144; }
            if (c.type=="Slider") { c.value=.5f; c.rect.height=22; }
            c.rect.x=roundf((editorLayout.width-c.rect.width)/2);
            c.rect.y=roundf((editorLayout.height-c.rect.height)/2);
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
    editorLayout.width=Number(12,20,height-166,"宽",editorLayout.width,1,100000);
    editorLayout.height=Number(13,20,height-126,"高",editorLayout.height,1,100000);
    GuiCheckBox({20,height-77,18,18},"吸附  8 px",&snap);
}

static void Canvas(Rectangle area)
{
    static float zoom=1;
    static Vector2 pan{},start{};
    static Rectangle before{};
    static bool drag=false,resize=false;
    auto& items=editorLayout.components;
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
    float fit=std::min((area.width-44)/editorLayout.width,(area.height-44)/editorLayout.height);
    float k=fit*(preview ? 1 : zoom);
    float w=k*editorLayout.width,h=k*editorLayout.height;
    Rectangle canvas{area.x+(area.width-w)/2+(preview ? 0 : pan.x),
                     area.y+(area.height-h)/2+(preview ? 0 : pan.y),w,h};
    BeginScissorMode(int(area.x),int(area.y),int(area.width),int(area.height));
    DrawRectangleRec(canvas,ink);
    if (!preview && reference.id)
    {
        DrawTexturePro(reference,{0,0,float(reference.width),float(reference.height)},canvas,{},0,Fade(WHITE,opacity));
    }
    EndScissorMode();
    editorLayout.drawCanvas(canvas,preview,area);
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

static void RefreshEditorFont()
{
    std::string glyphs="新建打开保存预览编辑组件图层选择文字按钮面板图片滑条列表输入框复选框属性位置宽高字号颜色背景九宫格字体设计稿参考透明度对齐吸附居中上移下移删除拖入文件缩放名称左右水平垂直应用退出点击次开始游戏就绪加载失败已空白无效或重复路径请先设置数字撤销贴图画布尺寸边距选中取消覆盖再次确认未找到资源";
    glyphs+="浏览清除原色当前不透明度另存为未命名";
    for (const auto& c:editorLayout.components) { glyphs+=c.id+c.text+c.image+c.font; }
    if (uiFont.texture.id) { UnloadFont(uiFont); }
    InitUiWithText(glyphs.c_str());
}

static void SetCurrentFile(const std::string& path)
{
    fileName=path.empty() ? "" : UiLayout::resolvePath(path);
    windowTitle="RayUi Editor  -  "+(fileName.empty() ? std::string("未命名") : fileName);
    SetWindowTitle(windowTitle.c_str());
}

static void SaveLayout(bool saveAs)
{
    std::string path=fileName;
    if (saveAs || path.empty())
    {
        if (path.empty()) { path=UiLayout::resolvePath("Assets/UI/untitled.json"); }
        path=PickUiLayout(GetWindowHandle(),true,path);
        if (path.empty()) { return; }
    }
    if (!IsFileExtension(path.c_str(),".json")) { status="Use a .json file"; return; }
    if (!editorLayout.save(path)) { status=editorLayout.lastError; return; }
    SetCurrentFile(path);
    status="已保存 "+fileName;
}

static void OpenLayout(const std::string& path)
{
    if (path.empty()) { return; }
    if (!editorLayout.load(path)) { status=editorLayout.lastError; return; }
    RefreshEditorFont();
    SetCurrentFile(path);
    Select(-1);
    firstLayer=0;
    preview=false;
    if (reference.id) { UnloadTexture(reference); reference={}; }
    status="Loaded: "+fileName;
}

static void DropFile(const std::string& path)
{
    if (IsFileExtension(path.c_str(),".json")) { OpenLayout(path); return; }
    bool font=IsFileExtension(path.c_str(),".ttf") || IsFileExtension(path.c_str(),".otf");
    if (font || IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT))
    {
        if (selected<0) { status="请先选择组件"; return; }
        // 拖入和浏览共用路径规则，另存时再相对新布局目录转换。
        std::string asset=editorLayout.assetReference(path);
        auto& c=editorLayout.components[selected];
        if (font) { c.font=asset; }
        else { c.image=asset; }
        status=asset;
        refresh=true;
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
    // 旧版靠切换工作目录定位布局，现与游戏共用 UiLayout::resolvePath。
    // if (!FileExists("demo.json")) { ChangeDirectory(TextFormat("%s../../../",GetApplicationDirectory())); }
    SetCurrentFile("");
    OpenLayout("Assets/UI/demo.json");
    if (!uiFont.texture.id) { RefreshEditorFont(); editorLayout.refreshFonts(); }
    std::vector<UiComponent> backup;
    while (!WindowShouldClose())
    {
        if (refresh) { RefreshEditorFont(); editorLayout.refreshFonts(); refresh=false; }
        if (IsFileDropped())
        {
            FilePathList files=LoadDroppedFiles();
            if (!preview && files.count) { DropFile(files.paths[0]); }
            UnloadDroppedFiles(files);
        }
        float w=float(GetScreenWidth()),h=float(GetScreenHeight());
        bool ctrl=IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
        bool shift=IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
        saveShortcut=!preview && ctrl && IsKeyPressed(KEY_S);
        bool open=false,create=false,removeReference=false,save=false,saveAs=false;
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
            // 原路径输入框改为系统对话框，只有成功打开或保存后才切换当前文件。
            // if (fields[14].Edit({120,16,252,32},fileName)) { fileName=fields[14].buf; }
            create=Button(106,16,68,"新建");
            open=Button(182,16,122,"打开 Ctrl+O") || (ctrl && IsKeyPressed(KEY_O));
            save=Button(312,16,122,"保存 Ctrl+S") || (saveShortcut && !shift);
            saveAs=Button(442,16,198,"另存为 Ctrl+Shift+S") || (saveShortcut && shift);
            TextAt(656,22,"参考图",mint);
            GuiSliderBar({728,24,110,16},nullptr,nullptr,&opacity,0,1);
            removeReference=Button(850,16,104,"移除");
        }
        else { TextAt(120,22,"预览    /    ESC",mint); }
        if (Button(w-124,16,104,preview ? "退出预览" : "预览") || (preview && IsKeyPressed(KEY_ESCAPE)))
        {
            // 预览中的输入、滑条等操作不改写设计稿。
            if (preview) { editorLayout.components=std::move(backup); }
            else { backup=editorLayout.components; }
            preview=!preview;
        }
        DrawRectangle(0,int(h)-38,int(w),38,{13,36,51,255});
        BeginScissorMode(0,int(h)-38,int(w)-548,38);
        TextAt(18,h-28,status.c_str(),GOLD,16);
        EndScissorMode();
        TextAt(w-532,h-28,"拖入参考图 / JSON    |    Alt  1 px    |    Home  FIT",mint,16);
        EndDrawing();
        // 在本帧绘制提交之后再释放旧字体和贴图。
        if ((removeReference || create) && reference.id) { UnloadTexture(reference); reference={}; }
        if (create)
        {
            editorLayout.release();
            refresh=true;
            SetCurrentFile("");
            Select(-1);
            status="New";
        }
        else if (open)
        {
            auto current=fileName.empty() ? UiLayout::resolvePath("Assets/UI/untitled.json") : fileName;
            OpenLayout(PickUiLayout(GetWindowHandle(),false,current));
        }
        else if (save || saveAs) { SaveLayout(saveAs); }
    }
    if (reference.id) { UnloadTexture(reference); }
    editorLayout.release();
    UnloadUi();
    CloseWindow();
}
