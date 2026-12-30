#pragma once
#include "Wildlife.h"
#include "GroupPhoto.h"
#include <vector>

// 每座山四项可选委托。登顶沿用原来的峰旗、计时和奖励，独立于委托。
enum JobKind { VisitSite, WildlifeShot, HighMarker, FireRest, CampNight, FindSupplies, VistaShot };
struct FieldJob { JobKind kind; int target,reward; const char* title; const char* hint; };
extern const FieldJob jobs[5][4];
void LocateVisitSite();
FieldJob SceneJob(int id,int index);

struct FieldTrip
{
    bool done[4]={},folded=false,camera=false;
    Camera3D tripod{};
    // double shutterAt=0; // 旧版到点自动拍照。现在架机和按快门是两个独立操作。
    bool tripodActive=false;
    double nextPreview=0; // 仅限制小窗刷新频率，曝光时始终重新渲染。
    double exposeAt=0,printAt=-1; // 本地快门和出片动画，均不阻塞场景或联网更新。
    bool tripodShot=false;
    bool printFromImage=false; // 本次出片改用原图缩略图，不能显示上一张的纹理。
    int paid[4]={}; // 本局实际领取额，首笔奖励不会在完成后变成再做的价格。
    int tracked=0,seen=0,species=0,finds=0;
    float zoom=1,flash=0,marked=0,shotHeight=0,fireTime=0,campTime=0;
    float search=0,nextEvent=0;
    std::vector<Vector2> spots;
    int event=-1,lastEvent=-1;
    Vector3 eventPlace{};
    bool atEvent=false;
    Vector3 tent{},across{};
    char message[192]={};
    float messageTime=0;
};
extern FieldTrip trip;
extern const char* encounterNames[3];
extern const char* encounterStory[3];

// 5 种当地哺乳动物、8 种共通动物与 5 座山的风景。图鉴直接索引照片，无额外存档依赖。
inline constexpr int landscapeTopic=5+WildCount-1;
inline constexpr int topicCount=landscapeTopic+5;
extern const char* subjects[topicCount];
extern int albumTopic;

void FieldMessage(const char* text);
int JobProgress(const FieldJob& job);
void ToggleCamp(float x,float z,Vector3 forward);
void DrawTent(float daylight,int& triangles);
bool CanCollect(int i);
void UpdateField(float x,float z,float moved,float dt,bool locked,Vector3 forward);
void DrawFind(float daylight,int& triangles);
void ResolveEncounter(int option);
const char* PhotoFolder();
bool PhotoReady(bool wait=false);
// 快门处统一读屏。调用后由 Photograph 接管原图，直至后台保存完成。
bool Photograph(float x,float z,std::vector<PhotoTag> tags,Image shot);
bool UpdatePhotoThumbnail(Texture2D& texture);
