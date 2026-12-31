#include "Climb.h"
#include "BaseShop.h"
#include "Multiplayer.h"
#include "ClimbSession.h"
#include "Expedition.h"
#include "JournalUI.h"
#include "Landscape.h"
#include "MountainMap.h"
#include "MountainScene.h"
#include "MountainUI.h"
#include "ResourcePack.h"
#include "SceneRenderer.h"
#include "Settings.h"
#include "SettingsUI.h"
#include "Summit.h"
#include "TerrainCache.h"
#include "Wind.h"
#include <algorithm>
#if defined(_WIN32) && !defined(SNOW_TERRAIN_BAKER)
#include "external/glad.h"
#define GLFW_INCLUDE_NONE
#include "external/glfw/include/GLFW/glfw3.h"
#include <cstdio>
#endif

#ifdef SNOW_TERRAIN_BAKER
// 独立发布工具只生成场景，不进入游戏、不加载或修改玩家存档。
int wmain(int argc,wchar_t** argv)
{
    return argc==3?BakeAllTerrain(argv[1],argv[2]):1;
}
#else
#ifdef _WIN32
static bool CheckGraphicsStartup()
{
    // 检查这次窗口实际取得的上下文。rlGetVersion() 只反映编译选项。
    const bool ready=IsWindowReady();
    if (ready && GLAD_GL_VERSION_3_3) { return true; }

    const int error=glfwGetError(nullptr);
    if (ready || error==GLFW_VERSION_UNAVAILABLE || error==GLFW_API_UNAVAILABLE)
    {
        ShowStartupError(L"当前显卡或驱动无法提供游戏需要的 OpenGL 3.3。\n\n"
                         L"请从电脑或显卡厂商官网下载并安装最新显卡驱动，然后重启电脑。\n"
                         L"如果有两块显卡，请在 Windows 图形设置中为 SnowMountain.exe 选择高性能显卡。\n\n"
                         L"如果显卡本身不支持 OpenGL 3.3，需要使用支持该版本的显卡。");
    }
    else
    {
        ShowStartupError(L"无法创建游戏窗口或初始化图形设备。\n\n"
                         L"请检查显示设置和显卡驱动。如果正在使用远程桌面，请在本机重试。\n"
                         L"游戏需要 OpenGL 3.3 或更高版本。");
    }
    if (ready) { CloseWindow(); }
    return false;
}
#endif

int main()
{
    // 原窗口 MSAA 需重建窗口才能切换，改用即时切换的场景 FXAA。
    // SetConfigFlags(FLAG_WINDOW_RESIZABLE|FLAG_VSYNC_HINT|FLAG_MSAA_4X_HINT);
    SetConfigFlags(FLAG_WINDOW_RESIZABLE|FLAG_VSYNC_HINT);
#ifdef _WIN32
    // raylib 默认遇到图形设备激活失败会直接退出。仅在启动期间接管日志，让错误返回到下方提示。
    SetTraceLogCallback([](int,const char* format,va_list args) {
        std::vfprintf(stdout,format,args);
        std::fputc('\n',stdout);
    });
#endif
#ifdef SNOW_PACKED_TERRAIN
    InitWindow(1280,720,"雪境之巅  |  SnowMountain");
#else
    InitWindow(1280,720,"雪境之巅  |  SnowMountain   ·   试玩版");
#endif
#ifdef _WIN32
    SetTraceLogCallback(nullptr);
    if (!CheckGraphicsStartup()) { return 1; }
#endif
    SetExitKey(KEY_NULL);
    SetWindowMinSize(960,540);
    // 切到资源目录后再加载随包字体。
    SetTargetFPS(120);
    SetRandomSeed(7182);
#ifdef SNOW_PACKED_TERRAIN
    // 原来所有读写都相对 exe。先按程序路径打开 PAK，再切换到玩家目录。
    // if (ChangeDirectory(GetApplicationDirectory())!=0 || !OpenResourcePack())
    if (!OpenResourcePack() || !PreparePlayerDirectory())
    {
        CloseWindow();
        return 1;
    }
#else
    if (ChangeDirectory(GetApplicationDirectory())!=0 || ChangeDirectory("SnowMountain/Data")!=0)
    {
        TraceLog(LOG_ERROR,"SnowMountain/Data missing");
        return 1;
    }
#endif
    LoadMountainFont();
    LoadMenuArt();
    LoadTimes();
    LoadProgress();
    LoadSettings();

    MountainScene world;
    ClimbSession play{world};
    int choice=mountain;
    // 首次点击开始攀登才生成山体，避免菜单提交几何和阴影。
    // buildMountain("雪境之巅",20,95);
    InitAudioDevice();
    AudioStream sound={};
    if (IsAudioDeviceReady())
    {
        SetMasterVolume(settings.master*.01f);
        sound=LoadAudioStream(44100,32,1);
        if (IsAudioStreamValid(sound))
        {
            SetAudioStreamCallback(sound,WindAudio);
            PlayAudioStream(sound);
        }
    }
    ApplySettings(world.land,world.display,true);
    PrepareMenuImages();

    // showLoading("雪境之巅",100);
    // 仅模拟启动进度，不连接服务器。持续刷新窗口，允许关闭。
    double boot=GetTime();
    while (!WindowShouldClose())
    {
        int percent=std::min(100,int((GetTime()-boot)*100));
        world.ShowLoading("雪境之巅",percent,true);
        if (percent==100) { break; }
    }

    while (!WindowShouldClose() && !quitDemo)
    {
        // 菜单和游戏内都持续收包。只有连接失效才从这里退出整个多人模式。
        PollControls();
        if (!UpdateMultiplayer())
        {
            CloseAlbum(true);
            settingsOpen=journalOpen=albumTab=false;
            // 原 play.HandleAction(ClimbAction::ReturnToMenu,choice) 只处理房内掉线。
            // 必须在 multiplayer 仍为 true 时结束本局，否则会误清单机标记。
            if (screen!=Menu) { play.HandleAction(ClimbAction::ReturnToMenu,choice); }
            ExitMultiplayer(choice);
            ShowDisconnectNotice();
            continue;
        }
        // 最小化时只维持房间连接，避免在后台持续绘制山体。
        if (multiplayer && IsWindowMinimized())
        {
            trip.exposeAt=0; // 后台期间不补拍。
            fireGain.store(0);
            if (screen!=Menu)
            {
                // 最小化仍按房间时钟完成召集，不让其余同伴卡在等待阶段。
                UpdateSummit(play);
                UpdateRoomPlayers(play);
            }
            WaitTime(.03);
            PollInputEvents();
            continue;
        }
        if (multiplayer && DrawReconnectFrame()) { trip.exposeAt=0; continue; }
        bool readyToShoot=PhotoReady();
        if (!settingsOpen && !EditingNickname() && Pressed(ActFullscreen))
        {
            settings.fullscreen=!settings.fullscreen;
            ApplySettings(world.land,world.display,true);
            SaveSettings();
        }
        // 准备阶段提前结束本帧，不执行任何相机、天气、阴影或场景后处理。
        if (screen==Menu)
        {
            bool start=DrawMenuFrame(choice);
            ApplyPendingSettings(world.land,world.display);
            if (start) { play.Start(choice); }
            continue;
        }

        float dt=play.Update();
        if (multiplayer) { UpdateRoomPlayers(play); }
        ClimbAction action=DrawClimbFrame(play,dt,readyToShoot);
        ApplyPendingSettings(world.land,world.display);
        play.HandleAction(action,choice);
    }

    PhotoReady(true);
    ShutdownMultiplayer();
    CloseAlbum(true);
    world.Release();
    UnloadMountainMaps();
    FreeMenuImages();
    UnloadMenuArt();
    UnloadFont(uiFont);
    if (IsAudioStreamValid(sound)) { UnloadAudioStream(sound); }
    if (IsAudioDeviceReady()) { CloseAudioDevice(); }
    CloseWindow();
    return 0;
}
#endif
