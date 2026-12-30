#pragma once

struct ClimbSession;
struct ClimberPose;

// 随本次攀登重置，倒地和救援的最终结果由房间确认。
struct RescueControls
{
    bool down=false,spent=false,rising=false,finishing=false,release=false;
    unsigned target=0,nearby=0;
    double fellAt=0,sentAt=0,confirmedAt=0,nextTry=0;
    float giveUp=0,kneel=0,aim=-.46f;
};

bool TryDown();
bool UpdateRescue(ClimbSession& play,float dt);
void StopHelping();
void ApplyRescueCamera(ClimbSession& play);
void AnimateRescue(ClimberPose& pose,unsigned id,float dt);
void DrawRescueHUD();
