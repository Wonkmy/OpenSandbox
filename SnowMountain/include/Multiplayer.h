#pragma once
#include "MountainUI.h"
#include <string>

struct MountainScene;
struct ClimbSession;
namespace snow::net { struct RoomWorld; }
double OnlineSeconds();
const snow::net::RoomWorld& OnlineWorld();
int OnlineSpawnSlot();
void UpdateRoomPlayers(const ClimbSession& play);
Font RoomNameFont();

// 进入多人选山时才联网。单机背包和联机配装从不互相覆盖。
extern bool multiplayer;
extern int onlinePack[6];
extern const char* onlineEffects[6];
void OpenMultiplayer(int choice);
void EditOnlineProfile();
Font MakeNicknameFont(const std::string& names);
void ExitMultiplayer(int& choice);
bool UpdateMultiplayer();
bool DrawReconnectFrame();
bool LoadOnlineMountain(MountainScene& world,int choice);
void LeaveOnlineRoom(bool loadFailed=false);
void ShutdownMultiplayer();

bool PickingOnlineMountain();
bool DrawRealmSwitch(float x,bool active);
void BrowseRooms();
void DrawRoomEntry(int choice);
const char* MountainPopulation(int id);
bool DrawOnlineMenu(int& choice);
ClimbAction DrawRoomPanel(bool result);
void DrawRoomStatus(float x,float y);
