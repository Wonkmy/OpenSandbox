#pragma once

#include "raylib.h"
void ShopIcon(int i,float x,float y,float size,Color c);
extern bool packing,bagBinding;
extern bool terrainLoadFailed;

void OpenClimbBackpack();
bool DrawBaseShop(int choice);
bool DrawBackpack(bool shop=false);
