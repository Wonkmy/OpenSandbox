#pragma once
#include "raylib.h"
#include <cstdint>

struct ClimbSession;
struct ClimberPose;

Texture2D GestureSheet();
void CancelGestureWheel();
void UpdateGestureWheel(const ClimbSession& play);
bool GestureInputActive();
bool GestureWheelOpen();
void DrawGestureHUD(bool feedback);
void AnimateGesture(ClimberPose& pose,std::uint32_t id);
void DrawGestureBadge(const ClimberPose& pose,float size,float alpha);
