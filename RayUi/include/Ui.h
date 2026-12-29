#pragma once
#include "raylib.h"
#include "raygui.h"

#ifdef __cplusplus
#include <cmath>
extern "C" {
#endif

// 创建窗口后加载字体与主题，关闭窗口前释放。
void InitUi(void);
void InitUiWithText(const char* extraText);
Font LoadUiFont(const char* extraText);
void UnloadUi(void);
extern Font uiFont;
void Panel(Rectangle bounds);
// bounds 是滑条本身的矩形，标签位于左侧，数值位于右侧。
void UiSlider(Rectangle bounds,const char* name,float* value,float low,float high,bool integral);
// 列表项用分号分隔。滚动位置和选中下标由调用方保存。
bool UiListView(Rectangle bounds,const char* items,int* scroll,int* selected);
// capacity 包含字符串结尾。回车或点击框外结束编辑时返回 true。
bool UiTextBox(Rectangle bounds,char* text,int capacity,bool* editing);
extern bool statsVisible;
bool OverStats(void);
void EndSceneStats(void);

#ifdef __cplusplus
void TextAt(float x,float y,const char* text,Color color=RAYWHITE,float size=18);
void BeginSceneStats(int key=KEY_F3);
void Stats(const char* timing=nullptr);
}

// 保留原有 C++ 场景的固定面板布局，组件实现统一在 Ui.cpp 中。
inline void Slider(float y,const char* name,float& value,float low,float high,bool integral=false)
{
    UiSlider({136,y+2,122,16},name,&value,low,high,integral);
}
#else
void TextAt(float x,float y,const char* text,Color color,float size);
void BeginSceneStats(int key);
void Stats(const char* timing);
#endif
