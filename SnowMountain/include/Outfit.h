#pragma once
#include "raylib.h"
#include "SnowNet/RoomProtocol.h"

Color OutfitColor(int index);
snow::net::Appearance LoadOutfit();
bool SaveOutfit(const snow::net::Appearance& look);
void DrawOutfit(snow::net::Appearance& look,const snow::net::Appearance& saved);
void UnloadOutfitPreview();
