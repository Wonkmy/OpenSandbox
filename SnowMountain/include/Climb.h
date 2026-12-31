#pragma once
#include "raylib.h"
#include "Rescue.h"
#include <vector>

struct Mountain { const char* name; int peak; const char* note; };
extern const Mountain routes[5];
extern const char* supplies[6];
extern const float kg[6];
extern const int limit[6];
extern int pack[6];
inline constexpr int guidePrice=20,lampPrice=10,lampSeconds=180,summitReward=30;
// 取消按局租赁，商店一次购买，装备可重复使用。
// static int GearCost() { return pack[4]*guidePrice+pack[5]*lampPrice; }
inline constexpr int price[]={4,6,8,24,guidePrice,lampPrice};
extern int coins,departureWeather;
inline constexpr float loadCost=.044f,loadSlow=.015f;
inline constexpr float walkSpeed=2.18f,sprintSpeed=4.2f;

enum ScreenState { Menu,Climbing,Backpack,Paused,Result,Markers,Entering,Journal,Encounter,TrialSign,RegionMap,SummitBoard };
// 多人把添柴放在生火包旁边，背包物资下标保持原样。
enum BarSlot { SlotFood,SlotDrink,SlotFire,SlotWood,SlotCoat,SlotLamp,SlotGuide,SlotMark,SlotTravel,SlotBag,SlotSignal,SlotPick,SlotCount };
struct Climb
{
    RescueControls aid;
    int selectedSlot=SlotFood,usedSlot=-1;
    float wheelRemainder=0;
    int items[6]={};
    bool lampOn=false;
    float battery=0; // 剩余照明秒数
    bool guiding=false,teleported=false,falling=false;
    float drop=0;
    float footY=0; // 物理落脚高度独立于相机的平滑和走路起伏。
    Vector2 slide{};
    // 放回背包只取消快捷使用，不减少库存或负重。
    bool equipped[4]={},coatOn=false;
    float energy=100,temp=36.8f,seconds=0,best=0,alt=0,air=16;
    unsigned summitMs=0; // 多人首次触旗后锁定个人成绩，仍然更新位置和体力。
    float pace=1,cost=0,recovery=0,cooling=0;
    float sprint=0;
    bool resting=false,warm=false;
    bool sheltered=false,stoveWarm=false;
    float blizzard=0;
    bool camping=false,returned=false;
    bool trial=false; // 单次试玩资格不写入存档。
    int jobsDone=0,jobGold=0;
    int startCoins=0,summitGold=0;
    bool bestEnding=false;
    int unlockedMountain=-1; // 只在本局首次解锁下一座山时显示提示。
    float fuel=0;
    unsigned fireUses=0;
    double fireHintUntil=0;
    Vector3 fire{};
    const char* outcome=nullptr;
    float distance=0,noticeTime=0;
    int stage=0;
    const char* notice=nullptr;
    bool newBest=false;
};

extern ScreenState screen;
extern Climb run;
extern int bestTimes[5];
extern bool reached[5],recordSaved;
extern bool hasBestEnd[5];
bool MountainUnlocked(int id);

// 每座山独立保存落脚点。海拔以实际地面高度换算，不再投影到主脊。
inline constexpr float unknownMarkerY=1e30f;
struct Marker { float x,z,yaw,y=unknownMarkerY; };
bool MarkerGround(const Marker& p,float& y);
extern std::vector<Marker> marks[5];
std::vector<Marker>& CurrentMarks();
extern int markPage;

float Weight(const int* items);
float GameHour();
float AirTemperature(float altitude,float cloud,float snow,float night);
float AltitudeAt(float x,float z,float footY);
float TravelCost(float x,float z,Marker p);
bool SaveProgress();
void LoadProgress();
void LoadTimes();
void NotifyClimb(const char* text);
void PrepareClimb(float x,float z,float dt,Vector3 forward,float altitude,
                         float wind,float snow,Vector3 climate,float night);
void UpdateClimb(float x,float z,float moved,float dt);
void DrawFire(float time,Vector3 p,float strength=1);
