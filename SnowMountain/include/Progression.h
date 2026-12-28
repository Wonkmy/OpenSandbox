#pragma once
#include <iosfwd>

// 跨局调查与本局委托分开保存，历史记录不参与 BEST END 判定。
struct MountainResearch
{
    int jobs=0,photos=0;
    bool claimed=false;
};
extern MountainResearch research[5];
inline constexpr int surveyReward=18;
int CompletedJobs(int id);
int TotalJobs();
int RecordedAnimals(int id);
bool SurveyReady(int id);
bool ClaimSurvey(int id);
int JobPay(int id,int index);
int PhotoPay(int id,int topic);
int SummitPay(int id);

enum GearSlot { PackStraps, TentLining, CoatLining, LampCell, GearCount };
inline constexpr int maxGearLevel=3;
inline constexpr int upgradePrice[]={18,34,52};
inline constexpr int upgradeJobs[]={0,4,8};
extern int gearLevel[GearCount];
bool UpgradeGear(int slot);
int GearEffect(int slot,int level);
float LoadPenalty(float weight);
float TentRecovery();
int CoatProtection();
int LampCapacity();

void WriteProgression(std::ostream& file);
void ReadProgression(std::istream& file);
