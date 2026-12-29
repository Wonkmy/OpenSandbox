#pragma once
#include "Ui.h"
#include <filesystem>
#include <map>
#include <string>
#include <vector>

// 坐标使用设计稿像素，数组末尾的组件绘制在最上层。
struct UiComponent
{
    std::string id, type, text, image, font;
    Rectangle rect{0,0,180,48};
    int fontSize=22, slice=0;
    Color color=RAYWHITE, background={19,126,122,255};
    float value=0;
    bool clicked=false, editing=false;
    int scroll=0, selected=-1;
};

// 原全局 uiLayout 和 getCom 只能保留一个界面。各实例独立管理组件和资源。
struct UiLayout
{
    UiLayout()=default;
    UiLayout(const UiLayout&)=delete;
    UiLayout& operator=(const UiLayout&)=delete;
    ~UiLayout();

    int width=480, height=640;
    std::vector<UiComponent> components;
    std::string lastError;

    static std::string resolvePath(const std::string& path);
    bool load(const std::string& path);
    bool save(const std::string& path);
    void draw(bool interactive=true);
    // 找不到时返回 nullptr。热更新或增删组件后应重新获取。
    UiComponent* getComponent(const std::string& id);
    void release();

    void drawCanvas(Rectangle canvas,bool interactive,Rectangle viewport);
    void refreshFonts();
    std::string assetReference(const std::string& path) const;

private:
    std::filesystem::path directory,loadedFile;
    std::filesystem::file_time_type modified{};
    double nextCheck=0;
    std::string pressed;
    Font defaultFont{};
    std::map<std::string,Texture2D> textures;
    std::map<std::string,Font> fonts;
    std::string assetPath(const std::string& name) const;
    Font componentFont(const std::string& name);
    void drawImagePart(const UiComponent& c,Rectangle r,float scale,Color tint);
};

inline constexpr const char* uiTypes[]={"Text","Button","Panel","Image","Slider","ListView","InputBox","CheckBox"};
bool UiColor(const std::string& hex,Color& result);
bool UiValidId(const std::string& id);
