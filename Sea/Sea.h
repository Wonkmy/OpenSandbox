#pragma once
#include "raylib.h"

struct SeaConfig
{
    float amplitude=.62f, wavelength=7.5f, angle=.48f, detail=1, steepness=.5f;
    float roughness=.095f, ripples=.115f, scale=.7f, depth=2.1f, absorption=.85f;
    float ior=1.333f, reflection=.85f, caustics=.35f, foam=.95f;
    float threshold=.33f, foamScale=.68f, shore=.48f;
    Vector3 base{.015f,.22f,.34f}, crest{.24f,.84f,.76f};
    Vector3 sky{.24f,.53f,.88f};
    float azimuth=52, elevation=52, ambient=1.32f, sunlight=5, clouds=.45f;
    Vector2 drift{.012f,.006f};
    bool background=true,wire=false;
    int grid=352;
    float waterStep=-1; // 负值按镜头距离自动计算，正值指定间距，0 使用旧网格
    float nearClip=.1f, farClip=110;
    // 岛体、塔楼、双棕榈和旗帜的局部坐标与缩放。
    Vector4 sand{0,-.26f,0,1.36f}, tower{0,.24f,0,.61f};
    Vector4 palmA{-2,.16f,.6f,.84f}, palmB{2,.18f,-1,.63f}, flag{1.6f,.14f,1.3f,.9f};
    Vector4 hull{0,-.4f,0,.36f}, gun{0,.55f,1.45f,.5f};
    float ballScale=.61f;
};

float WaveHeight(Vector2 p, float time, const SeaConfig& sea);

struct Sea
{
    SeaConfig config;
    enum Part { Vessel, Pirate, Cannon, Ball, Sand, Tower, Palm, Flag, BlackFlag, Count };
    Model models[Count]{};
    Shader water{}, material{}, sky{};
    RenderTexture2D scene{};
    unsigned vao=0;
    unsigned calls=0,triangles=0,vertices=0,indices=0;
    void DrawPart(Model m,Vector3 pos,float scale);
    Camera3D camera{};
    bool Load();
    void Unload();
    void Begin(Camera3D view,float time);
    void IslandAt(Vector3 center,bool owned,float size=1);
    static Matrix ShipPose(float yaw,float pitch,float roll);
    void ShipAt(Vector3 pos,float yaw,float pitch,float roll,bool enemy,bool fixedGun=true);
    void End(float time,Vector4 wake={},float speed=0);
};
