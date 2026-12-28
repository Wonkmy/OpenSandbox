#pragma once
#include "raylib.h"

struct ClimbSession;

// 每座高山只发生一种局地灾害，等待、预警、影响三段共用本局时间。
struct FieldHazard
{
    float wait=13,elapsed=0,strength=0;
    Vector3 center{},uphill{};
    bool exposed=false,hit=false;
};

void UpdateHazard(ClimbSession& play,float dt);
void ApplyExposure(FieldHazard& hazard);
void DrawHazardNotice(const FieldHazard& hazard);
void DrawWilderness(const ClimbSession& play,const Camera3D& camera,int& triangles);
