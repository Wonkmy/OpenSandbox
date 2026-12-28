#pragma once

// 仅在本项目开启面板时统计。raylib 在批处理结束后才会真正提交绘制。
struct RenderStats
{
    int calls=0,sceneCalls=0,submitted=0,clipped=-1;
};
extern RenderStats frameStats,lastStats;
extern float gpuMs,resolutionFactor;
extern int visibleRanges,visibleAnimals;
extern double lastScaleTime;

void BeginRenderTimer(bool playing);
void EndRenderTimer();
void BeginSceneStats(bool uiOnly=false);
void EndSceneStats();
void EndFrameStats();
void CountBatchDraw(int count);
void ReleaseRenderStats();
