#include "Controls.h"
#include "Settings.h"
#include "raymath.h"
#include <algorithm>
#include <cmath>
#include <string>

namespace
{
int pad=-1,pressedPad=0;
bool usingPad=false,stickNeutral=true;
bool waitLookCenter=false;
Vector2 moveStick{},lookStick{};

Vector2 ReadStick(int x,int y)
{
    Vector2 v={GetGamepadAxisMovement(pad,x),GetGamepadAxisMovement(pad,y)};
    float length=Vector2Length(v),dead=settings.deadzone*.01f;
    if (length<=dead) { return {}; }
    return Vector2Scale(v,Clamp((length-dead)/(1-dead),0,1)/length);
}

int Shoulder()
{
    int left=IsGamepadButtonDown(pad,GAMEPAD_BUTTON_LEFT_TRIGGER_1)?padLB:0;
    int right=IsGamepadButtonDown(pad,GAMEPAD_BUTTON_RIGHT_TRIGGER_1)?padRB:0;
    return left+right;
}

bool IsPadKey(int code)
{
    int b=code%32;
    return code>0 && code<padLB+padRB && b>0 && b<=GAMEPAD_BUTTON_RIGHT_THUMB &&
        b!=GAMEPAD_BUTTON_MIDDLE && b!=GAMEPAD_BUTTON_LEFT_TRIGGER_1 && b!=GAMEPAD_BUTTON_RIGHT_TRIGGER_1;
}

float MoveValue(int action)
{
    if (IsKeyDown(settings.keys[action])) { return 1; }
    switch (settings.pads[action])
    {
    case stickUp: return fmaxf(0,-moveStick.y);
    case stickDown: return fmaxf(0,moveStick.y);
    case stickLeft: return fmaxf(0,-moveStick.x);
    case stickRight: return fmaxf(0,moveStick.x);
    default: return PadHeld(action)?1.f:0.f;
    }
}
}

// 每帧读一次，设置、界面和角色使用同一份状态。拔掉手柄立即清空摇杆。
void PollControls()
{
    pressedPad=0;
    moveStick=lookStick={};
    if (pad<0 || !IsGamepadAvailable(pad))
    {
        waitLookCenter=false;
        pad=-1;
        for (int i=0;i<4;++i) { if (IsGamepadAvailable(i)) { pad=i; break; } }
        usingPad=false;
    }
    if (!IsWindowFocused()) { return; }
    if (pad>=0)
    {
        moveStick=ReadStick(GAMEPAD_AXIS_LEFT_X,GAMEPAD_AXIS_LEFT_Y);
        lookStick=ReadStick(GAMEPAD_AXIS_RIGHT_X,GAMEPAD_AXIS_RIGHT_Y);
        if (Vector2LengthSqr(lookStick)<.01f) { waitLookCenter=false; }
        for (int b=1;b<=GAMEPAD_BUTTON_RIGHT_THUMB;++b)
        {
            if (!IsGamepadButtonPressed(pad,b)) { continue; }
            usingPad=true;
            if (IsPadKey(b)) { pressedPad=Shoulder()+b; }
        }
        // 打开改键框时摇杆可能还在移动光标，先回中再采集方向。
        if (!settingsOpen || binding<0) { stickNeutral=Vector2LengthSqr(moveStick)<.04f; }
        if (Vector2LengthSqr(moveStick)+Vector2LengthSqr(lookStick)>.0025f) { usingPad=true; }
    }
    // 鼠标被窗口锁定时忽略细小漂移，避免提示在两个设备间闪动。
    if (Vector2LengthSqr(GetMouseDelta())>1 || GetMouseWheelMove()!=0 ||
        IsMouseButtonPressed(MOUSE_BUTTON_LEFT) || IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) { usingPad=false; }
    if (usingPad)
    {
        for (int key:settings.keys)
        {
            if (key<mouseShot && IsKeyPressed(key)) { usingPad=false; break; }
        }
    }
}

bool UsingPad() { return usingPad && pad>=0; }
Vector2 MenuStick() { return moveStick; }
Vector2 GestureStick()
{
    // 十字键先松开时，等右摇杆回中再恢复转向，避免合影镜头突然偏转。
    waitLookCenter=Vector2LengthSqr(lookStick)>=.01f;
    return lookStick;
}
bool PadAvailable() { return pad>=0; }
bool PadPressed(int action)
{
    int code=settings.pads[action];
    return pad>=0 && IsWindowFocused() && IsPadKey(code) && Shoulder()==code/32*32 && IsGamepadButtonPressed(pad,code%32);
}
bool PadHeld(int action)
{
    int code=settings.pads[action];
    return pad>=0 && IsWindowFocused() && IsPadKey(code) && Shoulder()==code/32*32 && IsGamepadButtonDown(pad,code%32);
}
bool Pressed(int action)
{
    if (!IsWindowFocused()) { return false; }
    if (PadPressed(action)) { return true; }
    switch (int key=settings.keys[action])
    {
    case mouseShot: return IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    case mouseUse: return IsMouseButtonPressed(MOUSE_BUTTON_RIGHT);
    case wheelUp: return GetMouseWheelMove()>0;
    case wheelDown: return GetMouseWheelMove()<0;
    default: return IsKeyPressed(key);
    }
}
bool Held(int action)
{
    if (settings.keys[action]==mouseUse)
    {
        return IsWindowFocused() && (PadHeld(action) || IsMouseButtonDown(MOUSE_BUTTON_RIGHT));
    }
    return IsWindowFocused() && (PadHeld(action) || IsKeyDown(settings.keys[action]));
}
Vector2 MoveInput()
{
    if (!IsWindowFocused()) { return {}; }
    Vector2 v={MoveValue(ActRight)-MoveValue(ActLeft),MoveValue(ActForward)-MoveValue(ActBackward)};
    return Vector2ClampValue(v,0,1);
}
Vector2 LookInput(float dt)
{
    // 鼠标按位移，右摇杆按每秒转角。小幅拨动可微调取景，满幅可快速转身。
    Vector2 mouse=Vector2Scale(GetMouseDelta(),.002f*settings.sensitivity*.01f);
    if (waitLookCenter) { return mouse; }
    float speed=settings.stickSpeed*.01f*dt*(.65f+2.45f*Vector2Length(lookStick));
    return Vector2Add(mouse,Vector2Scale(lookStick,speed));
}
// 一帧可能滚过多格，保留滚轮的实际增量。键盘和手柄每按一次走一格。
static float InputSteps(int action)
{
    if (PadPressed(action)) { return 1.f; }
    int key=settings.keys[action];
    if (key==wheelUp || key==wheelDown)
    {
        float wheel=GetMouseWheelMoveV().y;
        return fmaxf(0,key==wheelUp?wheel:-wheel);
    }
    return Pressed(action)?1.f:0.f;
}
float ZoomInput() { return InputSteps(ActZoomIn)-InputSteps(ActZoomOut); }
float SlotInput() { return InputSteps(ActNextSlot)-InputSteps(ActPrevSlot); }

const char* KeyLabel(int code)
{
    // 返回稳定的字符串，多个键名一起排版时不占用 TextFormat 的循环缓冲。
    static std::string names[mouseUse+1];
    static bool ready=false;
    if (!ready)
    {
        for (int k=KEY_ZERO;k<=KEY_NINE;++k) { names[k]=char(k); }
        for (int k=KEY_A;k<=KEY_Z;++k) { names[k]=char(k); }
        for (int k=KEY_F1;k<=KEY_F12;++k) { names[k]="F"+std::to_string(k-KEY_F1+1); }
        for (int k=KEY_KP_0;k<=KEY_KP_9;++k) { names[k]="Num"+std::to_string(k-KEY_KP_0); }
        for (char c:std::string("',-./;=[\\]" "\x60")) { names[int(c)]=c; }
        names[KEY_SPACE]="空格"; names[KEY_TAB]="Tab"; names[KEY_ESCAPE]="Esc"; names[KEY_ENTER]="Enter";
        names[KEY_LEFT_SHIFT]="Shift"; names[KEY_LEFT_CONTROL]="Ctrl"; names[KEY_LEFT_ALT]="Alt";
        names[KEY_RIGHT_SHIFT]="RShift"; names[KEY_RIGHT_CONTROL]="RCtrl"; names[KEY_RIGHT_ALT]="RAlt";
        names[KEY_UP]="Up"; names[KEY_DOWN]="Down"; names[KEY_LEFT]="Left"; names[KEY_RIGHT]="Right";
        names[KEY_PAGE_UP]="PgUp"; names[KEY_PAGE_DOWN]="PgDn"; names[KEY_HOME]="Home"; names[KEY_END]="End";
        names[KEY_INSERT]="Ins"; names[KEY_DELETE]="Del"; names[KEY_BACKSPACE]="Bksp";
        names[KEY_KP_ADD]="Num+"; names[KEY_KP_SUBTRACT]="Num-"; names[KEY_KP_ENTER]="NumEnt";
        names[KEY_KP_MULTIPLY]="Num*"; names[KEY_KP_DIVIDE]="Num/"; names[KEY_KP_DECIMAL]="Num.";
        names[mouseShot]="左键"; names[mouseUse]="右键"; names[wheelUp]="滚轮上"; names[wheelDown]="滚轮下";
        ready=true;
    }
    return code>0 && code<=mouseUse && !names[code].empty()?names[code].c_str():"?";
}

const char* PadLabel(int code)
{
    static const char* names[]={"?","上","右","下","左","Y","B","A","X","LB","LT","RB","RT",
                                "View","Home","Start","LS","RS","LS上","LS下","LS左","LS右"};
    if (code>=stickUp && code<=stickRight) { return names[code]; }
    if (!IsPadKey(code)) { return "?"; }
    static std::string labels[padLB+padRB];
    if (labels[code].empty())
    {
        int b=code%32;
        const char* prefix=code>=padRB?"RB+":code>=padLB?"LB+":b<=4?"十字":"";
        labels[code]=std::string(prefix)+names[b];
    }
    return labels[code].c_str();
}
const char* Shortcut(int action)
{
    return UsingPad()?PadLabel(settings.pads[action]):KeyLabel(settings.keys[action]);
}
bool CanBind(int code)
{
    return code>0 && code<mouseShot && KeyLabel(code)[0]!='?';
}
int ReadBinding(bool controller)
{
    if (!IsWindowFocused()) { return 0; }
    // 手柄用户即使选中了键盘列，也能用双肩键退出录入。
    if (pad>=0 && Shoulder()==padLB+padRB) { return -1; }
    if (!controller)
    {
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) { return mouseShot; }
        if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) { return mouseUse; }
        if (GetMouseWheelMove()!=0) { return GetMouseWheelMove()>0?wheelUp:wheelDown; }
        return GetKeyPressed();
    }
    if (pad<0) { return 0; }
    if (pressedPad) { return pressedPad; }
    if (Vector2LengthSqr(moveStick)<.04f) { stickNeutral=true; }
    if (!stickNeutral || Vector2LengthSqr(moveStick)<.56f) { return 0; }
    stickNeutral=false;
    if (fabsf(moveStick.x)>fabsf(moveStick.y)) { return moveStick.x>0?stickRight:stickLeft; }
    return moveStick.y>0?stickDown:stickUp;
}
bool ValidBinding(int action,int code,bool controller)
{
    if (controller) { return IsPadKey(code) || (action<=ActRight && code>=stickUp && code<=stickRight); }
    if (code==mouseShot) { return action==ActPhoto; }
    if (code==mouseUse) { return action==ActUseSlot; }
    if (code==wheelUp || code==wheelDown) { return action==ActZoomIn || action==ActZoomOut || action==ActPrevSlot || action==ActNextSlot; }
    return CanBind(code) && (code!=KEY_ESCAPE || action==ActBack);
}
bool CanShare(int a,int b)
{
    // 单人委托和多人三脚架、攀登暂停和断线重试不会同时响应。
    if (a>b) { std::swap(a,b); }
    // 拍照（含三脚架）独占变焦和快门，平时才响应快捷栏。
    if (a>=ActPrevSlot && a<=ActUseSlot && b>=ActPhoto && b<=ActZoomOut) { return true; }
    return (a==ActTrack && b==ActTripod) || (a==ActPause && b==ActRetry);
}
bool AssignBinding(int* list,int action,int code,bool controller)
{
    if (!ValidBinding(action,code,controller)) { return false; }
    if (list[action]==code) { return true; }
    int other=-1;
    for (int i=0;i<ControlCount;++i)
    {
        if (list[i]!=code || CanShare(action,i)) { continue; }
        if (other>=0 || !ValidBinding(i,list[action],controller)) { return false; }
        other=i;
    }
    if (other>=0)
    {
        for (int i=0;i<ControlCount;++i)
        {
            if (i!=action && list[i]==list[action] && !CanShare(i,other)) { return false; }
        }
        list[other]=list[action];
    }
    list[action]=code;
    return true;
}
