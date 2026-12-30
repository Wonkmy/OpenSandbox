#pragma once
#include "GroupPhoto.h"
#include <future>

struct ClimbSession;
enum class ClimbAction;
void StartSummit();
void ResetSummit();
void ReachSummit();
void ReturnToSummit(ClimbSession& play);
bool UpdateSummit(ClimbSession& play);
bool NearSummitBoard(const ClimbSession& play);
void DrawSummitBoard(int& triangles,Vector3 eye,float light);
ClimbAction DrawSummitList();
void DrawSummitHUD(const ClimbSession& play);
bool SummitCountdown();
bool SummitBusy();
bool SummitShutter(bool ready,bool& shoot);
bool SummitExposing();
float SummitCheerTime(std::uint32_t id);
bool SubmitSummitPhoto(Image shot,const std::vector<PhotoTag>& tags,std::packaged_task<void()> preview);
void UpdateSummitPhoto();
void FinishSummitPhoto();
