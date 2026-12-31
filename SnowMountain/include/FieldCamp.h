#pragma once
#include "raylib.h"
#include "SnowNet/RoomProtocol.h"

struct ClimbSession;
struct FieldLodge
{
    snow::net::Shelter hut{};
    float rampEnd=0,seconds=0,displayRepair=0;
    double impact=-10,refuel=-10;
    Vector3 hitPoint{};
};
struct FieldCampState
{
    std::array<FieldLodge,2> lodges{};
    std::vector<snow::net::ShelterSite> sites;
    int focus=0;
    double nextSite=0;
    bool stove=false,repair=false,nearHut=false;
    int pickup=-1;
    Texture2D glow{};
};
extern FieldCampState fieldCamp;
inline constexpr float rampLength=5.f,doorWidth=1.48f;

// 房间内的庇护所和地面物资。位置、库存和进度以服务端回执为准。
void StartFieldCamp();
void ClearFieldCamp();
void UpdateFieldCamp(const ClimbSession& play);
void AimFieldCamp(const ClimbSession& play,bool controls);
bool ShelterBlocks(float x,float z,float feet);
bool UnderRoof(Vector3 point);
float ShelterFloor(float x,float z,float ground);
bool StoveTargeted();
bool RepairTargeted();
int TransferItem(int slot);
void ConsumeOnline(int item);
void LoadLodgeArt(int id);
void UnloadLodgeArt();
void DrawFieldCamp(const ClimbSession& play,Camera3D view,Vector3 beam,int& triangles,int& vertices,int& meshCount);
void DrawFieldCampHUD(const ClimbSession& play);
