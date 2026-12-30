#pragma once
#include "raylib.h"
#include <atomic>

// 主线程写入，音频回调只读取各通道的原子值。
extern std::atomic<float> windLevel,walking,brookGain;
extern std::atomic<float> fireGain;
extern std::atomic<bool> splash,uiClick,cameraShutter;
extern std::atomic<int> footstep;
extern std::atomic<float> windGain,stepGain,breathGain,clickGain;

void WildlifeSound(int type,float distance);
void WildernessSound(float flies,float gnats,float rocks,float gust);
void WindAudio(void *data,unsigned frames);
Texture2D FlakeTexture();
int Snowfall(Camera3D cam,Texture2D tex,float time,float dt,float wind,float fog,float amount,float daylight,int& sceneTriangles,bool fromTripod=false);
