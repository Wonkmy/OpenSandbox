#pragma once
#include "raylib.h"
#include <vector>

extern const Vector3 sun;

// 一座山的渲染资源从点击开始攀登时创建，重试复用，返回选山或退出时释放。
struct MountainScene
{
    RenderTexture2D entrance{};
    float fadeRemaining=0;
    Shader land{},sky{},depth{},display{};
    RenderTexture frameTarget{},shadow{},peaks{};
    Material surface{},caster{};
    Texture2D flake{};
    Texture2D fieldCamera{};
    RenderTexture2D cameraBackdrop{},tripodPreview{},photoPrint{};
    Texture2D photoFallback{}; // GPU 缩放失败时才分配，独立于可能不可用的帧缓冲。
    // 场景专用材质使用纹理单元 7～15，避免越过 raylib 的 Material.maps 数组。
    Texture2D scenicMaps[9]{},cloudPanorama{};
    int exposureLoc=-1;
    std::vector<Mesh> meshes;
    std::vector<int> kinds;
    Matrix lightVP{},ridgeVP{};
    Image sunDepth{};

    void DrawEntrance(float alpha) const;
    void ShowLoading(const char* name,int percent,bool startup=false);
    float SunlightAt(float x,float z) const;
    bool Load(int choice);
    void Release();

private:
    void ClearScenicMaps();
    bool LoadScenicMaps();
    bool LoadSceneResources();
    void AdjustMarkers();
    void BakeLocalShadow(Vector3 focus);
    void BakeRidgeShadow(Vector3 focus);
    bool BuildMountain(const char* title,int begin,int end);
};
