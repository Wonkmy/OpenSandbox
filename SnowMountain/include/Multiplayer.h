#pragma once
#include "MountainUI.h"
#include <string>

struct MountainScene;
struct ClimbSession;
namespace snow::net { struct RoomWorld; class RoomClient; }
snow::net::RoomClient& OnlineClient();
double OnlineSeconds();
const snow::net::RoomWorld& OnlineWorld();
int OnlineSpawnSlot();
void UpdateRoomPlayers(const ClimbSession& play);
Font RoomNameFont();

// 进入多人大厅时才探测配置中的服务器。单机背包和联机配装互相独立。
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
bool EditingNickname();
bool LobbyBlocked();
bool BeginOfflineCards();
void BrowseRooms();
void DrawLobbyControls(int& choice);
int OnlinePlayers(int id);
const char* MountainPopulation(int id);
bool DrawOnlineMenu(int& choice);
ClimbAction DrawRoomPanel(bool result);
float DrawRoomStatus(float x,float y);
