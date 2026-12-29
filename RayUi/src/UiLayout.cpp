#include "UiLayout.h"
#include "vendor/cJSON/cJSON.h"
#include <algorithm>
#include <climits>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <cstdlib>
#include <cstdio>

namespace fs=std::filesystem;
fs::path UiResourceRoot();

std::string UiLayout::resolvePath(const std::string& path)
{
    static const fs::path root=UiResourceRoot();
    auto file=fs::u8path(path);
    auto utf8=(file.is_absolute() ? file : root/file).lexically_normal().generic_u8string();
    return std::string(utf8.begin(),utf8.end());
}

UiLayout::~UiLayout()
{
    if (IsWindowReady()) { release(); }
}
UiComponent* UiLayout::getComponent(const std::string& id)
{
    for (auto& c:components)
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

void UiLayout::refreshFonts()
{
    for (auto& pair:fonts) { UnloadFont(pair.second); }
    fonts.clear();
    // 共享控件主题，但每份布局按自己的文字加载字形。
    if (!uiFont.texture.id) { InitUi(); }
    std::string glyphs;
    for (const auto& c:components) { glyphs+=c.text; }
    if (defaultFont.texture.id) { UnloadFont(defaultFont); }
    defaultFont=LoadUiFont(glyphs.c_str());
}

void UiLayout::release()
{
    for (auto& pair:textures) { UnloadTexture(pair.second); }
    textures.clear();
    for (auto& pair:fonts) { UnloadFont(pair.second); }
    fonts.clear();
    components.clear();
    width=480; height=640;
    pressed.clear();
    nextCheck=0;
    lastError.clear();
    if (defaultFont.texture.id) { UnloadFont(defaultFont); defaultFont={}; }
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

bool UiLayout::load(const std::string& path)
{
    // 整份文件解析成功再替换，加载失败时保留当前画布。
    auto resolved=resolvePath(path);
    lastError="Cannot open JSON: "+resolved;
    std::ifstream file(fs::u8path(resolved),std::ios::binary);
    if (!file) { return false; }
    std::string data((std::istreambuf_iterator<char>(file)),std::istreambuf_iterator<char>());
    std::unique_ptr<cJSON,decltype(&cJSON_Delete)> root(cJSON_ParseWithOpts(data.c_str(),nullptr,1),cJSON_Delete);
    lastError="Invalid layout";
    if (!root) { return false; }
    std::vector<UiComponent> next;
    int nextWidth=int(NumberField(root.get(),"width"));
    int nextHeight=int(NumberField(root.get(),"height"));
    auto* items=cJSON_GetObjectItemCaseSensitive(root.get(),"components");
    if (nextWidth<1 || nextHeight<1 || !cJSON_IsArray(items)) { return false; }
    cJSON* obj=nullptr;
    cJSON_ArrayForEach(obj,items)
    {
        UiComponent c;
        c.id=StringField(obj,"id");
        c.type=StringField(obj,"type");
        lastError="Invalid or duplicate ID: "+c.id;
        if (!UiValidId(c.id)) { return false; }
        for (auto& prev:next) { if (prev.id==c.id) { return false; } }
        lastError="Invalid component: "+c.id;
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
        next.push_back(std::move(c));
    }
    release();
    width=nextWidth; height=nextHeight;
    components=std::move(next);
    loadedFile=fs::u8path(resolved);
    directory=loadedFile.parent_path();
    std::error_code ec;
    modified=fs::last_write_time(loadedFile,ec);
    refreshFonts();
    lastError.clear();
    return true;
}

// 以布局文件所在目录为基准，跨盘时保留绝对路径。
static std::string RelativeAsset(const fs::path& asset,const fs::path& base)
{
    auto full=fs::absolute(asset).lexically_normal();
    auto folder=fs::absolute(base.empty() ? fs::path(".") : base).lexically_normal();
    auto relative=full.lexically_relative(folder);
    auto utf8=(relative.empty() ? full : relative).generic_u8string();
    return std::string(utf8.begin(),utf8.end());
}

std::string UiLayout::assetReference(const std::string& path) const
{
    // 新建布局尚未选择目录时暂存绝对路径，第一次保存再转相对路径。
    return directory.empty() ? resolvePath(path) : RelativeAsset(fs::u8path(path),directory);
}

bool UiLayout::save(const std::string& path)
{
    auto dest=fs::u8path(resolvePath(path));
    auto saveAsset=[&](cJSON* obj,const char* key,const std::string& name)
    {
        if (name.empty()) { return; }
        auto asset=(directory.empty() ? dest.parent_path() : directory)/fs::u8path(name);
        auto value=RelativeAsset(asset,dest.parent_path());
        cJSON_AddStringToObject(obj,key,value.c_str());
    };
    std::unique_ptr<cJSON,decltype(&cJSON_Delete)> root(cJSON_CreateObject(),cJSON_Delete);
    cJSON_AddNumberToObject(root.get(),"width",width);
    cJSON_AddNumberToObject(root.get(),"height",height);
    auto* items=cJSON_AddArrayToObject(root.get(),"components");
    for (auto& c:components)
    {
        if (!UiValidId(c.id) || getComponent(c.id)!=&c) { lastError="Invalid or duplicate ID"; return false; }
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
        saveAsset(obj,"image",c.image);
        saveAsset(obj,"font",c.font);
        if (c.slice) { cJSON_AddNumberToObject(obj,"slice",c.slice); }
        if (c.value!=0) { cJSON_AddNumberToObject(obj,"value",c.value); }
    }
    auto temp=dest;
    temp+=".tmp";
    lastError="Cannot save JSON";
    std::unique_ptr<char,decltype(&cJSON_free)> json(cJSON_Print(root.get()),cJSON_free);
    if (!json) { return false; }
    std::ofstream out(temp,std::ios::binary);
    out<<json.get()<<'\n';
    out.close();
    if (!out) { return false; }
    std::error_code error;
    fs::rename(temp,dest,error);
    if (error) { return false; }
    // 另存成功后再同步属性栏，写入失败时保留原有引用。
    auto* saved=items->child;
    for (auto& c:components)
    {
        c.image=StringField(saved,"image");
        c.font=StringField(saved,"font");
        saved=saved->next;
    }
    loadedFile=fs::absolute(dest);
    directory=loadedFile.parent_path();
    modified=fs::last_write_time(loadedFile,error);
    lastError.clear();
    return true;
}

std::string UiLayout::assetPath(const std::string& name) const
{
    if (directory.empty()) { return resolvePath(name); }
    auto path=(directory/fs::u8path(name)).lexically_normal().generic_u8string();
    return std::string(path.begin(),path.end());
}

// Windows 下用宽字符路径读取文件，避免中文目录被窄字符 fopen 误解。
static std::vector<unsigned char> ReadAsset(const std::string& path)
{
    std::ifstream in(fs::u8path(path),std::ios::binary|std::ios::ate);
    std::streamoff size=in.tellg();
    if (size<=0 || size>INT_MAX) { return {}; }
    std::vector<unsigned char> data(static_cast<size_t>(size));
    in.seekg(0);
    if (!in.read(reinterpret_cast<char*>(data.data()),std::streamsize(size))) { return {}; }
    return data;
}

Font UiLayout::componentFont(const std::string& name)
{
    if (name.empty()) { return defaultFont; }
    auto path=assetPath(name);
    if (!fonts.count(path))
    {
        std::vector<int> codes;
        for (int i=0;i<defaultFont.glyphCount;++i) { codes.push_back(defaultFont.glyphs[i].value); }
        auto bytes=ReadAsset(path);
        Font f{};
        if (!bytes.empty() && GetFileExtension(path.c_str()))
        {
            f=LoadFontFromMemory(GetFileExtension(path.c_str()),bytes.data(),int(bytes.size()),40,codes.data(),int(codes.size()));
        }
        if (f.texture.id==GetFontDefault().texture.id) { f={}; }
        if (f.texture.id) { SetTextureFilter(f.texture,TEXTURE_FILTER_BILINEAR); }
        fonts[path]=f;
    }
    return fonts[path].texture.id ? fonts[path] : defaultFont;
}

void UiLayout::drawImagePart(const UiComponent& c,Rectangle r,float scale,Color tint)
{
    auto path=assetPath(c.image);
    if (!textures.count(path))
    {
        auto bytes=ReadAsset(path);
        Texture2D& texture=textures[path];
        if (!bytes.empty() && GetFileExtension(path.c_str()))
        {
            Image image=LoadImageFromMemory(GetFileExtension(path.c_str()),bytes.data(),int(bytes.size()));
            if (image.data) { texture=LoadTextureFromImage(image); UnloadImage(image); }
        }
    }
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

void UiLayout::drawCanvas(Rectangle canvas,bool interactive,Rectangle viewport)
{
    float scale=canvas.width/width;
    Vector2 mouse=GetMousePosition();
    // 每个界面各自跟踪按下的按钮。
    if (!interactive || IsMouseButtonPressed(MOUSE_BUTTON_LEFT) ||
        (!IsMouseButtonDown(MOUSE_BUTTON_LEFT) && !IsMouseButtonReleased(MOUSE_BUTTON_LEFT))) { pressed.clear(); }
    bool lockHere=!interactive && !GuiIsLocked();
    if (lockHere) { GuiLock(); }
    Rectangle clip=GetCollisionRec(canvas,viewport);
    BeginScissorMode(int(clip.x),int(clip.y),int(clip.width),int(clip.height));
    for (auto& c:components)
    {
        c.clicked=false;
        auto b=c.rect;
        Rectangle r{canvas.x+b.x*scale,canvas.y+b.y*scale,b.width*scale,b.height*scale};
        float size=std::max(1.f,c.fontSize*scale);
        Font font=componentFont(c.font);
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
            if (!c.image.empty()) { drawImagePart(c,r,scale,c.type=="Image" ? c.color : ColorBrightness(WHITE,light)); }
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
    if (lockHere) { GuiUnlock(); }
}

void UiLayout::draw(bool interactive)
{
    // 每个布局独立检查自己的文件，避免热更新影响其他界面。
    if (!loadedFile.empty() && GetTime()>=nextCheck)
    {
        nextCheck=GetTime()+.5;
        std::error_code ec;
        auto stamp=fs::last_write_time(loadedFile,ec);
        if (!ec && stamp!=modified)
        {
            auto utf8=loadedFile.generic_u8string();
            std::string path(utf8.begin(),utf8.end());
            if (!load(path)) { TraceLog(LOG_WARNING,"%s",lastError.c_str()); }
        }
    }
    float w=float(GetScreenWidth()),h=float(GetScreenHeight());
    float scale=std::min(w/width,h/height);
    float drawWidth=width*scale,drawHeight=height*scale;
    drawCanvas({(w-drawWidth)/2,(h-drawHeight)/2,drawWidth,drawHeight},interactive,{0,0,w,h});
}
