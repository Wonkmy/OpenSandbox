#pragma once
#include "raylib.h"
#include <vector>

extern const Vector3 sun;
Shader SceneryShader(const char* vertex,const char* fragment);

// 联机云海只保存房间共用的天气参数和 GPU 资源。主视角与三脚架分别取景。
struct CloudSea
{
    Shader volume{},resolve{};
    unsigned noise=0,depthCopy=0,buffer=0,field=0;
    int width=0,height=0;
    Vector4 layer{},flow{};
    float overcast=0,billow=0;

    void Load(Shader volumeShader,Shader resolveShader);
    void Release();
    void Update(float seconds,Vector3 front,float daylight,int realm,int room);
    void Draw(Vector3 eye,Vector3 skySun,float daylight,unsigned vao);
};

// 一座山的渲染资源从点击开始攀登时创建，重试复用，返回选山或退出时释放。
struct MountainScene
{
    RenderTexture2D entrance{};
    float fadeRemaining=0;
    Shader land{},sky{},depth{},display{};
    CloudSea clouds;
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
