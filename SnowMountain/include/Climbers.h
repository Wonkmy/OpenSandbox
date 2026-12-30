#pragma once
#include "raylib.h"
#include "SnowNet/RoomProtocol.h"
#include "GroupPhoto.h"

namespace snow::net { class RoomClient; }
struct ClimbSession;

// 第一人称只绘制同伴，三脚架镜头也绘制本人。姿态在网络包之间连续变化。
struct ClimberPose
{
    snow::net::Appearance look;
    Vector3 feet{},direction{},slope{};
    float ground=0;
    bool grounded=false;
    float camera=0,zoom=0,flash=0,lamp=0;
    float whistle=0;
    snow::net::Gesture gesture=snow::net::Gesture::None;
    float gestureTime=0;
    float down=0,brace=0,kneel=0,pull=0; // 倒地、撑地、施救屈膝和拉起同伴的权重
    float rescueProgress=-1;
    float Lowering() const { return down*.99f+brace*.08f+kneel*.53f; }
    float yaw=0,pitch=0,step=0,walk=0,sprint=0,slide=0,alpha=0,breath=0;
};

void SyncClimbers(snow::net::RoomClient& client,const ClimbSession& play);
void ClearClimbers();
void ApplyClimberLights(Shader shader,Vector3 eye,bool fromTripod);
float ClimberLightAt(Vector3 point);
void DrawClimbers(const ClimbSession& play,Camera3D view,Vector3 lamp,int& triangles,int& vertices,
                  bool fromTripod,std::vector<PhotoTag>* tags);
// void DrawGroupCountdown(Vector3 eye); // 旧版合影倒计时。
int DrawClimberModel(const ClimberPose& pose,const ClimbSession* scene,Vector3 lamp,float distance);
