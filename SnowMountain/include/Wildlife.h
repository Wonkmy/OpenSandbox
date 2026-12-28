#pragma once
#include "raylib.h"

enum WildKind { WildMammal, WildBird, WildLizard, WildButterfly, WildFrog, WildSnake, WildHeron, WildDeer, WildWolf, WildCount };

extern int picturedAnimal;
void ResetWildlife(float time);
void StartleWildlife(Vector3 origin);
void DrawWildlife(Vector3 player,float dt,float time,Vector4 weather,Vector3 lamp,float daylightFactor,int& triangles,
                         const Camera3D* shutter=nullptr);
void ClearWildlife();
