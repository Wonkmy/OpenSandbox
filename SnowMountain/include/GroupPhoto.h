#pragma once
#include "raylib.h"
#include "SnowNet/RoomProtocol.h"
#include <string>
#include <vector>

struct PhotoTag
{
    std::uint32_t id=0;
    std::string name;
    float x=0,y=0; // 图片上的归一化坐标，随预览和原图等比缩放。
    bool self=false;
};

snow::net::Tripod LocalTripod();
void DrawTripod(const snow::net::Tripod& stand,int slot,int& triangles);
struct TripodTimer
{
    const snow::net::Member* owner;
    std::uint32_t untilMs;
};
void DrawCountdown(double now,bool framed,const std::vector<TripodTimer>& nearby);
bool SavePhotoTags(const std::string& path,const std::vector<PhotoTag>& tags);
void LoadPhotoTags(const std::string& path);
void DrawPhotoTools(Rectangle photo,const std::string& path);
