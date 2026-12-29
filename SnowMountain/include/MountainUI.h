#pragma once
#include "raylib.h"

extern Font uiFont;
extern bool guide,quitDemo,journalOpen,albumTab;
extern float scaleUI,ox,oy;
extern Rectangle statsRect;
extern bool statsDocked;

inline constexpr Color paper={241,246,250,255},muted={177,202,219,255},gold={255,184,95,255};
inline constexpr Color ink={13,28,43,238},panel={28,49,68,233},teal={103,218,208,255};
inline constexpr Color accents[]={gold,{112,212,240,255},{255,125,80,255},teal,{159,176,255,255},{255,224,139,255}};
enum Symbol { BarIcon,DrinkIcon,FireIcon,CoatIcon,PeakIcon,BoltIcon,TempIcon,BagIcon,ClockIcon,SunIcon,CloudIcon,FogIcon,SnowIcon,LockIcon };

void LoadMountainFont();
void LayoutUI();
Rectangle RectUI(float x,float y,float w,float h);
Vector2 UIPos(float x,float y);
void Box(float x,float y,float w,float h,Color c);
void Label(float x,float y,const char* s,float size=21,Color c=paper);
void CenterText(float x,float y,const char* text,float size,Color c);
void Tile(float x,float y,float w,float h);
// 横幅只用在菜单和弹窗，独立于场景和照片。
enum class Banner { Summit, Camp, Survey, Signal };
void LoadMenuArt();
void UnloadMenuArt();
void DrawBanner(Banner art,float x,float y,float w,float h,float opacity=.10f);
void MenuPanel(float x,float y,float w,float h,Banner art,float header,float opacity=.10f);
void DrawSignalIcon(float x,float y,float radius,bool connecting);
bool UIHit(Rectangle rect);
bool Button(float x,float y,float w,float h,const char* s,bool accent=false,bool enabled=true,bool interactive=true);
void Meter(float x,float y,float w,float value,Color c);
void StrokeUI(Vector2 start,Vector2 end,float thickness,Color c);
void SymbolUI(int id,float x,float y,float size,Color c);
void GoldCoin(float x,float y,float r);
void Postcard(int id,float x,float y,bool banner=false);

void UpdateRenderPanel(bool mouseFree);
void DrawRenderPanel(int width,int height,int triangles,int vertices,int meshes,int snow);
void ShowDisconnectNotice();
bool DrawMenu(int& choice);

// 弹窗只返回本帧操作，重开、回主界面和鼠标锁定由攀登流程统一处理。
enum class ClimbAction { Idle, Retry, ReturnToMenu, Resume, CloseBackpack };
ClimbAction DrawPause();
ClimbAction DrawResult();
