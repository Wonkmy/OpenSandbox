#include "Progression.h"
#include "Climb.h"
#include "ResourcePack.h"
#include "Expedition.h"
#include "Landscape.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <istream>
#include <ostream>
#include <string>

MountainResearch research[5];
int gearLevel[GearCount]={};

int CompletedJobs(int id) { return std::popcount(unsigned(research[id].jobs)); }
int TotalJobs()
{
    int total=0;
    for (int i=0;i<5;i++) { total+=CompletedJobs(i); }
    return total;
}

int RecordedAnimals(int id)
{
    return std::popcount(unsigned(research[id].photos & ((1<<landscapeTopic)-1)));
}

bool SurveyReady(int id)
{
    // 每座山需要本地代表动物、另一种动物和本山风景，拍摄顺序和局数不限。
    int photos=research[id].photos;
    return research[id].jobs==15 && (photos&(1<<id)) && RecordedAnimals(id)>=2 &&
           (photos&(1<<(landscapeTopic+id)));
}

bool ClaimSurvey(int id)
{
    if (run.trial || !MountainUnlocked(id) || research[id].claimed || !SurveyReady(id)) { return false; }
    research[id].claimed=true;
    coins+=surveyReward;
    if (SaveProgress()) { return true; }
    coins-=surveyReward;
    research[id].claimed=false;
    return false;
}

int JobPay(int id,int index)
{
    int amount=jobs[id][index].reward;
    return (research[id].jobs&(1<<index))?(amount+1)/2:amount+3;
}

int PhotoPay(int id,int topic)
{
    if (research[id].photos&(1<<topic)) { return 0; }
    return topic==id?5:2;
}

int SummitPay(int id)
{
    // 徒步保留原奖励。传送后按真实步行里程逐渐恢复，避免反复传到峰旗旁刷满额。
    if (!run.teleported) { return summitReward; }
    float walked=std::clamp(run.distance/(profiles[id].length*.65f),0.f,1.f);
    return 6+int(std::round((summitReward-6)*walked));
}

bool UpgradeGear(int slot)
{
    if (screen!=Menu || run.trial || slot<0 || slot>=GearCount) { return false; }
    if ((slot==CoatLining && !pack[3]) || (slot==LampCell && !pack[5])) { return false; }
    int level=gearLevel[slot];
    if (level>=maxGearLevel || TotalJobs()<upgradeJobs[level] || coins<upgradePrice[level]) { return false; }
    coins-=upgradePrice[level];
    gearLevel[slot]++;
    if (SaveProgress()) { return true; }
    gearLevel[slot]--;
    coins+=upgradePrice[level];
    return false;
}

// 面板与实战共用数值。前三项为百分数，头灯为秒数。
int GearEffect(int slot,int level)
{
    constexpr int base[]={0,25,38,lampSeconds},gain[]={8,6,4,30};
    return base[slot]+gain[slot]*level;
}
// 背带只减轻负重对步速和体力的影响，10 kg 容量和物品实际重量不变。
float LoadPenalty(float weight) { return weight*(1.f-.01f*GearEffect(PackStraps,gearLevel[PackStraps])); }
float TentRecovery() { return 1.f+.01f*GearEffect(TentLining,gearLevel[TentLining]); }
int CoatProtection() { return GearEffect(CoatLining,gearLevel[CoatLining]); }
int LampCapacity() { return GearEffect(LampCell,gearLevel[LampCell]); }

void WriteProgression(std::ostream& file)
{
    file<<"Survey1";
    for (int level:gearLevel) { file<<' '<<level; }
    file<<'\n';
    for (const auto& r:research) { file<<r.jobs<<' '<<r.photos<<' '<<int(r.claimed)<<'\n'; }
}

void ReadProgression(std::istream& file)
{
    std::string section;
    if (file>>section && section=="Survey1")
    {
        for (int& level:gearLevel)
        {
            int saved=0;
            if (!(file>>saved)) { return; }
            level=std::clamp(saved,0,maxGearLevel);
        }
        for (auto& r:research)
        {
            int savedJobs=0,photos=0,claimed=0;
            if (!(file>>savedJobs>>photos>>claimed)) { return; }
            r={savedJobs&15,photos&((1<<topicCount)-1),claimed==1};
        }
        return;
    }
    // 旧版只有最佳结局能证明四项全完成。按旧照片文件名迁移图鉴，不重复补发金币。
    for (int i=0;i<5;i++) { if (hasBestEnd[i]) { research[i].jobs=15; } }
    // 从当前版本的相册补全旧图鉴，正式版首次启动已复制旧照片。
    // if (!DirectoryExists(SNOW_SAVE("FieldJournal"))) { return; }
    // auto files=LoadDirectoryFilesEx(SNOW_SAVE("FieldJournal"),".png",false);
    if (!DirectoryExists(photoDirectory)) { return; }
    auto files=LoadDirectoryFilesEx(photoDirectory,".png",false);
    for (unsigned i=0;i<files.count;i++)
    {
        int topic=-1,id=-1;
        long long stamp=0;
        if (std::sscanf(GetFileName(files.paths[i]),"%lld_%d_%d.png",&stamp,&topic,&id)==3 &&
            id>=0 && id<5 && topic>=0 && topic<topicCount)
        {
            research[id].photos|=1<<topic;
        }
    }
    UnloadDirectoryFiles(files);
}
