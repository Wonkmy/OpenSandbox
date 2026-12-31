#pragma once
#include "raylib.h"

extern Font uiFont;
extern bool guide,quitDemo,journalOpen,albumTab;
extern float scaleUI,ox,oy;
// 攀登界面按当前窗口下的原尺寸等比缩小，保留玩家设置的缩放比例。
inline constexpr float climbHudFactor=.92f;
extern Rectangle statsRect;
extern bool statsDocked;

inline constexpr Color paper={241,246,250,255},muted={177,202,219,255},gold={255,184,95,255};
inline constexpr Color ink={13,28,43,238},panel={28,49,68,233},teal={103,218,208,255};
inline constexpr Color accents[]={gold,{112,212,240,255},{255,125,80,255},teal,{159,176,255,255},{255,224,139,255}};
enum Symbol { BarIcon,DrinkIcon,FireIcon,CoatIcon,PeakIcon,BoltIcon,TempIcon,BagIcon,ClockIcon,SunIcon,CloudIcon,FogIcon,SnowIcon,LockIcon };

void LoadMountainFont();
void FilterUIFont(Font& font);
void LayoutUI();
Rectangle RectUI(float x,float y,float w,float h);
Vector2 UIPos(float x,float y);
void Box(float x,float y,float w,float h,Color c);
void Label(float x,float y,const char* s,float size=21,Color c=paper);
void CenterText(float x,float y,const char* text,float size,Color c);
void Tile(float x,float y,float w,float h);
// 横幅只用在菜单和弹窗，独立于场景和照片。
enum class Banner { Summit, Camp, Survey, Signal };
void DrawMargin(Banner art,float x,float y,float w,float h,float opacity);
// 仅用于出发前的二维界面。色块、边框和按钮取自同一张手绘九宫格图。
enum class Ink { Panel, Brush, Frame, Line };
enum class Emblem { Snack, Drink, Tinder, Jacket, Compass, Lamp, Bag, Peak,
                    Settings, Journal, Photo, Lock, Party, Flag, Summit, Crest, Leave, Travel, Whistle, Rest, Pick };
inline constexpr Color ivory={250,241,217,255},apricot={255,172,103,255},sage={163,211,193,255};
extern bool frontMenu;
void PrepareMenuImages();
void FreeMenuImages();
void ReleaseLoadingPrint();
void DrawMenuBackdrop();
void DrawInk(Ink layer,float x,float y,float w,float h,Color color);
void DrawEmblem(Emblem icon,float x,float y,float size,Color color=ivory);
Texture2D EmblemAtlas();
bool MenuLink(float x,float y,float w,const char* text,Emblem icon);
void DrawPrint(int id,Rectangle dest,Color color=WHITE);
void DrawLoadingPrint(int id,const char* name,int percent,bool startup);
void DrawMenuHeading(float x,float y,const char* title,float size,Color color=ivory);
void LoadMenuArt();
void UnloadMenuArt();
void DrawBanner(Banner art,float x,float y,float w,float h,float opacity=.10f);
void MenuPanel(float x,float y,float w,float h,Banner art,float header,float opacity=.10f);
void DrawSignalIcon(float x,float y,float radius,bool connecting);
// 手柄指针只在菜单生效，进入攀登后沿用原来的鼠标和按键。
void UpdateMenuPointer();
void DrawMenuPointer();
Vector2 MenuPointer();
float MenuDragX();
bool MenuClick();
bool MenuHeld();
bool MenuBack();
bool UIHit(Rectangle rect);
bool Button(float x,float y,float w,float h,const char* s,bool accent=false,bool enabled=true,bool interactive=true);
void Meter(float x,float y,float w,float value,Color c);
void StrokeUI(Vector2 start,Vector2 end,float thickness,Color c);
void SymbolUI(int id,float x,float y,float size,Color c);
bool DrawHudIcon(int id,float x,float y,float size,Color tint);
void GoldCoin(float x,float y,float r);
void Postcard(int id,float x,float y,bool banner=false);

void UpdateRenderPanel(bool mouseFree);
void DrawRenderPanel(int width,int height,int triangles,int vertices,int meshes,int snow);
void ShowDisconnectNotice();
bool DrawMenu(int& choice);

// 弹窗只返回本帧操作，重开、回主界面和鼠标锁定由攀登流程统一处理。
enum class ClimbAction { Idle, Retry, ReturnToMenu, Resume, CloseBackpack, FinishSummit };
ClimbAction DrawPause();
ClimbAction DrawResult();
