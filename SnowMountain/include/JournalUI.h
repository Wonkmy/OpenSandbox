#pragma once
#include "raylib.h"

void CloseAlbum(bool exiting=false);
bool DrawJournal(int id,bool active);
bool DrawEncounter();
void DrawCameraReadout(Rectangle lcd,float zoom);
void DrawFieldHUD(bool hud,bool handheld,float x,float z);
