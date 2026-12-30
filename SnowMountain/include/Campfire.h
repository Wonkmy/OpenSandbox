#pragma once
#include "raylib.h"

struct ClimbSession;
void ResetCampfires();
void UpdateCampfires(const ClimbSession& play);
void AimCampfire(const ClimbSession& play);
bool FireTargeted();
void ApplyFireLights(Shader shader,Vector3 eye);
void DrawCampfires(const ClimbSession& play,Camera3D view,int& triangles);
void DrawCampfireHUD(const ClimbSession& play);
