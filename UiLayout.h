#pragma once
#include "Ui.h"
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

struct UiDocument
{
    int width=480, height=640;
    std::vector<UiComponent> components;
};

extern UiDocument uiLayout;
extern std::string uiError;
inline constexpr const char* uiTypes[]={"Text","Button","Panel","Image","Slider","ListView","InputBox","CheckBox"};
// 找不到时返回 nullptr。加载新布局或增删组件后需要重新获取指针。
UiComponent* getCom(const std::string& id);
bool UiLoad(const std::string& path);
bool UiSave(const std::string& path);
void UiDraw();
void UiDrawCanvas(Rectangle canvas,bool interactive,Rectangle viewport);
void UiReleaseLayout();
void UiRefreshFonts();
bool UiColor(const std::string& hex,Color& result);
bool UiValidId(const std::string& id);
