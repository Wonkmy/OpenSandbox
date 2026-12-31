#pragma once
#include "raylib.h"

// 前六项沿用旧存档顺序。六种物资共用快捷栏的切换和使用操作。
enum Control
{
    ActForward,ActBackward,ActLeft,ActRight,ActSprint,ActRest,ActPrevSlot,ActNextSlot,ActUseSlot,
    ActBag,ActMap,ActMark,ActTravel,ActJournal,ActTrack,ActCamp,ActUse,
    ActCamera,ActTripod,ActPhoto,ActZoomIn,ActZoomOut,ActNames,ActWhistle,ActHUD,ActCursor,ActPause,
    ActStats,ActFullscreen,ActRetry,ActConfirm,ActBack,ActGesture,ActDrop,ControlCount
};
constexpr int mouseShot=501,wheelUp=502,wheelDown=503,mouseUse=504;
// 低五位为 raylib 的按钮号，肩键作为组合键前缀。左摇杆四个方向保留模拟量。
constexpr int stickUp=18,stickDown=19,stickLeft=20,stickRight=21,padLB=32,padRB=64;

void PollControls();
bool UsingPad();
Vector2 MenuStick();
Vector2 GestureStick();
bool PadAvailable();
Vector2 MoveInput();
Vector2 LookInput(float dt);
float ZoomInput();
float SlotInput();
bool Pressed(int action);
bool Held(int action);
bool PadPressed(int action);
bool PadHeld(int action);
const char* Shortcut(int action);
const char* PadLabel(int code);
const char* KeyLabel(int code);
bool CanBind(int key);
int ReadBinding(bool pad);
bool ValidBinding(int action,int code,bool pad);
bool CanShare(int first,int second);
bool AssignBinding(int* list,int action,int code,bool pad);
