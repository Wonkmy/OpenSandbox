#include "SceneRenderer.h"
#include "BaseShop.h"
#include "Campfire.h"
#include "FieldCamp.h"
#include "Climb.h"
#include "ClimbHUD.h"
#include "ClimbSession.h"
#include "Climbers.h"
#include "Multiplayer.h"
#include "Expedition.h"
#include "Gestures.h"
#include "Summit.h"
#include "JournalUI.h"
#include "Landscape.h"
#include "MountainMap.h"
#include "MountainScene.h"
#include "RenderStats.h"
#include "SceneBatch.h"
#include "Settings.h"
#include "SettingsUI.h"
#include "Wildlife.h"
#include "Wind.h"
#include "Wilderness.h"
#include "Trial.h"
#include "Sea/SceneShader.h"
#include "external/glad.h"
#include <algorithm>
#include <cmath>
#include <utility>

// 准备阶段仅绘制二维界面，不创建或提交山体。
bool DrawMenuFrame(int& choice)
{
    PrepareMenuImages();
    frontMenu=true;
    // 调试面板需要读更新后的虚拟光标，放到 LayoutUI 之后。
    BeginSceneStats(true);
    BeginDrawing();
    ClearBackground({15,32,50,255});
    // 原来的纯色渐变由整幅山谷版画替代。
    // DrawRectangleGradientV(0,0,GetScreenWidth(),GetScreenHeight(),{25,48,73,255},{67,97,117,255});
    DrawMenuBackdrop();
    LayoutUI();
    UpdateMenuPointer();
    UpdateRenderPanel(true);
    bool start=false;
    if (settingsOpen) { DrawSettings(); }
    else if (journalOpen)
    {
        if (Pressed(ActJournal)) { CloseAlbum(); journalOpen=false; }
        else if (DrawJournal(choice,false)) { journalOpen=false; }
    }
    else { start=DrawMenu(choice); }
    frontMenu=false;
    DrawRenderPanel(GetScreenWidth(),GetScreenHeight(),0,0,0,0);
    DrawMenuPointer();
    EndDrawing();
    EndFrameStats();
    return start;
}

static void ApplySceneUniforms(const ClimbSession& play,Vector3 beam,Vector4 groundArrow,float guideHeight,bool fromTripod)
{
    const auto& world=play.world;
    SetShaderValue(world.sky,GetShaderLocation(world.sky,"sun"),&play.skySun,SHADER_UNIFORM_VEC3);
    SetShaderValue(world.sky,GetShaderLocation(world.sky,"cloudDrift"),&play.cloudDrift,SHADER_UNIFORM_FLOAT);
    float eyeBoost=.065f*Smooth(.12f,.76f,play.daylight-play.adapted)*(1-play.climate.x)*play.daylightFactor;
    SetShaderValue(world.land,world.exposureLoc,&eyeBoost,SHADER_UNIFORM_FLOAT);
    const Vector3 eye=fromTripod?trip.tripod.position:play.camera.position;
    Vector4 visualWeather=play.weather;
    if (multiplayer && world.clouds.layer.y>0)
    {
        // 晴天穿出云顶后收起原本按海拔累加的雾幕，保留山脚林雾、风雪和实际生存数值。
        Vector4 band=world.clouds.layer;
        float clear=Smooth(.35f,1.45f,(eye.y-band.x)/band.y)*(1-Smooth(.12f,.94f,world.clouds.overcast));
        visualWeather.y*=1-.57f*clear;
        visualWeather.z*=1-.86f*clear;
    }
    for (Shader s:{world.sky,world.land})
    {
        SetShaderValue(s,GetShaderLocation(s,"weather"),&visualWeather,SHADER_UNIFORM_VEC4);
        SetShaderValue(s,GetShaderLocation(s,"daylightFactor"),&play.daylightFactor,SHADER_UNIFORM_FLOAT);
    }
    SetShaderValue(world.land,GetShaderLocation(world.land,"eye"),&eye,SHADER_UNIFORM_VEC3);
    float grove=mountain==0?1-Smooth(14,51,eye.y):0.f;
    SetShaderValue(world.sky,GetShaderLocation(world.sky,"grove"),&grove,SHADER_UNIFORM_FLOAT);
    SetShaderValue(world.land,GetShaderLocation(world.land,"grove"),&grove,SHADER_UNIFORM_FLOAT);
    Vector4 floraMotion{play.x,play.z,play.time,play.wind};
    SetShaderValue(world.land,GetShaderLocation(world.land,"floraMotion"),&floraMotion,SHADER_UNIFORM_VEC4);
    SetShaderValue(world.land,GetShaderLocation(world.land,"floraTrail"),&play.floraTrail,SHADER_UNIFORM_VEC2);
    SetShaderValue(world.land,GetShaderLocation(world.land,"lampDirection"),&beam,SHADER_UNIFORM_VEC3);
    if (multiplayer) { ApplyClimberLights(world.land,eye,fromTripod); }
    ApplyFireLights(world.land,eye);
    SetShaderValue(world.land,GetShaderLocation(world.land,"groundArrow"),&groundArrow,SHADER_UNIFORM_VEC4);
    SetShaderValue(world.land,GetShaderLocation(world.land,"guideHeight"),&guideHeight,SHADER_UNIFORM_FLOAT);
}

// 这里负责绑定材质和提交场景，分块剔除与合批仍在 SceneBatch.cpp。
static void DrawTerrainAndSky(const MountainScene& world,const Camera3D& camera,
                              int& triangles,int& vertices,int& meshCount)
{
    // DrawSky(sky,meshes[0].vaoId); // 不透明物体之后绘制，跳过山体遮住的天空。
    Matrix vp=MatrixMultiply(rlGetMatrixModelview(),rlGetMatrixProjection());
    UpdateFrustum(vp);
    // 此处只裁剪主相机；加载时的两张阴影图仍使用完整场景。
    rlEnableShader(world.land.id);
    rlSetUniformMatrix(world.land.locs[SHADER_LOC_MATRIX_MVP],vp);
    for (int slot=0;slot<7;slot++)
    {
        rlActiveTextureSlot(slot);
        rlEnableTexture(world.surface.maps[slot].texture.id);
        rlSetUniform(world.land.locs[SHADER_LOC_MAP_DIFFUSE+slot],&slot,SHADER_UNIFORM_INT,1);
    }
    // if (mountain<2) // 五山共用同一组材质槽位。
    {
        for (int i=0;i<9;i++)
        {
            rlActiveTextureSlot(7+i);
            rlEnableTexture(world.scenicMaps[i].id);
        }
    }
    // int kindLoc=GetShaderLocation(land,"kind");
    // Scene 统计全部已加载网格，Submit 只统计实际绘制的几何。
    /* 材质编号已写进顶点，共用一次多段提交。
    for (size_t i=0;i<meshes.size();i++)
    {
        triangles+=meshes[i].triangleCount;
        if (kinds[i]==6 && !settings.grass) { continue; }
        // 不再提交整个合批网格。
        // SetShaderValue(land,GetShaderLocation(land,"kind"),&kinds[i],SHADER_UNIFORM_INT);
        // DrawMesh(meshes[i],surface,MatrixIdentity());
        rlSetUniform(kindLoc,&kinds[i],SHADER_UNIFORM_INT,1);
        if (DrawVisible(meshes[i],meshParts[i]))
        {
            vertices+=meshes[i].vertexCount;
            meshCount++;
        }
    }
    */
    DrawLandscape(camera.position,world.meshes,world.kinds,triangles,vertices,meshCount);
    DrawMeadow(camera.position,triangles,vertices,meshCount);
    // for (int slot=6;slot>=0;slot--)
    for (int slot=15;slot>=0;slot--)
    {
        rlActiveTextureSlot(slot);
        rlDisableTexture();
    }
    rlDisableShader();
    if (world.cloudPanorama.id) { rlEnableTexture(world.cloudPanorama.id); }
    DrawSky(world.sky,landscapeBatch.vao);
    rlDisableTexture();
}

// 两个视角各自更新视锥。只有实际按下快门时才会传入 tags，执行入镜识别。
static int DrawSceneView(const ClimbSession& play,Camera3D view,float dt,Vector3 beam,bool fromTripod,
                         std::vector<PhotoTag>* tags,int& triangles,int& vertices,int& meshCount)
{
    const auto& world=play.world;
    BeginMode3D(view);
    DrawTerrainAndSky(world,view,triangles,vertices,meshCount);
    if (multiplayer && screen!=Result) { DrawSummitBoard(triangles,view.position,play.daylightFactor); }
    if (run.trial) { DrawTrialSign(triangles,play.daylightFactor); }
    // DrawWildlife(camera.position,dt,time,weather,beam,daylightFactor,triangles);
    DrawTent(play.daylightFactor,triangles);
    DrawFind(play.daylightFactor,triangles);
    // 三脚架取景只重绘，动物行为及叫声每帧仅由玩家视角推进一次。
    DrawWildlife(view.position,fromTripod?0.f:dt,play.time,play.weather,beam,play.daylightFactor,triangles,tags?&view:nullptr);
    if (multiplayer) { DrawClimbers(play,view,beam,triangles,vertices,fromTripod,tags); }
    if (multiplayer && screen!=Menu) { DrawCampfires(play,view,triangles); }
    else if (screen!=Menu && run.fuel>0)
    {
        // DrawFire(time);
        Vector3 extent{.6f,1.1f,.6f};
        if (InFrustum({run.fire-extent,run.fire+extent})) { DrawFire(play.time,run.fire); }
        // 一个 9 边火盆和九个 7 边火苗，每边对应两个侧面和上下盖。
        triangles+=4*(9+9*7);
    }
    // 先写入同伴深度，再绘制庇护所和半透明物资，避免身后的队友盖住物资。
    if (multiplayer) { DrawFieldCamp(play,view,beam,triangles,vertices,meshCount); }
    // 先取得山体、同伴和篝火的深度，合成云层后再画镜头附近的雨雪。
    if (multiplayer) { play.world.clouds.Draw(view.position,play.skySun,play.daylightFactor,landscapeBatch.vao); }
    DrawWilderness(play,view,triangles,!fromTripod);
    // 背包或菜单只暂停本人的移动，房间风雪仍继续飘动。
    float snowDt=multiplayer?fminf(GetFrameTime(),.05f):dt;
    int snowQuads=multiplayer && UnderRoof(view.position)?0:
        Snowfall(view,world.flake,play.weather.x,fromTripod?0.f:snowDt,play.wind,play.weather.z,play.snowAmount,play.daylightFactor,triangles,fromTripod);
    // triangles+=2*snowQuads; // 总面数按筛选前雪粒计，实际提交在 GL 调用中统计。
    EndMode3D();
    return snowQuads;
}

// 小窗只在架机时申请，宽高比跟随窗口。全尺寸拍照复用主场景缓冲区。
static bool PrepareTripodPreview(MountainScene& world,int sw,int sh)
{
    float scale=std::min({.32f,480.f/sw,270.f/sh});
    int w=std::max(1,int(roundf(scale*sw))),h=std::max(1,int(roundf(scale*sh)));
    auto& preview=world.tripodPreview;
    if (preview.texture.width!=w || preview.texture.height!=h)
    {
        if (preview.id) { UnloadRenderTexture(preview); }
        preview=LoadRenderTexture(w,h);
        if (!IsRenderTextureValid(preview)) { return false; }
        SetTextureFilter(preview.texture,TEXTURE_FILTER_BILINEAR);
        trip.nextPreview=0;
    }
    return IsRenderTextureValid(preview);
}

static void DrawTripodImage(const MountainScene& world,Texture2D image,Rectangle rect)
{
    Vector2 size={float(image.width),float(image.height)};
    SetShaderValue(world.display,GetShaderLocation(world.display,"viewSize"),&size,SHADER_UNIFORM_VEC2);
    BeginShaderMode(world.display);
    DrawTexturePro(image,{0,0,size.x,-size.y},rect,{},0,WHITE);
    EndShaderMode();
}

// 快门延迟只锁定拍摄模式。退出取景、切换机位或失去焦点时取消，避免补拍。
static bool ShutterDue(const ClimbSession& play,bool remote,bool ready)
{
    bool groupShot=false;
    if (SummitShutter(ready,groupShot)) { trip.exposeAt=0; return groupShot; }
    if (screen!=Climbing) { trip.printAt=-1; }
    if (screen!=Climbing || !play.locked || !IsWindowFocused() || (!remote && !trip.camera))
    {
        trip.exposeAt=0;
        return false;
    }
    double now=GetTime();
    if (trip.tripodShot!=remote) { trip.exposeAt=0; }
    if (trip.exposeAt==0 && !(multiplayer && GestureInputActive()) && Pressed(ActPhoto))
    {
        if (!ready) { FieldMessage("上一张照片保存中"); return false; }
        trip.tripodShot=remote;
        trip.exposeAt=now+.085;
    }
    if (trip.exposeAt==0 || now<trip.exposeAt) { return false; }
    trip.exposeAt=0;
    return true;
}

// 在三脚架切回主视角或手持机身覆盖前，首选显卡直接缩放。不能只凭纹理 ID 判定复制成功。
static bool BlitPhotoPrint(RenderTexture2D& photo)
{
    if (!glBlitFramebuffer || !glCheckFramebufferStatus || !glClearBufferfv) { return false; }
    // 清掉之前场景绘制遗留的错误，只检查这次帧缓冲操作。
    for (int i=0;i<8 && glGetError()!=GL_NO_ERROR;++i) {}
    int sw=std::max(1,GetRenderWidth()),sh=std::max(1,GetRenderHeight());
    float scale=std::min({.5f,1152.f/sw,768.f/sh});
    int w=std::max(1,int(roundf(sw*scale))),h=std::max(1,int(roundf(sh*scale)));
    if (!IsRenderTextureValid(photo) || photo.texture.width!=w || photo.texture.height!=h)
    {
        if (photo.id) { UnloadRenderTexture(photo); }
        photo=LoadRenderTexture(w,h);
    }
    if (!IsRenderTextureValid(photo) || glGetError()!=GL_NO_ERROR) { return false; }
    // 这里的读源是窗口后缓冲，写入独立相纸。无论是否成功都在读原图前恢复窗口。
    if (glCheckFramebufferStatus(GL_READ_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE) { return false; }
    rlBindFramebuffer(RL_DRAW_FRAMEBUFFER,photo.id);
    bool complete=glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE;
    if (complete && glGetError()==GL_NO_ERROR)
    {
        // 驱动静默跳过复制时，不能残留上一张照片。
        const GLfloat empty[4]={};
        glClearBufferfv(GL_COLOR,0,empty);
        glBlitFramebuffer(0,0,sw,sh,0,0,w,h,GL_COLOR_BUFFER_BIT,GL_LINEAR);
    }
    else { complete=false; }
    rlBindFramebuffer(RL_DRAW_FRAMEBUFFER,0);
    if (glGetError()!=GL_NO_ERROR || !complete) { return false; }
    GenTextureMipmaps(&photo.texture);
    SetTextureFilter(photo.texture,TEXTURE_FILTER_TRILINEAR);
    return glGetError()==GL_NO_ERROR && (photo.texture.mipmaps>1 || (w==1 && h==1));
}

// 真正的雪景或暗夜也可能接近纯色。只在缩图可疑时抽查原图，避免无谓切换到备用路径。
static bool PhotoColorMatches(Color pixel,const Image& shot)
{
    if (pixel.a<240 || !IsImageValid(shot)) { return false; }
    bool white=pixel.r>=252 && pixel.g>=252 && pixel.b>=252;
    bool black=pixel.r<=2 && pixel.g<=2 && pixel.b<=2;
    if (!white && !black) { return true; }
    const auto* pixels=static_cast<const Color*>(shot.data);
    for (int y=1;y<=3;++y)
    for (int x=1;x<=3;++x)
    {
        const auto& p=pixels[(shot.height*y/4)*shot.width+shot.width*x/4];
        if (white && std::min({p.r,p.g,p.b})<232) { return false; }
        if (black && std::max({p.r,p.g,p.b})>22) { return false; }
    }
    return true;
}

static bool CapturePhotoPrint(RenderTexture2D& photo,Image& shot)
{
    bool copied=BlitPhotoPrint(photo);
    // 试玩不保存 PNG，显卡路径正常时仍然不读取整张屏幕。
    if (run.trial && copied) { return true; }

    // 某些驱动没有报错却只写出透明像素。将最后一级 mip 的 1 个像素异步放入缓冲，
    // 与原本就要执行的截图一起提交，不再同步读取第二张图片。
    GLuint probe=0;
    GLsync fence=nullptr;
    if (copied && glGetTexImage && glFenceSync && glClientWaitSync && glGetBufferSubData)
    {
        glGenBuffers(1,&probe);
        if (probe)
        {
            glBindBuffer(GL_PIXEL_PACK_BUFFER,probe);
            glBufferData(GL_PIXEL_PACK_BUFFER,4,nullptr,GL_STREAM_READ);
            if (glGetError()==GL_NO_ERROR)
            {
                glBindTexture(GL_TEXTURE_2D,photo.texture.id);
                glGetTexImage(GL_TEXTURE_2D,photo.texture.mipmaps-1,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
                glBindTexture(GL_TEXTURE_2D,0);
                if (glGetError()==GL_NO_ERROR) { fence=glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE,0); }
            }
            glBindBuffer(GL_PIXEL_PACK_BUFFER,0);
        }
    }
    shot=LoadImageFromScreen();
    bool valid=false;
    if (fence)
    {
        // 零超时检查。结果尚未就绪时也不让渲染线程等待显卡。
        GLenum state=glClientWaitSync(fence,0,0);
        if (state==GL_ALREADY_SIGNALED || state==GL_CONDITION_SATISFIED)
        {
            Color pixel{};
            glBindBuffer(GL_PIXEL_PACK_BUFFER,probe);
            glGetBufferSubData(GL_PIXEL_PACK_BUFFER,0,4,&pixel);
            glBindBuffer(GL_PIXEL_PACK_BUFFER,0);
            valid=glGetError()==GL_NO_ERROR && PhotoColorMatches(pixel,shot);
        }
        glDeleteSync(fence);
    }
    if (probe) { glDeleteBuffers(1,&probe); }
    return valid;
}

static void FinishShot(ClimbSession& play,std::vector<PhotoTag> tags)
{
    rlDrawRenderBatchActive();
    Image shot{};
    bool copied=CapturePhotoPrint(play.world.photoPrint,shot);
    trip.printFromImage=!copied;
    // 原 Photograph(play.x,play.z,std::move(tags)) 内部另行截图，现把原图所有权一次交给保存任务。
    if (!Photograph(play.x,play.z,std::move(tags),shot)) { trip.printAt=-1; return; }
    if (multiplayer) { ++play.shutter; }
    trip.flash=.15f;
    cameraShutter.store(true);
    trip.printAt=GetTime();
}

static void RefreshTripod(ClimbSession& play,bool shoot,int sw,int sh)
{
    double now=GetTime();
    if (!shoot && now<trip.nextPreview) { return; }
    trip.nextPreview=now+1.0/30.0-.001; // 小窗约 30 帧，变焦和拍摄立即刷新。
    auto& world=play.world;
    auto& preview=world.tripodPreview;
    auto& target=shoot?world.frameTarget:preview;
    int faces=1,vertices=0,meshes=0;
    std::vector<PhotoTag> tags;
    // 固定机位不携带头灯或引导箭头，摄影者本人的头灯由角色灯光统一投射。
    ApplySceneUniforms(play,{},{},run.footY,true);
    BeginTextureMode(target);
    ClearBackground({181,202,220,255});
    DrawSceneView(play,trip.tripod,0,{},true,shoot?&tags:nullptr,faces,vertices,meshes);
    EndTextureMode();
    if (!shoot) { return; }

    // 读回后立即重绘第一人称画面，玩家不会看到切机位，也不会把小窗拍进照片。
    DrawTripodImage(world,target.texture,{0,0,float(sw),float(sh)});
    FinishShot(play,std::move(tags));
    BeginTextureMode(preview);
    DrawTexturePro(target.texture,{0,0,float(target.texture.width),-float(target.texture.height)},
                   {0,0,float(preview.texture.width),float(preview.texture.height)},{},0,WHITE);
    EndTextureMode();
}

// 只合成一次场景颜色。按快门时沿用上一帧的虚化背景，避免外景也跟着长焦跳动。
static void DrawHeldCamera(const ClimbSession& play,int rw,int rh,bool shoot)
{
    const MountainScene& world=play.world;
    float w=float(std::max(1,GetScreenWidth())),h=float(std::max(1,GetScreenHeight()));
    float t=play.cameraLift;
    const auto& backdrop=world.cameraBackdrop;
    if (!shoot || t<.15f || play.previewZoom==1)
    {
        int blur=1;
        int loc=GetShaderLocation(world.display,"cameraBlur");
        SetShaderValue(world.display,loc,&blur,SHADER_UNIFORM_INT);
        BeginTextureMode(backdrop);
        BeginShaderMode(world.display);
        DrawTexturePro(world.frameTarget.texture,{0,0,float(rw),-float(rh)},
            {0,0,float(backdrop.texture.width),float(backdrop.texture.height)},{0,0},0,WHITE);
        EndShaderMode();
        EndTextureMode();
        blur=0;
        SetShaderValue(world.display,loc,&blur,SHADER_UNIFORM_INT);
    }
    DrawTexturePro(backdrop.texture,{0,0,float(backdrop.texture.width),-float(backdrop.texture.height)},
        {0,0,w,h},{0,0},0,Fade(WHITE,shoot?1.f:Smooth(.17f,.96f,t)));

    // 手腕带动相机从右下方沿弧线抬起，靠近眼前时转平，再轻微回落。
    float up=Smooth(0,.86f,t);
    float turn=1-Smooth(.12f,1,t);
    float settle=Smooth(.58f,.82f,t)*(1-Smooth(.82f,1,t));
    float sway=settings.bob?up:0.f;
    float scale=fminf(w/1740.f,h/1100.f)*Lerp(.86f,1.f,up);
    float dx=turn*h*.23f+sway*scale*(2.7f*sinf(play.time*1.42f)+sinf(play.stride));
    float breathing=3*sinf(play.time*1.88f)+2*cosf(play.stride*2);
    float dy=h*(1-up)*1.06f+scale*(-17*settle+trip.flash*40+sway*breathing);
    Camera2D wrist{};
    wrist.target={1330,906};
    wrist.offset={w-190*scale+dx,h-92*scale+dy};
    wrist.rotation=-13*turn+settle*.8f;
    wrist.zoom=scale;
    BeginMode2D(wrist);
    float light=.52f+.48f*play.daylightFactor;
    Color tint=ColorLerp({102,125,165,255},WHITE,light);
    DrawTexture(world.fieldCamera,0,0,tint);

    // 原图为 1536×1024。将完整构图等比放入黑色液晶屏，超宽屏也不裁边。
    float fit=fminf(712.f/w,424.f/h);
    Rectangle lcd{512-w*fit*.5f,554-h*fit*.5f,w*fit,h*fit};
    float zoom=shoot?1.f:play.previewZoom;
    float width=rw/zoom,height=rh/zoom;
    Rectangle crop{(rw-width)*.5f,(rh-height)*.5f,width,-height};
    BeginShaderMode(world.display);
    DrawTexturePro(world.frameTarget.texture,crop,lcd,{0,0},0,WHITE);
    EndShaderMode();
    DrawCameraReadout(lcd,play.previewZoom);
    EndMode2D();
}

static ClimbAction DrawClimbOverlay(ClimbSession& play,float dt,bool showGroundGuide,Vector4 groundArrow,float guideHeight)
{
    int sw=std::max(1,GetScreenWidth()),sh=std::max(1,GetScreenHeight());
    LayoutUI();
    // 原遮罩直接切换，改为从当前进度淡入淡出，快速切换也不会跳变。
    // if (screen==Climbing && run.resting) { DrawRectangle(0,0,sw,sh,{96,96,96,45}); }
    if (screen==Climbing)
    {
        play.restFade=Clamp(play.restFade+(run.resting?dt:-dt)/.35f,0.f,1.f);
        if (play.restFade>0)
        {
            unsigned char alpha=(unsigned char)roundf(45.f*Smooth(0,1,play.restFade));
            DrawRectangle(0,0,sw,sh,{96,96,96,alpha});
        }
    }
    if (showGroundGuide && scaleUI>0)
    {
        // 从箭头中心沿镜头水平朝向取地面锚点，路线转向时文字不会绕着箭头转。
        float tx=groundArrow.x+play.flat.x*1.75f,tz=groundArrow.y+play.flat.z*1.75f;
        Vector3 anchor{tx,LayerHeight(tx,tz,guideHeight)+.07f,tz};
        if (fabsf(anchor.y-guideHeight)>3.f) { anchor.y=guideHeight+.07f; }
        if (Vector3DotProduct(anchor-play.camera.position,play.camera.target-play.camera.position)>.1f)
        {
            Vector2 p=GetWorldToScreenEx(anchor,play.camera,sw,sh);
            float px=(p.x-ox)/scaleUI,py=(p.y-oy)/scaleUI-22;
            // 文字随箭头淡出，保留阴影以便在雪地辨认。
            float alpha=fminf(.9f,(100-settings.transparency)*.035f);
            Color color={(unsigned char)settings.red,(unsigned char)settings.green,(unsigned char)settings.blue,255};
            CenterText(px+1,py+1,"峰顶方位",18,Fade(ink,alpha));
            CenterText(px,py,"峰顶方位",18,Fade(color,alpha));
        }
    }
    ClimbAction action=ClimbAction::Idle;
    bool freePointer=(screen!=Climbing && screen!=Entering) || !play.locked;
    if (freePointer) { UpdateMenuPointer(); }
    UpdateRenderPanel(freePointer);
    if (settingsOpen) { DrawSettings(); }
    // else if (screen==Menu) { action=DrawMenu(choice)?1:0; } // 已由独立二维界面处理。
    else if (screen==Journal) { if (DrawJournal(mountain,true)) { action=ClimbAction::Resume; } }
    else if (screen==Encounter) { if (DrawEncounter()) { action=ClimbAction::Resume; } }
    else if (screen==TrialSign) { if (DrawTrialNotice()) { action=ClimbAction::Resume; } }
    else if (screen==RegionMap)
    {
        if (DrawMountainMap(mountain,&play)) { action=ClimbAction::Resume; }
    }
    else if (screen==Markers)
    {
        int index=DrawMarkers(play.x,play.z);
        if (index==-2) { action=ClimbAction::Resume; }
        if (index>=0)
        {
            play.TravelTo(index);
            action=ClimbAction::Resume;
        }
    }
    else if (screen==Backpack) { if (DrawBackpack()) { action=ClimbAction::CloseBackpack; } }
    else if (screen==Paused) { action=DrawPause(); }
    else if (screen==SummitBoard) { action=DrawSummitList(); }
    else if (screen==Result) { action=DrawResult(); }
    // 地面箭头独立绘制，H 键只控制界面。
    else if (screen==Climbing && multiplayer && (run.aid.down || run.aid.target))
    {
        DrawRescueHUD();
    }
    else if (multiplayer && screen==Climbing && GestureWheelOpen())
    {
        DrawGestureHUD(play.hud);
    }
    else if (screen==Climbing || screen==Entering)
    {
        const char* weatherNames[]={"晴天","阴天","大雾","暴风雪"};
        const char* skyName=weatherNames[play.mode];
        int weatherIcon=SunIcon+play.mode;
        if (play.manual<0)
        {
            skyName=play.snowAmount>.1f?(play.wind>.53f?"暴风雪":"飘雪"):
                (play.climate.y>.052f?"薄雾":play.climate.x>.3f?"阴天":"晴天");
            weatherIcon=play.snowAmount>.1f?SnowIcon:
                (play.climate.y>.052f?FogIcon:play.climate.x>.3f?CloudIcon:SunIcon);
        }
        if (play.rainfall>.06f) { skyName="阵雨"; weatherIcon=CloudIcon; }
        // 天气信息已合并至右上角图标面板。
        // Box(25,210,333,43,ink);
        // Label(42,220,TextFormat("%s  /  %s    气温 %.1f C",skyName,manual<0?"自动天气":"固定天气",run.air),19);
        // DrawClimbHUD(z,x,flat,weatherIcon,skyName,manual<0,locked,hud);
        if (!trip.camera && play.cameraLift<.45f)
        {
            if (multiplayer && play.hud && screen==Climbing) { DrawCampfireHUD(play); }
            if (multiplayer && play.hud && screen==Climbing) { DrawFieldCampHUD(play); }
            DrawClimbHUD(play.z,play.x,play.flat,weatherIcon,skyName,play.manual<0,play.locked,play.hud);
        }
        if (screen==Climbing && (trip.camera || play.cameraLift<.45f)) { DrawFieldHUD(play.hud,play.cameraLift>0,play.x,play.z); }
        if (screen==Climbing && play.hud) { DrawHazardNotice(play.hazard); }
        if (multiplayer && play.hud && screen==Climbing && !trip.camera && run.aid.nearby) { DrawRescueHUD(); }
        if (multiplayer && play.hud && screen==Climbing && !trip.camera && play.cameraLift<.05f) { DrawGestureHUD(true); }
        // DrawGroupCountdown(play.camera.position); // 旧定时提示改为左上角遥控取景。
        if (screen==Climbing && play.hud && !trip.camera && NearTrialSign(play.x,play.z))
        {
            float y=398;
            Tile(508,y,264,42);
            CenterText(640,y+11,TextFormat("%s    查看未解锁区域",Shortcut(ActUse)),18,gold);
        }
    }
    /* 原场景演示面板已由攀登状态面板替代。
    if (hud)
    {
        const char* names[]={"SUN BREAKS","OVERCAST","DENSE FOG","BLIZZARD"};
        DrawRectangle(20,20,276,64,Color{11,23,37,155});
        DrawText(TextFormat("RIDGE   /   %04d M",int(3420+Height(x,z))),34,31,20,RAYWHITE);
        DrawText(TextFormat("%s    %s",names[mode],manual<0?"AUTO":"HOLD"),34,59,14,LIGHTGRAY);
        if (time<12 || !locked)
        {
            DrawText("WASD  Walk     Shift  Run     0-4  Weather     R  Reset     H  HUD     Tab  Cursor",24,GetScreenHeight()-40,16,WHITE);
        }
    }
    */
    return action;
}

ClimbAction DrawClimbFrame(ClimbSession& play,float dt,bool readyToShoot)
{
    auto& world=play.world;
    // C 键仍立即切换操作状态。反复按键时沿当前动作原路返回，不重置姿势。
    if (screen==Climbing && IsTextureValid(world.fieldCamera) && IsRenderTextureValid(world.cameraBackdrop))
    {
        play.cameraLift=Clamp(play.cameraLift+(trip.camera?dt/.43f:-dt/.32f),0,1);
        if (trip.camera) { play.previewZoom=trip.zoom; }
    }
    else { play.cameraLift=0; }
    // 直接使用含俯仰的镜头方向，零向量表示关灯。
    Vector3 beam{};
    // bool timed=multiplayer && screen==Climbing && trip.shutterAt>0 && OnlineSeconds()>=trip.shutterAt && readyToShoot;
    bool remote=multiplayer && screen==Climbing && trip.tripodActive;
    if (run.lampOn && screen!=Menu && screen!=Result)
    {
        beam=Vector3Normalize(play.camera.target-play.camera.position);
    }
    // 位置跟随镜头的水平朝向，箭头方向与罗盘共用山路目标。
    Vector4 groundArrow{};
    float guideHeight=run.footY;
    // 箭头和文字共用开关，休息时临时隐藏，保留玩家设置。
    // 只有携带并主动开启引导仪时才投射箭头。
    // bool showGroundGuide=screen==Climbing && !run.resting && settings.groundGuide && settings.transparency<100;
    bool showGroundGuide=!remote && !GestureWheelOpen() && !SummitCountdown() && !run.aid.down && !run.aid.target && screen==Climbing && run.items[4] && run.guiding && !run.resting &&
        !run.falling && !trip.camera && play.cameraLift==0 && settings.groundGuide && settings.transparency<100;
    if (showGroundGuide)
    {
        Vector2 route=RouteDirection(play.x,play.z);
        groundArrow={play.x+play.flat.x*4.3f,play.z+play.flat.z*4.3f,route.x,route.y};
        // 逐段找前方的同层地表，避免引导投影同时画到洞内和洞顶。
        for (int step=1;step<=8;step++)
        {
            float d=4.3f*step/8;
            float y=LayerHeight(play.x+play.flat.x*d,play.z+play.flat.z*d,guideHeight);
            if (y==noGround) { showGroundGuide=false; groundArrow={}; break; }
            guideHeight=y;
        }
    }
    // 场景与菜单分开绘制，降低渲染比例不影响界面清晰度。
    int sw=std::max(1,GetScreenWidth()),sh=std::max(1,GetScreenHeight());
    float scale=settings.render*.01f;
    if (settings.fullscreen) { scale*=fminf(1,float(widths[settings.resolution])/sw); }
    int rw=std::max(1,int(roundf(sw*scale))),rh=std::max(1,int(roundf(sh*scale)));
    // 原生尺寸、不需要后处理时直接绘制，省去一次全屏拷贝。
    // 手记和地图会冻结游戏时间，只绘制第一帧山景。翻页、读图或切换委托时复用底图。
    // 多人打开面板时只暂停自己的操作，其他人的动画和网络时钟继续推进。
    bool frozen=!multiplayer && (screen==Journal || screen==RegionMap || screen==Backpack || screen==Markers);
    static int frozenWidth=0,frozenHeight=0;
    bool useScene=remote || frozen || play.cameraLift>0 || settings.aa || settings.brightness!=100 || rw!=sw || rh!=sh || resolutionFactor<1;
    if (useScene && (world.frameTarget.texture.width!=rw || world.frameTarget.texture.height!=rh))
    {
        frozenWidth=0;
        if (world.frameTarget.id) { UnloadRenderTexture(world.frameTarget); }
        world.frameTarget=LoadRenderTexture(rw,rh);
        if (IsRenderTextureValid(world.frameTarget)) { SetTextureFilter(world.frameTarget.texture,TEXTURE_FILTER_BILINEAR); }
    }
    useScene=useScene && IsRenderTextureValid(world.frameTarget);
    if (!useScene) { play.cameraLift=0; }
    if (remote && (!useScene || !PrepareTripodPreview(world,sw,sh)))
    {
        // 显存不足时退出遥控，避免隐藏全部操作提示后留下黑窗。
        remote=trip.tripodActive=false;
        FieldMessage("无法创建相机预览");
    }
    bool expose=ShutterDue(play,remote,readyToShoot);
    // 统一移到 DrawClimbOverlay 中更新。遥控拍摄跳过整个界面。
    BeginDrawing();
    if (frozen && useScene && frozenWidth>0)
    {
        BeginSceneStats(true);
        BeginShaderMode(world.display);
        DrawTexturePro(world.frameTarget.texture,{0,0,float(frozenWidth),-float(frozenHeight)},
            {0,0,float(sw),float(sh)},{0,0},0,WHITE);
        EndShaderMode();
        ClimbAction action=DrawClimbOverlay(play,dt,false,{},run.footY);
        DrawRenderPanel(frozenWidth,frozenHeight,0,0,0,0);
        DrawMenuPointer();
        EndDrawing();
        EndFrameStats();
        return action;
    }
    // bool shoot=trip.camera && pressed; // 原来按下即拍，现在两种机位共用延迟快门。
    bool shoot=trip.camera && expose;
    BeginRenderTimer(screen==Climbing && IsWindowFocused());
    if (remote) { RefreshTripod(play,expose,sw,sh); }
    ApplySceneUniforms(play,beam,groundArrow,guideHeight,false);
    if (useScene)
    {
        BeginTextureMode(world.frameTarget);
        // 固定显存大小，仅改变本帧视口，避免调节比例时反复销毁纹理。
        float factor=fmaxf(resolutionFactor,50.f/settings.render);
        rw=std::max(1,int(roundf(rw*factor)));
        rh=std::max(1,int(roundf(rh*factor)));
        rlViewport(0,0,rw,rh);
    }
    frozenWidth=frozen && useScene?rw:0;
    frozenHeight=rh;
    ClearBackground({181,202,220,255});
    BeginSceneStats();
    std::vector<PhotoTag> tags;
    // 玩家主视角始终跟随本人，手持快门仍沿用原来的变焦视角。
    Camera3D view=play.camera;
    if (play.cameraLift>0 && !shoot) { view.fovy=float(settings.fov); }
    int triangles=1,vertices=0,meshCount=0;
    int snowQuads=DrawSceneView(play,view,dt,beam,false,shoot?&tags:nullptr,triangles,vertices,meshCount);
    EndSceneStats();
    if (useScene)
    {
        EndTextureMode();
        Vector2 viewSize{float(rw),float(rh)};
        SetShaderValue(world.display,GetShaderLocation(world.display,"viewSize"),&viewSize,SHADER_UNIFORM_VEC2);
        // 举稳后只需合成背屏与虚化背景。快门帧始终先输出无界面的原画。
        if (play.cameraLift<1 || shoot || SummitCountdown())
        {
            BeginShaderMode(world.display);
            DrawTexturePro(world.frameTarget.texture,{0,0,float(rw),-float(rh)},{0,0,float(sw),float(sh)},{0,0},0,WHITE);
            EndShaderMode();
        }
    }
    EndRenderTimer();

    // 倒计时期间跳过所有界面层，包括调试面板、暂停页、单反和三脚架小窗。
    if (SummitCountdown())
    {
        LayoutUI();
        DrawSummitHUD(play);
        EndDrawing();
        EndFrameStats();
        return ClimbAction::Idle;
    }

    // 从后处理完成的画面拍照，随后叠加操作界面和最上层调试面板。
    if (shoot)
    {
        FinishShot(play,std::move(tags));
        // if (timed) { trip.shutterAt=0; } // 手动快门不收架。
    }
#if 0 // 原定时拍摄需要用整屏暗场掩盖机位切换。现在只让取景小窗短暂变暗。
    // 定时曝光时用短暂的暗场遮住机位切换，完成后仍在原地自由活动。
    static double curtainUntil=0;
    if (timed) { curtainUntil=GetTime()+.14; }
    if (multiplayer && GetTime()<curtainUntil)
    {
        // 即使窗口切到后台暂停本人的动作，暗场也按实时时间结束。
        DrawRectangle(0,0,sw,sh,Fade(BLACK,Clamp(float((curtainUntil-GetTime())/.14),0,1)));
    }
#endif
    if (remote)
    {
        // 跳过所有 HUD、罗盘、机位标签和 F4 面板，不更改玩家原来的显示设置。
        float margin=.026f*sh;
        Rectangle rect={margin,margin,.32f*sw,.32f*sh};
        DrawRectangleRec({rect.x-2,rect.y-2,rect.width+4,rect.height+4},Fade(BLACK,.72f));
        DrawTripodImage(world,world.tripodPreview.texture,rect);
        // 临时轮盘仅画到本机窗口，预览纹理和保存的照片都没有它。
        if (GestureWheelOpen()) { LayoutUI(); DrawGestureHUD(false); }
        LayoutUI();
        DrawSummitHUD(play);
        if (trip.flash>0) { DrawRectangleRec(rect,Fade(BLACK,trip.flash*5.5f)); }
        DrawPhotoFeedback(world.photoPrint,world.photoFallback);
        EndDrawing();
        EndFrameStats();
        return ClimbAction::Idle;
    }
    if (play.cameraLift>0) { DrawHeldCamera(play,rw,rh,shoot); }
    ClimbAction action=DrawClimbOverlay(play,dt,showGroundGuide,groundArrow,guideHeight);
    if (multiplayer) { DrawSummitHUD(play); }
    // 原左上角帧率移至最后一层绘制，保证所有游戏弹窗下都可查看。
    // if (settings.showFPS && (screen!=Climbing || hud)) { DrawFPS(10,2); }
    if (screen==Entering)
    {
        world.DrawEntrance(Smooth(0,1,world.fadeRemaining/.8f));
        world.fadeRemaining=fmaxf(0,world.fadeRemaining-dt);
    }
    DrawRenderPanel(useScene?rw:sw,useScene?rh:sh,triangles,vertices,meshCount,snowQuads);
    if ((screen!=Climbing && screen!=Entering) || !play.locked) { DrawMenuPointer(); }
    DrawPhotoFeedback(world.photoPrint,world.photoFallback);
    EndDrawing();
    EndFrameStats();
    if (screen==Entering && world.fadeRemaining<=0)
    {
        UnloadRenderTexture(world.entrance);
        world.entrance={};
        screen=Climbing;
    }
    return action;
}
