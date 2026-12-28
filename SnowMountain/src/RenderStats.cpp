#include "RenderStats.h"
#include "Settings.h"
#include "external/glad.h"
#include <cmath>

RenderStats frameStats,lastStats;
static PFNGLDRAWARRAYSPROC drawArraysGL=nullptr;
static PFNGLDRAWELEMENTSPROC drawElementsGL=nullptr;
static GLuint clipQuery=0;
static bool waitingForClip=false,queryActive=false;

// 独立于 F4 面板的异步计时。只取已完成的 GPU 结果，避免等待读回造成卡顿。
static GLuint renderTimer=0;
static bool timerPending=false,timerActive=false;
float gpuMs=0,resolutionFactor=1;
int visibleRanges=0,visibleAnimals=0;
double lastScaleTime=0;

void BeginRenderTimer(bool playing)
{
    if (!settings.autoRender) { resolutionFactor=1; }
    if (!GLAD_GL_VERSION_3_3 || (!settings.autoRender && !settings.showFPS)) { return; }
    if (!renderTimer) { glGenQueries(1,&renderTimer); }
    if (timerPending)
    {
        GLuint ready=0;
        glGetQueryObjectuiv(renderTimer,GL_QUERY_RESULT_AVAILABLE,&ready);
        if (!ready) { return; }
        GLuint64 ns=0;
        glGetQueryObjectui64v(renderTimer,GL_QUERY_RESULT,&ns);
        timerPending=false;
        float ms=float(ns)*.000001f;
        if (ms>0 && ms<500) { gpuMs=gpuMs>0?gpuMs+(ms-gpuMs)*.13f:ms; }
        // 旧版每 0.55 秒仅调整一档。持续超预算时更快降档，恢复画质时留出余量。
        // if (playing && settings.autoRender && GetTime()-lastScaleTime>.55)
        if (playing && settings.autoRender)
        {
            double now=GetTime();
            // 同时看当前值和滑动平均，避免单次快门或切屏抖动引起反复缩放。
            if (gpuMs>15.3f && ms>15.3f && now-lastScaleTime>.28)
            {
                float drop=gpuMs>21.f?.09375f:.0625f;
                resolutionFactor=fmaxf(.75f,resolutionFactor-drop);
                lastScaleTime=now;
            }
            else if (gpuMs<11.5f && ms<13 && now-lastScaleTime>1.0)
            {
                resolutionFactor=fminf(1,resolutionFactor+.03125f);
                lastScaleTime=now;
            }
        }
    }
    glBeginQuery(GL_TIME_ELAPSED,renderTimer);
    timerActive=true;
}

void EndRenderTimer()
{
    if (!timerActive) { return; }
    glEndQuery(GL_TIME_ELAPSED);
    timerPending=true;
    timerActive=false;
}

static void CountDraw(GLenum mode,GLsizei count)
{
    frameStats.calls++;
    // 仅在主相机绘制期间累计三角形，排除后处理和界面。
    if (frameStats.sceneCalls<0 && mode==GL_TRIANGLES) { frameStats.submitted+=count/3; }
}

static void GLAD_API_PTR CountArrays(GLenum mode,GLint first,GLsizei count)
{
    CountDraw(mode,count);
    drawArraysGL(mode,first,count);
}

static void GLAD_API_PTR CountElements(GLenum mode,GLsizei count,GLenum type,const void* indices)
{
    CountDraw(mode,count);
    drawElementsGL(mode,count,type,indices);
}

void BeginSceneStats(bool uiOnly)
{
    if (!settings.showFPS) { lastStats={}; return; }
    frameStats={};
    if (!uiOnly) { frameStats.sceneCalls=-1; }
    drawArraysGL=glad_glDrawArrays;
    drawElementsGL=glad_glDrawElements;
    glad_glDrawArrays=CountArrays;
    glad_glDrawElements=CountElements;
    if (uiOnly) { return; }

    // GPU 统计的是裁剪输出图元，不等于深度测试后屏幕可见的面数。
    if (!GLAD_GL_ARB_pipeline_statistics_query) { return; }
    if (!clipQuery)
    {
        GLint bits=0;
        glGetQueryiv(GL_CLIPPING_OUTPUT_PRIMITIVES_ARB,GL_QUERY_COUNTER_BITS,&bits);
        if (bits<=0) { return; }
        glGenQueries(1,&clipQuery);
    }
    if (waitingForClip)
    {
        GLuint ready=0;
        glGetQueryObjectuiv(clipQuery,GL_QUERY_RESULT_AVAILABLE,&ready);
        if (!ready) { return; } // 不等 GPU，避免调试面板本身导致卡顿。
        GLuint result=0;
        glGetQueryObjectuiv(clipQuery,GL_QUERY_RESULT,&result);
        lastStats.clipped=int(result);
        waitingForClip=false;
    }
    glBeginQuery(GL_CLIPPING_OUTPUT_PRIMITIVES_ARB,clipQuery);
    queryActive=true;
}

void EndSceneStats()
{
    if (!drawArraysGL) { return; }
    frameStats.sceneCalls=frameStats.calls;
    if (queryActive)
    {
        glEndQuery(GL_CLIPPING_OUTPUT_PRIMITIVES_ARB);
        queryActive=false;
        waitingForClip=true;
    }
}

void EndFrameStats()
{
    if (!drawArraysGL) { return; }
    // EndDrawing 已提交最后一批 UI，下一帧显示完整的调用数。
    glad_glDrawArrays=drawArraysGL;
    glad_glDrawElements=drawElementsGL;
    drawArraysGL=nullptr;
    frameStats.clipped=frameStats.sceneCalls?lastStats.clipped:-1;
    lastStats=frameStats;
}

// 实例化和多段绘制不经过普通绘制回调，只在统计开启时补记。
void CountBatchDraw(int count)
{
    if (drawArraysGL) { CountDraw(GL_TRIANGLES,count); }
}

void ReleaseRenderStats()
{
    if (clipQuery) { glDeleteQueries(1,&clipQuery); clipQuery=0; }
    if (renderTimer) { glDeleteQueries(1,&renderTimer); renderTimer=0; }
    timerPending=false;
    resolutionFactor=1;
    lastScaleTime=GetTime();
    gpuMs=0;
    waitingForClip=false;
    lastStats={};
}
