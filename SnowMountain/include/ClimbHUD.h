#pragma once
#include "Landscape.h"

int DrawMarkers(float x,float z);
void BuildTrailMap(float centerX=0,float centerZ=startZ,bool gradual=false);
void ReleaseTrailMap();
Vector2 RouteDirection(float x,float z);
float DrawClimbVitals(float left,float y);
void DrawClimbHUD(float z,float x,Vector3 forward,int weatherIcon,const char* skyName,bool automatic,bool locked,bool hud);
