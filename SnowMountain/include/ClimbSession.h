#pragma once
#include "Landscape.h"
#include "Wilderness.h"

struct MountainScene;
enum class ClimbAction;

inline constexpr Vector3 climates[]={{.06f,0,.065f},{.83f,.055f,.2f},{.97f,.91f,.13f},{1,.81f,1}};
inline constexpr float eyeHeight=1.64f;

// 只保存原来在主循环中跨帧使用的状态。体力、物资和委托仍由 run 和 trip 管理。
struct ClimbSession
{
    MountainScene& world;
    Camera3D camera={{},{},{0,1,0},67,CAMERA_PERSPECTIVE};
    // 起点与光照在 Start 中按所选山脉初始化。
    // float x=Trail(startZ),z=startZ,y=Height(x,z)+eyeHeight;
    // float daylight=SunlightAt(x,z,sunDepth,lightVP),adapted=daylight;
    float x=0,z=startZ,y=eyeHeight,daylight=1,adapted=1;
    Vector2 floraTrail{};
    float yaw=.05f,pitch=.19f,time=0,stride=0,cycle=0;
    float driftTime=0; // 累积风吹位移，避免阵风突变时落叶跳帧。
    float cloudDrift=0; // 仅累计风雪对云层的额外位移。
    Vector3 climate=climates[0];
    int manual=-1;
    bool hud=true,locked=true;
    bool moving=false;
    unsigned char segment=0; // 只在重开或传送成功时切断远端轨迹。
    float restFade=0;
    float mapStillTime=1; // 原地观察不计移动，停稳一秒才能查看全山图。
    // 举机进度仅用于显示，按下快门不需要等动画结束。
    float cameraLift=0,previewZoom=1;

    // 本帧的环境和朝向由移动、声音、渲染及 HUD 共用。
    int mode=0;
    float altitude=0,snowAmount=0,wind=0,daylightFactor=1;
    float rainfall=0; // 同一片降水在暖区为雨，越过雪线后为雪。
    unsigned char shutter=0; // 每次实际触发快门递增，丢一个移动包也能看到动作。
    Vector4 weather{};
    Vector3 skySun{},flat{};
    FieldHazard hazard{};

    void Start(int choice);
    void TravelTo(int index);
    float Update();
    void HandleAction(ClimbAction action,int choice);

private:
    void Resume();
    void HandleScreens();
    void HandleControls();
    void UpdateWeather(float dt);
    float MovePlayer(float dt);
    void UpdateFootstepsAndCamera(float dt,float moved);
};
