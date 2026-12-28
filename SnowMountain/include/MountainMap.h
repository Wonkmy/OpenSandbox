#pragma once

struct ClimbSession;
// 选山只看地貌，进山后才叠加本人的位置和标记。
bool DrawMapBadge(int id,float x,float y,bool interactive);
int MountainMapArea(int id);
float MountainMapDepth(int id);
void RefreshMountainMap();
// 仅用于进山后的 M 键全山图。
void BeginMapExploration();
void ExploreMap(float x,float z);
void SaveMapExploration();
void EndMapExploration();
bool DrawMountainMap(int id,const ClimbSession* play=nullptr);
void UnloadMountainMaps();
