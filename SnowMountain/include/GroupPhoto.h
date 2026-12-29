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
void DrawTripod(const snow::net::Tripod& stand,int& triangles);
void DrawCountdown(const snow::net::Tripod& stand,bool own,bool framed=false);
bool SavePhotoTags(const std::string& path,const std::vector<PhotoTag>& tags);
void LoadPhotoTags(const std::string& path);
void DrawPhotoTools(Rectangle photo,const std::string& path);
