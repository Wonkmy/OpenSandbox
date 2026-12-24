#pragma once
#include "raylib.h"
#include "raymath.h"
#include <algorithm>
#include <cmath>

// 平移只跟随水平朝向，俯角不影响移动速度。按下时记住焦点，避免拖动滑条时带动相机。
inline void MoveOrbit(Vector3& focus,float& yaw,float& pitch,float& zoom,float speed,
                      bool overPanel,float nearZoom,float farZoom,bool screenPan=false)
{
    if (!IsWindowFocused()) { return; }
    static bool rotate=false,pan=false;
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) { rotate=!overPanel; }
    if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) { pan=!overPanel; }
    if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT)) { rotate=false; }
    if (!IsMouseButtonDown(MOUSE_BUTTON_RIGHT)) { pan=false; }
    Vector2 delta=GetMouseDelta();
    if (rotate)
    {
        yaw-=delta.x*.008f;
        pitch=std::clamp(pitch+delta.y*.008f,.12f,1.55f);
    }
    if (!overPanel) { zoom=std::clamp(zoom*powf(.87f,GetMouseWheelMove()),nearZoom,farZoom); }
    Vector3 right{cosf(yaw),0,-sinf(yaw)}, forward{-sinf(yaw),0,-cosf(yaw)};
    if (pan)
    {
        Vector3 up=forward;
        float units=zoom/std::max(1,GetScreenHeight());
        if (screenPan)
        {
            up=forward*sinf(pitch)+Vector3{0,cosf(pitch),0};
            units*=2*tanf(24*DEG2RAD);
        }
        focus+=(up*delta.y-right*delta.x)*units;
    }
    Vector3 move=forward*float(IsKeyDown(KEY_W)-IsKeyDown(KEY_S))
                +right*float(IsKeyDown(KEY_D)-IsKeyDown(KEY_A));
    if (Vector3LengthSqr(move)>0) { focus+=Vector3Normalize(move)*speed*std::min(.1f,GetFrameTime()); }
}
