#include "MountainScene.h"
#include "Biomes.h"
#include "FieldCamp.h"
#include "Multiplayer.h"
#include "Climb.h"
#include "ClimbHUD.h"
#include "Expedition.h"
#include "Landscape.h"
#include "MountainMap.h"
#include "MountainMesh.h"
#include "MountainUI.h"
#include "RenderStats.h"
#include "SceneBatch.h"
#include "TerrainCache.h"
#include "SettingsUI.h"
#include "Wildlife.h"
#include "Wind.h"
#include "Trial.h"
#include "raymath.h"
#include "rlgl.h"
#include <algorithm>
#include <cmath>

const Vector3 sun=Vector3Normalize({-.62f,.67f,-.43f});
static constexpr int localShadowSize=3072,ridgeShadowSize=2048;

// 只接管内置素材。相册读取的玩家照片继续使用原来的文件接口。
static Texture2D SceneryTexture(const char* path)
{
#ifdef SNOW_PACKED_TERRAIN
    auto bytes=ReadResource(path);
    if (bytes.empty()) { return {}; }
    Image image=LoadImageFromMemory(".png",bytes.data(),int(bytes.size()));
    if (!IsImageValid(image)) { return {}; }
    Texture2D texture=LoadTextureFromImage(image);
    UnloadImage(image);
    return texture;
#else
    return LoadTexture(path);
#endif
}

Shader SceneryShader(const char* vertex,const char* fragment)
{
#ifdef SNOW_PACKED_TERRAIN
    auto vs=vertex?ReadResource(vertex):std::vector<unsigned char>{};
    auto fs=ReadResource(fragment);
    if ((vertex && vs.empty()) || fs.empty()) { return {}; }
    vs.push_back(0); fs.push_back(0);
    return LoadShaderFromMemory(vertex?reinterpret_cast<const char*>(vs.data()):nullptr,
                                reinterpret_cast<const char*>(fs.data()));
#else
    return LoadShader(vertex,fragment);
#endif
}

void MountainScene::DrawEntrance(float alpha) const
{
    DrawTexturePro(entrance.texture,{0,0,float(entrance.texture.width),-float(entrance.texture.height)},
        {0,0,float(GetScreenWidth()),float(GetScreenHeight())},{0,0},0,Fade(WHITE,alpha));
}

void MountainScene::ShowLoading(const char* name,int percent,bool startup)
{
#ifdef SNOW_TERRAIN_BAKER
    // 离线工具只使用隐藏的 OpenGL 上下文，不绘制菜单或加载画面。
    return;
#endif
    // 按已完成的加载步骤刷新，避免每个小步骤都等待一次垂直同步。
    static double lastDraw=0;
    // 每个阶段开始时至少显示一帧，避免下一步耗时较长时仍停留在上一步。
    bool stageStart=percent==20 || percent==76 || percent==89;
    if (!startup && !stageStart && percent>0 && percent<100 && GetTime()-lastDraw<.033) { return; }
    lastDraw=GetTime();
    UpdateRenderPanel(true);
    BeginSceneStats(true);
    BeginDrawing();
    // 仅缓存正式加载的最后一帧，调试面板独立绘制，避免过渡期间出现重影。
    if (!startup && percent==100)
    {
        entrance=LoadRenderTexture(GetScreenWidth(),GetScreenHeight());
        if (IsRenderTextureValid(entrance))
        {
            BeginTextureMode(entrance);
            fadeRemaining=.8f;
        }
        else { UnloadRenderTexture(entrance); entrance={}; }
    }
    ClearBackground({13,29,45,255});
    if (entrance.id) { rlColorMask(true,true,true,false); }
    frontMenu=true;
    LayoutUI();
    DrawLoadingPrint(mountain,name,percent,startup);
    frontMenu=false;
#if 0 // 旧版使用程序绘制的小卡片和天空，仍保留进度分段及入场渐变。
    float progress=percent*.01f;
    if (startup)
    {
        DrawBanner(Banner::Summit,0,168,1280,256,.12f);
        Postcard(mountain,546,199);
        CenterText(640,410,name,32,paper);
        Label(460,466,"正在准备补给站",18,teal);
        CenterText(793,464,TextFormat("%d%%",percent),20,gold);
        Meter(460,502,360,progress,teal);
    }
    else
    {
        Postcard(mountain,0,0,true);
        Label(112,484,name,52,paper);
        Label(114,545,TextFormat("%d m",int(routes[mountain].peak)),22,gold);
#ifdef SNOW_PACKED_TERRAIN
        const char* stage=percent<20?"正在加载材质":percent<89?"正在加载山体":"正在加载光照";
#else
        const char* stage=percent<20?"正在加载材质":percent<76?"正在生成山体":percent<89?"正在布置地物":"正在计算光照";
#endif
        Label(112,604,stage,20,paper);
        CenterText(1134,600,TextFormat("%d%%",percent),25,teal);
        Meter(112,644,1056,progress,teal);
    }
#endif
    if (!startup)
    {
        if (entrance.id)
        {
            EndTextureMode();
            rlColorMask(true,true,true,true);
            DrawEntrance(1);
        }
    }
    // 加载进度条只显示填充，隐藏圆形滑块。
    // DrawCircleV(UIPos(460+360*progress,505),5*scaleUI,gold);
    DrawRenderPanel(GetScreenWidth(),GetScreenHeight(),0,0,0,0);
    EndDrawing();
    EndFrameStats();
    // 最后一帧已经保存到 entrance，渐变沿用其纹理。
    if (!startup && percent==100) { ReleaseLoadingPrint(); }
}

void MountainScene::ClearScenicMaps()
{
    for (auto& tex:scenicMaps)
    {
        if (tex.id) { UnloadTexture(tex); tex={}; }
    }
    if (cloudPanorama.id) { UnloadTexture(cloudPanorama); cloudPanorama={}; }
}

bool MountainScene::LoadScenicMaps()
{
    ClearScenicMaps();
    SetShaderValue(sky,GetShaderLocation(sky,"mountainId"),&mountain,SHADER_UNIFORM_INT);
    // if (mountain>1) { return true; } // 五山共用实拍材质，秋林使用落叶和苔岩。
    bool forest=mountain==0 || mountain==3;
    const char* paths[]={
        forest?"forest_leaves_03.png":"leafy_grass.png",forest?"forest_leaves_03_n.png":"leafy_grass_n.png",
        "bark_brown_02.png","bark_brown_02_n.png","foliage.png","foliage_n.png",
        mountain==0?"rainforest_trail.png":"alps_field.png",
        forest?"mossy_rock.png":"rocky_trail.png",forest?"mossy_rock_n.png":"rocky_trail_n.png","clouds.png"};
    const char* names[]={"floorTex","floorN","barkTex","barkN","leafTex","leafN","waterEnv","edgeTex","edgeN"};
    for (int i=0;i<10;i++)
    {
        Texture2D& tex=i<9?scenicMaps[i]:cloudPanorama;
        tex=SceneryTexture(paths[i]);
        if (!IsTextureValid(tex)) { TraceLog(LOG_ERROR,"Missing scenery texture: %s",paths[i]); return false; }
        GenTextureMipmaps(&tex);
        SetTextureFilter(tex,TEXTURE_FILTER_TRILINEAR);
        SetTextureWrap(tex,TEXTURE_WRAP_REPEAT);
        if (i<9)
        {
            int slot=7+i;
            SetShaderValue(land,GetShaderLocation(land,names[i]),&slot,SHADER_UNIFORM_INT);
        }
        if (i==3 || i==7) { ShowLoading(routes[mountain].name,i==3?18:19); }
    }
    return true;
}

// 场景专用资源只在正式出发时创建。启动和选山只使用字体及二维绘图。
bool MountainScene::LoadSceneResources()
{
    ShowLoading(routes[mountain].name,0);
    land=SceneryShader("land.vert","land.frag");
    sky=SceneryShader("sky.vert","sky.frag");
    display=SceneryShader(nullptr,"display.frag");
#ifdef SNOW_PACKED_TERRAIN
    // 静态阴影已烘好，玩家端无需编译投影着色器或分配两张额外的深度缓冲。
    for (Shader s:{land,sky,display})
#else
    depth=LoadShader("land.vert","depth.frag");
    for (Shader s:{land,sky,depth,display})
#endif
    {
        if (!IsShaderValid(s) || s.id==rlGetShaderIdDefault())
        {
            TraceLog(LOG_ERROR,"SnowMountain shader failed");
            return false;
        }
    }
#ifndef SNOW_PACKED_TERRAIN
    shadow=LoadRenderTexture(localShadowSize,localShadowSize);
    if (!IsRenderTextureValid(shadow)) { TraceLog(LOG_ERROR,"Cannot allocate shadow map"); return false; }
    peaks=LoadRenderTexture(ridgeShadowSize,ridgeShadowSize);
    if (!IsRenderTextureValid(peaks)) { TraceLog(LOG_ERROR,"Cannot allocate ridge shadows"); return false; }
    caster=LoadMaterialDefault();
    caster.shader=depth;
#endif
    surface=LoadMaterialDefault();
    ShowLoading(routes[mountain].name,5);
    surface.shader=land;
    const char* files[]={"snow_02_diff.png","snow_02_nor_gl.png","rock_face_03_diff.png","rock_face_03_nor_gl.png"};
    const char* maps[]={"snowTex","snowN","stoneTex","stoneN","depthTex"};
    for (int i=0;i<5;i++)
    {
        land.locs[SHADER_LOC_MAP_DIFFUSE+i]=GetShaderLocation(land,maps[i]);
#ifdef SNOW_PACKED_TERRAIN
        if (i==4) { break; } // 4、5 号纹理从场景成品加载。
#endif
        Texture2D tex=i==4?shadow.texture:SceneryTexture(files[i]);
        if (!IsTextureValid(tex)) { TraceLog(LOG_ERROR,"Missing mountain texture"); return false; }
        if (i<4)
        {
            GenTextureMipmaps(&tex);
            SetTextureFilter(tex,TEXTURE_FILTER_TRILINEAR);
            SetTextureWrap(tex,TEXTURE_WRAP_REPEAT);
        }
        SetMaterialTexture(&surface,i,tex);
        if (i<4) { ShowLoading(routes[mountain].name,8+i*3); }
    }
    land.locs[SHADER_LOC_MAP_DIFFUSE+5]=GetShaderLocation(land,"ridgeTex");
#ifndef SNOW_PACKED_TERRAIN
    SetMaterialTexture(&surface,5,peaks.texture);
#endif
    // Texture2D meadow=LoadTexture("meadow.png");
    // 雾杉峰复用原草甸纹理单元，避免超出 OpenGL 3.3 的 16 个片元采样器。
    const char* groundFile=mountain==0?"grove_stone.png":"meadow.png";
    Texture2D meadow=SceneryTexture(groundFile);
    if (!IsTextureValid(meadow)) { TraceLog(LOG_ERROR,"Missing ground texture: %s",groundFile); return false; }
    GenTextureMipmaps(&meadow);
    SetTextureFilter(meadow,TEXTURE_FILTER_TRILINEAR);
    SetTextureWrap(meadow,TEXTURE_WRAP_REPEAT);
    land.locs[SHADER_LOC_MAP_DIFFUSE+6]=GetShaderLocation(land,"meadowTex");
    SetMaterialTexture(&surface,6,meadow);
    exposureLoc=GetShaderLocation(land,"eyeBoost");
    for (Shader s:{land,sky}) { SetShaderValue(s,GetShaderLocation(s,"sun"),&sun,SHADER_UNIFORM_VEC3); }
    flake=FlakeTexture();
    // 机身只在进山时加载。低分辨率背景复用场景颜色，不用第二台 3D 相机。
    fieldCamera=SceneryTexture("field_camera.png");
    if (IsTextureValid(fieldCamera))
    {
        GenTextureMipmaps(&fieldCamera);
        SetTextureFilter(fieldCamera,TEXTURE_FILTER_TRILINEAR);
        cameraBackdrop=LoadRenderTexture(320,180);
        if (IsRenderTextureValid(cameraBackdrop))
        {
            SetTextureFilter(cameraBackdrop.texture,TEXTURE_FILTER_BILINEAR);
        }
    }
    if (multiplayer)
    {
        clouds.Load(SceneryShader("sky.vert","cloud_volume.frag"),SceneryShader("sky.vert","cloud_resolve.frag"));
    }
    ApplySettings(land,display,false);
    return true;
}

void MountainScene::Release()
{
    ClearFieldCamp();
    ReleaseTrialSign();
    ClearScenicMaps();
    ReleaseLandscape();
    ClearWildlife();
    plantRoots.clear();
    pasture.clear();
    brookGain.store(0);
    if (entrance.id) { UnloadRenderTexture(entrance); entrance={}; fadeRemaining=0; }
    for (Mesh m:meshes) { UnloadMesh(m); }
    meshes.clear(); meshParts.clear(); kinds.clear(); rocks.clear(); trees.clear(); posts.clear(); baseFootprints.clear();
    if (frameTarget.id) { UnloadRenderTexture(frameTarget); frameTarget={}; }
    ReleaseTrailMap();
    if (sunDepth.data) { UnloadImage(sunDepth); sunDepth={}; }
    if (surface.maps)
    {
#ifndef SNOW_PACKED_TERRAIN
        // 开发时由 RenderTexture 持有，正式版读出的普通纹理则随材质释放。
        surface.maps[4].texture={};
        surface.maps[5].texture={};
#endif
        UnloadMaterial(surface); surface={};
    }
    if (caster.maps) { UnloadMaterial(caster); caster={}; }
    clouds.Release();
    if (display.id) { UnloadShader(display); }
    if (sky.id) { UnloadShader(sky); }
    if (peaks.id) { UnloadRenderTexture(peaks); peaks={}; }
    if (shadow.id) { UnloadRenderTexture(shadow); shadow={}; }
    if (flake.id) { UnloadTexture(flake); flake={}; }
    if (fieldCamera.id) { UnloadTexture(fieldCamera); fieldCamera={}; }
    if (cameraBackdrop.id) { UnloadRenderTexture(cameraBackdrop); cameraBackdrop={}; }
    if (tripodPreview.id) { UnloadRenderTexture(tripodPreview); tripodPreview={}; }
    if (photoPrint.id) { UnloadRenderTexture(photoPrint); photoPrint={}; }
    if (photoFallback.id) { UnloadTexture(photoFallback); photoFallback={}; }
    land={}; sky={}; depth={}; display={};
    ReleaseRenderStats();
}

// 取脚边一小片地面的日照比例，避免踏过阴影边缘时因单点变化而闪烁。
float MountainScene::SunlightAt(float x,float z) const
{
    if (!sunDepth.data) { return 1.f; }
    float lit=0;
    for (int i=-1;i<=1;i++)
    {
        for (int j=-1;j<=1;j++)
        {
            float px=x+i*.22f,pz=z+j*.22f;
            Vector3 q=Vector3Transform({px,LayerHeight(px,pz,run.footY)+.16f,pz},lightVP)*.5f+Vector3{.5f,.5f,.5f};
            if (q.x<0 || q.x>=1 || q.y<0 || q.y>=1) { lit++; continue; }
            Color d=GetImageColor(sunDepth,int(q.x*sunDepth.width),int(q.y*sunDepth.height));
            // 与 depth.frag 的双通道深度编码一致。
            if (q.z-.000055f<=(d.r+d.g/255.f)/255.f) { lit++; }
        }
    }
    return lit/9.f;
}

void MountainScene::AdjustMarkers()
{
    // 山体及树石重新分布后，旧标记若被覆盖，优先找附近同一坡面的空地。
    for (Marker& p:marks[mountain])
    {
        float h;
        if (MarkerGround(p,h)) { p.y=h; continue; }
        // 已有高度的标记即使暂不可用也保留原坐标，避免改模后自动穿越岩壁。
        if (p.y!=unknownMarkerY) { continue; }
        bool found=false;
        for (float r=.5f;r<=8 && !found;r+=.5f)
        {
            for (int i=0;i<16;i++)
            {
                float px=p.x+r*cosf(i*PI/8),pz=p.z+r*sinf(i*PI/8);
                float ground;
                if (MarkerGround({px,pz,p.yaw},ground) && fabsf(ground-h)<3)
                {
                    p.x=px; p.z=pz; p.y=ground; found=true; break;
                }
            }
        }
    }
}

// 烘焙和直接读取两条路径共用同一组林冠光照参数。
static constexpr int forestBlock=6;
static constexpr float forestLowest=-8.75f,forestSpacing=2.5f;
static void BindForestLight(Texture2D shadowMap,Shader land)
{
    SetTextureFilter(shadowMap,TEXTURE_FILTER_BILINEAR);
    Vector3 grid{float(forestBlock),forestLowest,1.f/forestSpacing};
    SetShaderValue(land,GetShaderLocation(land,"forestGrid"),&grid,SHADER_UNIFORM_VEC3);
}

// 雾杉峰的光束只需知道一小片林冠有多少空隙。RG 保留原阴影深度，
// 空闲的 BA 存相邻高度的透光率，渲染时一次双线性采样即可在三维空间插值。
static void BakeForestLight(Image depthMap,Texture2D shadowMap,Matrix lightVP,Shader land)
{
    constexpr int block=forestBlock,layers=block*block;
    constexpr float lowest=forestLowest,spacing=forestSpacing; // 覆盖林谷至 81.25 米，含仰视的光路。
    if (!depthMap.data || depthMap.format!=PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 ||
        depthMap.width%block || depthMap.height%block) { return; }

    Color* pixels=static_cast<Color*>(depthMap.data);
    int w=depthMap.width,h=depthMap.height;
    Matrix world=MatrixInvert(lightVP);
    for (int y=0;y<h/block;y++)
    {
        for (int x=0;x<w/block;x++)
        {
            // 正交光源下，同一条光线上高于首个遮挡物的部分可见太阳。
            // 每个原始深度只解码一次，再按高度累加这 6×6 条光线的可见比例。
            int firstLit[layers+2]={};
            for (int j=0;j<block;j++)
            {
                int row=y*block+j;
                float rowY=world.m13+world.m5*((2.f*row+1)/h-1);
                for (int i=0;i<block;i++)
                {
                    int col=x*block+i;
                    const Color& d=pixels[row*w+col];
                    float depth=(d.r+d.g/255.f)/255.f;
                    float height=rowY+world.m1*((2.f*col+1)/w-1)+world.m9*(2*depth-1);
                    int first=int(ceilf(Clamp((height-lowest)/spacing,0.f,float(layers+1))));
                    firstLit[first]++;
                }
            }
            int lit=firstLit[0];
            for (int k=0;k<layers;k++)
            {
                int u=x+(k%block)*(w/block),v=y+(k/block)*(h/block);
                Color& sample=pixels[v*w+u];
                sample.b=static_cast<unsigned char>((lit*255+layers/2)/layers);
                lit+=firstLit[k+1];
                sample.a=static_cast<unsigned char>((lit*255+layers/2)/layers);
            }
        }
    }
    UpdateTexture(shadowMap,depthMap.data);
    // 地表阴影仍通过 texelFetch 读取原始 RG，不受线性过滤影响。
    BindForestLight(shadowMap,land);
}

void MountainScene::BakeLocalShadow(Vector3 focus)
{
    // 原光照范围 183*Stretch() 只覆盖纵向山道。让两侧山林和背坡也参与烘焙。
    // Camera3D light{focus+sun*425,focus,{0,1,0},183*Stretch(),CAMERA_ORTHOGRAPHIC};
    // rlSetClipPlanes(.1,850);
    Rectangle region=SurfaceBounds();
    BoundingBox model=MountainMeshBounds();
    float span=fmaxf(model.max.y-model.min.y,fmaxf(region.width,region.height))*1.12f;
    float reach=fmaxf(425,span*.71f);
    Camera3D light{focus+sun*reach,focus,{0,1,0},span,CAMERA_ORTHOGRAPHIC};
    rlSetClipPlanes(.1,2*reach);
    BeginTextureMode(shadow);
    ClearBackground(WHITE);
    BeginMode3D(light);
    lightVP=MatrixMultiply(rlGetMatrixModelview(),rlGetMatrixProjection());
    // for (Mesh m:meshes) { DrawMesh(m,caster,MatrixIdentity()); }
    // 深度着色器也按枝叶透明度裁剪，避免整块矩形投影。
    rlActiveTextureSlot(0);
    if (scenicMaps[4].id) { rlEnableTexture(scenicMaps[4].id); }
    DrawShadowBatch(depth,lightVP,landscapeBatch.count-3*meshes.back().triangleCount);
    rlDisableTexture();
    EndMode3D();
    EndTextureMode();
    SetShaderValueMatrix(land,GetShaderLocation(land,"lightVP"),lightVP);
    // 静态阴影只读回一次，不在移动时同步读取显存。
    sunDepth=LoadImageFromTexture(shadow.texture);
    if (mountain==0) { BakeForestLight(sunDepth,shadow.texture,lightVP,land); }
}

void MountainScene::BakeRidgeShadow(Vector3 focus)
{
    // 大范围山体投影单独烘一次，保留近景岩石阴影的分辨率。
    Camera3D ridgeLight{focus+sun*1640,focus,{0,1,0},2450,CAMERA_ORTHOGRAPHIC};
    rlSetClipPlanes(1,3300);
    BeginTextureMode(peaks);
    ClearBackground(WHITE);
    BeginMode3D(ridgeLight);
    ridgeVP=MatrixMultiply(rlGetMatrixModelview(),rlGetMatrixProjection());
    /* 旧版逐网格提交，地形现在连续存放在索引表开头。
    for (size_t i=0;i<meshes.size();i++)
    {
        if (kinds[i]==0) { DrawMesh(meshes[i],caster,MatrixIdentity()); }
    }
    */
    DrawShadowBatch(depth,ridgeVP,landscapeBatch.groundCount);
    EndMode3D();
    EndTextureMode();
    SetShaderValueMatrix(land,GetShaderLocation(land,"ridgeVP"),ridgeVP);
    rlSetClipPlanes(.065,4500);
}

#if defined(SNOW_TERRAIN_BAKER) || defined(SNOW_PACKED_TERRAIN)
bool TransferBakedShadows(TerrainIO& io,MountainScene& scene)
{
    if (!io.Field(scene.lightVP) || !io.Field(scene.ridgeVP)) { return false; }
    // 近景像素还供体温和日照查询，远景像素上传后即可释放。
    auto pixels=[&](int side,Image& image)
    {
        size_t bytes=size_t(side)*side*sizeof(Color);
        if (io.reading)
        {
            if (bytes>io.remaining) { return false; }
            image={MemAlloc(unsigned(bytes)),side,side,1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
        }
        return image.data && image.width==side && image.height==side &&
               image.format==PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 && io.Block(image.data,bytes,sizeof(Color));
    };
    if (!pixels(localShadowSize,scene.sunDepth)) { return false; }
    Image ridge{};
    if (!io.reading) { ridge=LoadImageFromTexture(scene.peaks.texture); }
    bool ok=pixels(ridgeShadowSize,ridge);
    if (ok && io.reading)
    {
        for (int slot:{4,5})
        {
            auto& old=scene.surface.maps[slot].texture;
            if (old.id && old.id!=rlGetTextureIdDefault()) { UnloadTexture(old); }
            old=LoadTextureFromImage(slot==4?scene.sunDepth:ridge);
            if (!IsTextureValid(old)) { UnloadImage(ridge); return false; }
        }
        SetShaderValueMatrix(scene.land,GetShaderLocation(scene.land,"lightVP"),scene.lightVP);
        SetShaderValueMatrix(scene.land,GetShaderLocation(scene.land,"ridgeVP"),scene.ridgeVP);
        if (mountain==0) { BindForestLight(scene.surface.maps[4].texture,scene.land); }
        rlSetClipPlanes(.065,4500);
    }
    UnloadImage(ridge);
    return ok;
}
#endif

bool MountainScene::BuildMountain(const char* title,int begin,int end)
{
    // 前 20% 加载场景资源，其余按地形、地物和阴影实际完成步骤更新。
    auto progress=[&](int value){ ShowLoading(title,begin+(end-begin)*value/100); };
    progress(0);
    ReleaseLandscape();
    for (Mesh m:meshes) { UnloadMesh(m); }
    meshes.clear(); meshParts.clear(); kinds.clear(); rocks.clear();
    if (sunDepth.data) { UnloadImage(sunDepth); sunDepth={}; }
    SetRandomSeed(7182+mountain*103);
    LandscapeBuffers buffers;
#ifdef SNOW_PACKED_TERRAIN
    // 正式版只读发布产物。失败时退回补给站，不访问 OBJ 或在玩家电脑上重建。
    if (!LoadPublishedTerrain(*this,buffers)) { return false; }
    IndexObstacles(true);
    if (!MountainUnlocked(mountain)) { PrepareTrialBoard(); }
    progress(78);
#else
    const std::string obj=MountainSurfacePath();
#ifdef SNOW_DEV_TERRAIN_CACHE
    TerrainCache cache;
    if (cache.Load(obj,meshes,kinds,buffers))
    {
        // 从已贴地的碰撞体恢复查找表。路牌纹理随本次显卡上下文创建。
        IndexObstacles(true);
        if (!MountainUnlocked(mountain)) { PrepareTrialBoard(); }
        progress(78);
    }
    else
#endif
    {
        // 只在正式进山时读取所选的主山体，远山仍由原来的地貌函数生成。
        LoadMountainSurface(obj.c_str());
#ifdef SNOW_TERRAIN_BAKER
        // 模型不合格时终止发布，不能把程序回退地形打进正式包。
        if (!HasMountainMesh()) { return false; }
#endif
        if (HasMountainMesh())
        {
            meshes.push_back(BuildMountainMesh());
            kinds.push_back(0);
            progress(5);
        }
        for (int z=-440;z<440;z+=220)
        {
            for (int x=-330;x<330;x+=220)
            {
                meshes.push_back(Ground(x,z));
                kinds.push_back(0);
                progress(int(meshes.size())*5); // 12 块山体网格占场景进度的 60%
            }
        }
        // 在装饰、碰撞和任务之前定位地标，改模后只在加载阶段重新计算。
        FitLandscapeSites();
        progress(67);
        meshes.push_back(Scree());
        kinds.push_back(1);
        progress(70);
        Landmarks(meshes,kinds);
        Trailhead(meshes,kinds);
        // 试玩围栏只参与本次几何和阴影，正式开放后不生成。
        if (!MountainUnlocked(mountain)) { BuildTrialArea(meshes,kinds); }
        progress(74);
        Woodland(meshes,kinds);
        // 只排序脚步触碰音效用的根部采样，不改变植被网格和绘制顺序。
        std::sort(plantRoots.begin(),plantRoots.end(),[](Vector3 a,Vector3 b){ return a.z<b.z; });
        // 水面最后合批，可从烘焙阴影中单独排除。
        meshes.push_back(Creek()); kinds.push_back(8);
        IndexObstacles();
        LocateVisitSite();
        progress(78);
        // 原 UploadLandscape(meshes,kinds) 在上传后立刻释放数据，现先保存合批结果。
        PrepareLandscape(meshes,kinds,buffers);
        RefreshMountainMap();
#ifdef SNOW_DEV_TERRAIN_CACHE
        cache.Save(obj,meshes,kinds,buffers);
#endif
    }
#endif
    // 玩家标记可能在两次进山之间变化，不从场景缓存恢复。
    if (!multiplayer && MountainUnlocked(mountain)) { AdjustMarkers(); }
    UploadLandscape(buffers);
    progress(83);
#ifndef SNOW_TERRAIN_BAKER
    buffers={};
    BuildTrailMap();
#endif
    progress(87);
    Vector3 biome{profiles[mountain].rise,profiles[mountain].snow,float(mountain)};
    SetShaderValue(land,GetShaderLocation(land,"biome"),&biome,SHADER_UNIFORM_VEC3);
#ifndef SNOW_PACKED_TERRAIN
    // 太阳位置固定，山体和岩石的投影只需生成一次。
    // Vector3 focus{summitX[mountain]*.5f,profiles[mountain].rise*.5f,WorldZ(-40)};
    Rectangle region=SurfaceBounds();
    Vector3 focus{region.x+region.width*.5f,profiles[mountain].rise*.5f,region.y+region.height*.5f};
    if (HasMountainMesh())
    {
        BoundingBox model=MountainMeshBounds();
        focus.y=(model.min.y+model.max.y)*.5f;
    }
    BakeLocalShadow(focus);
    progress(95);
    BakeRidgeShadow(focus);
#ifdef SNOW_TERRAIN_BAKER
    if (!SavePublishedTerrain(*this,buffers)) { return false; }
#endif
#endif
    progress(100);
    return true;
}

// 仅换山时重建地形和光照。重试沿用相同的岩石布局。
bool MountainScene::Load(int choice)
{
    // if (mountain!=choice)
    if (meshes.empty() || mountain!=choice)
    {
        mountain=choice;
        bool first=!land.id;
        if (first && !LoadSceneResources()) { return false; }
        if (!LoadScenicMaps()) { return false; }
        // buildMountain(routes[mountain].name,first?20:0,100);
        // 所有山脉都已加载场景贴图，避免换山时进度回退。
        if (!BuildMountain(routes[mountain].name,20,100)) { return false; }
    }
    return true;
}
