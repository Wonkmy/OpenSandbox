#pragma once
#include "raylib.h"
#include <vector>

// 一次只开放一座未解锁山峰的漫游。费用和景点随山峰一起配置。
struct TrialArea
{
    int price;
    const char* name;
    const char* view;
    float left,right,entry,end,signX; // 纵向按离开营地的距离计
};
extern const TrialArea trialAreas[5];
extern int trialRequest;
extern bool trialPaymentFailed;
extern Vector3 trialSign;

bool DrawTrialConfirm(int id,bool& open);
bool InTrialArea(float x,float z);
bool TrialLookout(float x,float z,float radius);
bool NearTrialSign(float x,float z);
void BuildTrialArea(std::vector<Mesh>& meshes,std::vector<int>& kinds);
void PrepareTrialBoard();
void DrawTrialSign(int& triangles,float daylight);
void ReleaseTrialSign();
bool DrawTrialNotice();
