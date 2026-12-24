#include "UiLayout.h"
#include "vendor/cJSON/cJSON.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <cstdlib>
#include <cstdio>

namespace fs=std::filesystem;
UiDocument uiLayout;
std::string uiError;
static fs::path directory;
static std::string loadedFile;
static fs::file_time_type modified;
static std::map<std::string,Texture2D> textures;
static std::map<std::string,Font> fonts;

UiComponent* getCom(const std::string& id)
{
    for (auto& c:uiLayout.components)
    {
        if (c.id==id) { return &c; }
    }
    return nullptr;
}

bool UiValidId(const std::string& id)
{
    return !id.empty() && id.size()<=96 && id.find_first_of(" \t\r\n;")==std::string::npos;
}

bool UiColor(const std::string& hex,Color& result)
{
    if ((hex.size()!=7 && hex.size()!=9) || hex[0]!='#' ||
        hex.find_first_not_of("0123456789abcdefABCDEF",1)!=std::string::npos) { return false; }
    unsigned int n=std::strtoul(hex.c_str()+1,nullptr,16);
    result=GetColor(hex.size()==7 ? (n<<8)|255u : n);
    return true;
}

void UiRefreshFonts()
{
    for (auto& pair:fonts) { UnloadFont(pair.second); }
    fonts.clear();
    std::string glyphs="新建打开保存预览编辑组件图层选择文字按钮面板图片滑条列表输入框复选框属性位置宽高字号颜色背景九宫格字体设计稿参考透明度对齐吸附居中上移下移删除拖入文件缩放名称左右水平垂直应用退出点击次开始游戏就绪加载失败已空白无效或重复路径请先设置数字撤销贴图画布尺寸边距选中取消覆盖再次确认未找到资源";
    for (const auto& c:uiLayout.components) { glyphs+=c.id+c.text; }
    if (uiFont.texture.id) { UnloadFont(uiFont); }
    InitUiWithText(glyphs.c_str());
}

void UiReleaseLayout()
{
    for (auto& pair:textures) { UnloadTexture(pair.second); }
    textures.clear();
    for (auto& pair:fonts) { UnloadFont(pair.second); }
    fonts.clear();
    uiLayout={};
    directory.clear();
    loadedFile.clear();
}

static std::string StringField(cJSON* obj,const char* key,const char* fallback="")
{
    const char* s=cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(obj,key));
    return s ? s : fallback;
}

static float NumberField(cJSON* obj,const char* key,float fallback=0)
{
    auto* field=cJSON_GetObjectItemCaseSensitive(obj,key);
    if (!cJSON_IsNumber(field)) { return fallback; }
    return float(std::clamp(field->valuedouble,-100000.0,100000.0));
}

bool UiLoad(const std::string& path)
{
    // 整份文件解析成功再替换，加载失败时保留当前画布。
    uiError="Cannot open JSON";
    std::ifstream file(fs::u8path(path),std::ios::binary);
    if (!file) { return false; }
    std::string data((std::istreambuf_iterator<char>(file)),std::istreambuf_iterator<char>());
    std::unique_ptr<cJSON,decltype(&cJSON_Delete)> root(cJSON_ParseWithOpts(data.c_str(),nullptr,1),cJSON_Delete);
    uiError="Invalid layout";
    if (!root) { return false; }
    UiDocument next;
    next.width=int(NumberField(root.get(),"width"));
    next.height=int(NumberField(root.get(),"height"));
    auto* items=cJSON_GetObjectItemCaseSensitive(root.get(),"components");
    if (next.width<1 || next.height<1 || !cJSON_IsArray(items)) { return false; }
    cJSON* obj=nullptr;
    cJSON_ArrayForEach(obj,items)
    {
        UiComponent c;
        c.id=StringField(obj,"id");
        c.type=StringField(obj,"type");
        uiError="Invalid or duplicate ID: "+c.id;
        if (!UiValidId(c.id)) { return false; }
        for (auto& prev:next.components) { if (prev.id==c.id) { return false; } }
        uiError="Invalid component: "+c.id;
        if (std::find(std::begin(uiTypes),std::end(uiTypes),c.type)==std::end(uiTypes)) { return false; }
        c.rect={NumberField(obj,"x"),NumberField(obj,"y"),NumberField(obj,"width"),NumberField(obj,"height")};
        if (c.rect.width<=0 || c.rect.height<=0) { return false; }
        c.text=StringField(obj,"text");
        c.image=StringField(obj,"image");
        c.font=StringField(obj,"font");
        c.fontSize=int(NumberField(obj,"fontSize",22));
        c.slice=int(NumberField(obj,"slice"));
        c.value=NumberField(obj,"value");
        if (c.fontSize<1 || c.slice<0 || !UiColor(StringField(obj,"color","#F5F5F5"),c.color) ||
            !UiColor(StringField(obj,"background","#137E7A"),c.background)) { return false; }
        next.components.push_back(std::move(c));
    }
    UiReleaseLayout();
    uiLayout=std::move(next);
    directory=fs::u8path(path).parent_path();
    loadedFile=path;
    std::error_code ec;
    modified=fs::last_write_time(fs::u8path(path),ec);
    UiRefreshFonts();
    uiError.clear();
    return true;
}

bool UiSave(const std::string& path)
{
    std::unique_ptr<cJSON,decltype(&cJSON_Delete)> root(cJSON_CreateObject(),cJSON_Delete);
    cJSON_AddNumberToObject(root.get(),"width",uiLayout.width);
    cJSON_AddNumberToObject(root.get(),"height",uiLayout.height);
    auto* items=cJSON_AddArrayToObject(root.get(),"components");
    for (auto& c:uiLayout.components)
    {
        if (!UiValidId(c.id) || getCom(c.id)!=&c) { uiError="Invalid or duplicate ID"; return false; }
        auto* obj=cJSON_CreateObject();
        cJSON_AddItemToArray(items,obj);
        cJSON_AddStringToObject(obj,"id",c.id.c_str());
        cJSON_AddStringToObject(obj,"type",c.type.c_str());
        cJSON_AddNumberToObject(obj,"x",c.rect.x);
        cJSON_AddNumberToObject(obj,"y",c.rect.y);
        cJSON_AddNumberToObject(obj,"width",c.rect.width);
        cJSON_AddNumberToObject(obj,"height",c.rect.height);
        cJSON_AddStringToObject(obj,"text",c.text.c_str());
        cJSON_AddNumberToObject(obj,"fontSize",c.fontSize);
        cJSON_AddStringToObject(obj,"color",TextFormat("#%08X",(unsigned)ColorToInt(c.color)));
        cJSON_AddStringToObject(obj,"background",TextFormat("#%08X",(unsigned)ColorToInt(c.background)));
        if (!c.image.empty()) { cJSON_AddStringToObject(obj,"image",c.image.c_str()); }
        if (!c.font.empty()) { cJSON_AddStringToObject(obj,"font",c.font.c_str()); }
        if (c.slice) { cJSON_AddNumberToObject(obj,"slice",c.slice); }
        if (c.value!=0) { cJSON_AddNumberToObject(obj,"value",c.value); }
    }
    auto dest=fs::u8path(path);
    auto temp=dest;
    temp+=".tmp";
    uiError="Cannot save JSON";
    std::unique_ptr<char,decltype(&cJSON_free)> json(cJSON_Print(root.get()),cJSON_free);
    if (!json) { return false; }
    std::ofstream out(temp,std::ios::binary);
    out<<json.get()<<'\n';
    out.close();
    if (!out) { return false; }
    std::error_code error;
    fs::rename(temp,dest,error);
    if (error) { return false; }
    directory=dest.parent_path();
    uiError.clear();
    return true;
}

static std::string AssetPath(const std::string& name)
{
    auto path=(directory/fs::u8path(name)).generic_u8string();
    return std::string(path.begin(),path.end());
}

static Font ComponentFont(const std::string& name)
{
    if (name.empty()) { return uiFont; }
    auto path=AssetPath(name);
    if (!fonts.count(path))
    {
        std::vector<int> codes;
        for (int i=0;i<uiFont.glyphCount;++i) { codes.push_back(uiFont.glyphs[i].value); }
        Font f=LoadFontEx(path.c_str(),40,codes.data(),int(codes.size()));
        if (f.texture.id==GetFontDefault().texture.id) { f={}; }
        if (f.texture.id) { SetTextureFilter(f.texture,TEXTURE_FILTER_BILINEAR); }
        fonts[path]=f;
    }
    return fonts[path].texture.id ? fonts[path] : uiFont;
}

static void DrawImagePart(const UiComponent& c,Rectangle r,float scale,Color tint)
{
    auto path=AssetPath(c.image);
    if (!textures.count(path)) { textures[path]=LoadTexture(path.c_str()); }
    Texture2D t=textures[path];
    if (!t.id) { DrawRectangleLinesEx(r,2,RED); return; }
    Rectangle source{0,0,float(t.width),float(t.height)};
    int inset=std::min({c.slice,(t.width-1)/2,(t.height-1)/2});
    if (inset>0)
    {
        // 九宫格的角跟随设计稿缩放，中心区域随组件尺寸拉伸。
        BeginMode2D({{r.x,r.y},{},0,scale});
        DrawTextureNPatch(t,{source,inset,inset,inset,inset,NPATCH_NINE_PATCH},
                          {0,0,c.rect.width,c.rect.height},{},0,tint);
        EndMode2D();
    }
    else { DrawTexturePro(t,source,r,{},0,tint); }
}

void UiDrawCanvas(Rectangle canvas,bool interactive,Rectangle viewport)
{
    float scale=canvas.width/uiLayout.width;
    Vector2 mouse=GetMousePosition();
    static std::string pressed;
    if (!interactive || IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) { pressed.clear(); }
    if (!interactive) { GuiLock(); }
    Rectangle clip=GetCollisionRec(canvas,viewport);
    BeginScissorMode(int(clip.x),int(clip.y),int(clip.width),int(clip.height));
    for (auto& c:uiLayout.components)
    {
        c.clicked=false;
        auto b=c.rect;
        Rectangle r{canvas.x+b.x*scale,canvas.y+b.y*scale,b.width*scale,b.height*scale};
        float size=std::max(1.f,c.fontSize*scale);
        Font font=ComponentFont(c.font);
        bool hover=interactive && CheckCollisionPointRec(mouse,r) && CheckCollisionPointRec(mouse,clip);
        if (c.type=="Button" || c.type=="Panel" || c.type=="Image")
        {
            float light=0;
            if (c.type=="Button")
            {
                if (hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) { pressed=c.id; }
                c.clicked=hover && pressed==c.id && IsMouseButtonReleased(MOUSE_BUTTON_LEFT);
                if (hover) { light=IsMouseButtonDown(MOUSE_BUTTON_LEFT) ? -.2f : .13f; }
            }
            if (!c.image.empty()) { DrawImagePart(c,r,scale,c.type=="Image" ? c.color : ColorBrightness(WHITE,light)); }
            else { DrawRectangleRounded(r,.24f,8,ColorBrightness(c.background,light)); }
        }
        if (c.type=="Text" || c.type=="Button")
        {
            Vector2 d=MeasureTextEx(font,c.text.c_str(),size,scale);
            DrawTextEx(font,c.text.c_str(),{r.x+(r.width-d.x)/2,r.y+(r.height-d.y)/2},size,scale,c.color);
        }
        else if (c.type=="Slider" || c.type=="ListView" || c.type=="CheckBox" || c.type=="InputBox")
        {
            GuiSetFont(font);
            GuiSetStyle(DEFAULT,TEXT_SIZE,int(size));
            GuiSetStyle(DEFAULT,TEXT_COLOR_NORMAL,ColorToInt(c.color));
            GuiSetStyle(DEFAULT,BASE_COLOR_NORMAL,ColorToInt(c.background));
            if (c.type=="Slider") { GuiSliderBar(r,nullptr,nullptr,&c.value,0,1); }
            if (c.type=="ListView")
            {
                int row=GuiGetStyle(LISTVIEW,LIST_ITEMS_HEIGHT);
                GuiSetStyle(LISTVIEW,LIST_ITEMS_HEIGHT,std::max(1,int(size+8*scale)));
                c.clicked=UiListView(r,c.text.c_str(),&c.scroll,&c.selected);
                GuiSetStyle(LISTVIEW,LIST_ITEMS_HEIGHT,row);
            }
            if (c.type=="CheckBox")
            {
                bool checked=c.value!=0;
                r.width=std::min(r.width,r.height);
                c.clicked=GuiCheckBox(r,c.text.c_str(),&checked)!=0;
                c.value=checked ? 1.f : 0.f;
            }
            if (c.type=="InputBox")
            {
                char text[1024]{};
                std::snprintf(text,sizeof(text),"%s",c.text.c_str());
                c.clicked=UiTextBox(r,text,sizeof(text),&c.editing);
                if (interactive) { c.text=text; }
            }
            GuiSetFont(uiFont);
            GuiSetStyle(DEFAULT,TEXT_SIZE,18);
            GuiSetStyle(DEFAULT,TEXT_COLOR_NORMAL,0xfff8ddff);
            GuiSetStyle(DEFAULT,BASE_COLOR_NORMAL,0x147b7dff);
            GuiSetStyle(SLIDER,BASE_COLOR_NORMAL,0x244655ff);
        }
    }
    EndScissorMode();
    if (!interactive) { GuiUnlock(); }
}

void UiDraw()
{
    // 仅运行时轮询，避免编辑器未保存的修改被覆盖。
    static double nextCheck=0;
    if (!loadedFile.empty() && GetTime()>=nextCheck)
    {
        nextCheck=GetTime()+.5;
        std::error_code ec;
        auto stamp=fs::last_write_time(fs::u8path(loadedFile),ec);
        if (!ec && stamp!=modified)
        {
            std::string path=loadedFile;
            if (!UiLoad(path)) { TraceLog(LOG_WARNING,"%s",uiError.c_str()); }
        }
    }
    float w=float(GetScreenWidth()),h=float(GetScreenHeight());
    float scale=std::min(w/uiLayout.width,h/uiLayout.height);
    float width=uiLayout.width*scale,height=uiLayout.height*scale;
    UiDrawCanvas({(w-width)/2,(h-height)/2,width,height},true,{0,0,w,h});
}
