#include "Landscape.h"
#include "Wind.h"
#include "MountainUI.h"
#include "SettingsUI.h"
#include "Sea/SceneShader.h"
#include "SceneBatch.h"

static const Vector3 sun=Vector3Normalize({-.62f,.67f,-.43f});
static const Vector3 climates[]={{.06f,0,.065f},{.83f,.055f,.2f},{.97f,.91f,.13f},{1,.81f,1}};
static constexpr float eyeHeight=1.64f;

/* 旧版每个 VAO 各调用一次，多网格提交改为 SceneBatch.h 统一处理。
// 静态网格均使用世界坐标。同一个 VAO 的可见片段合成一次 MultiDraw。
static bool DrawVisible(const Mesh& mesh,const std::vector<DrawPart>& parts)
{
    static std::vector<GLint> starts;
    static std::vector<GLsizei> counts;
    static std::vector<const void*> offsets;
    starts.clear(); counts.clear(); offsets.clear();
    int end=-1,total=0;
    for (const auto& part:parts)
    {
        if (!InFrustum(part.bounds)) { continue; }
        if (end==part.first) { counts.back()+=part.count; }
        else
        {
            counts.push_back(part.count);
            if (mesh.indices) { offsets.push_back(reinterpret_cast<const void*>(size_t(part.first)*sizeof(unsigned short))); }
            else { starts.push_back(part.first); }
        }
        end=part.first+part.count;
        total+=part.count;
    }
    if (!total) { return false; }
    rlEnableVertexArray(mesh.vaoId);
    if (mesh.indices)
    {
        glMultiDrawElements(GL_TRIANGLES,counts.data(),GL_UNSIGNED_SHORT,offsets.data(),int(counts.size()));
    }
    else { glMultiDrawArrays(GL_TRIANGLES,starts.data(),counts.data(),int(counts.size())); }
    rlDisableVertexArray();
    // 面板的普通 DrawArrays / DrawElements 计数不包含 MultiDraw。
    if (drawArraysGL) { CountDraw(GL_TRIANGLES,total); }
    return true;
}

*/
static bool CanWalk(float x,float z)
{
    // 去掉路线前后及两侧的空气墙，只保留场景实体碰撞。
    // if (z>32 || z<WorldZ(-106)-.3f || fabsf(x-Trail(z))>9) { return false; }
    // for (const auto& r:rocks) // 只查询当前格，动物和玩家共用同一套碰撞。
    auto cell=obstacleCells.find(CellKey(int(floorf(x/8)),int(floorf(z/8))));
    if (cell==obstacleCells.end()) { return true; }
    for (int i:cell->second)
    {
        const auto& r=rocks[i];
        float dx=x-r.x,dz=z-r.z;
        if (dx*dx+dz*dz<r.r*r.r) { return false; }
    }
    return true;
}

#include "Wildlife.h"

// 取脚边一小片地面的日照比例，避免踏过阴影边缘时因单点变化而闪烁。
static float SunlightAt(float x,float z,Image depth,Matrix lightVP)
{
    if (!depth.data) { return 1.f; }
    float lit=0;
    for (int i=-1;i<=1;i++)
    {
        for (int j=-1;j<=1;j++)
        {
            float px=x+i*.22f,pz=z+j*.22f;
            Vector3 q=Vector3Transform({px,Height(px,pz)+.16f,pz},lightVP)*.5f+Vector3{.5f,.5f,.5f};
            if (q.x<0 || q.x>=1 || q.y<0 || q.y>=1) { lit++; continue; }
            Color d=GetImageColor(depth,int(q.x*depth.width),int(q.y*depth.height));
            // 与 depth.frag 的双通道深度编码一致。
            if (q.z-.000055f<=(d.r+d.g/255.f)/255.f) { lit++; }
        }
    }
    return lit/9.f;
}

// 窗口尺寸只在显示模式或分辨率变化时调整，其他设置不打断用户手动缩放。
static void ApplySettings(Shader land,Shader display,bool resize)
{
    if (resize)
    {
        if (IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE)!=bool(settings.fullscreen))
        {
            ToggleBorderlessWindowed();
        }
        if (!settings.fullscreen)
        {
            int monitor=GetCurrentMonitor();
            int w=GetMonitorWidth(monitor),h=GetMonitorHeight(monitor);
            Vector2 origin=GetMonitorPosition(monitor);
            int width=std::max(960,std::min({widths[settings.resolution],w-20,(h-80)*16/9}));
            int height=width*9/16;
            SetWindowSize(width,height);
            SetWindowPosition(int(origin.x)+(w-width)/2,int(origin.y)+(h-height)/2);
        }
    }
    if (settings.vsync) { SetWindowState(FLAG_VSYNC_HINT); }
    else { ClearWindowState(FLAG_VSYNC_HINT); }
    SetTargetFPS(frameLimits[settings.fps]);
    if (IsAudioDeviceReady()) { SetMasterVolume(settings.master*.01f); }
    windGain.store(settings.wind*.01f);
    stepGain.store(settings.steps*.01f);
    breathGain.store(settings.breath*.01f);
    clickGain.store(settings.click*.01f);
    if (!land.id || !display.id) { return; } // 选山时尚未加载场景着色器。
    float brightness=settings.brightness*.01f;
    SetShaderValue(display,GetShaderLocation(display,"brightness"),&brightness,SHADER_UNIFORM_FLOAT);
    SetShaderValue(display,GetShaderLocation(display,"fxaa"),&settings.aa,SHADER_UNIFORM_INT);
    SetShaderValue(land,GetShaderLocation(land,"shadowQuality"),&settings.shadows,SHADER_UNIFORM_INT);
    float mountainHaze=settings.mountainHaze*.01f;
    SetShaderValue(land,GetShaderLocation(land,"mountainHaze"),&mountainHaze,SHADER_UNIFORM_FLOAT);
    Vector4 tint{settings.red/255.f,settings.green/255.f,settings.blue/255.f,1.f-settings.transparency*.01f};
    SetShaderValue(land,GetShaderLocation(land,"guideTint"),&tint,SHADER_UNIFORM_VEC4);
}

int main()
{
    // 原窗口 MSAA 需重建窗口才能切换，改用即时切换的场景 FXAA。
    // SetConfigFlags(FLAG_WINDOW_RESIZABLE|FLAG_VSYNC_HINT|FLAG_MSAA_4X_HINT);
    SetConfigFlags(FLAG_WINDOW_RESIZABLE|FLAG_VSYNC_HINT);
    InitWindow(1280,720,"雪境之巅  |  SnowMountain   ·   单机试玩版");
    SetExitKey(KEY_NULL);
    SetWindowMinSize(960,540);
    // 切到资源目录后再加载随包字体。
    SetTargetFPS(120);
    SetRandomSeed(7182);
    if (ChangeDirectory(GetApplicationDirectory())!=0 || ChangeDirectory("SnowMountain/Data")!=0)
    {
        TraceLog(LOG_ERROR,"SnowMountain/Data missing");
        return 1;
    }
    LoadMountainFont();
    LoadTimes();
    LoadProgress();
    LoadSettings();
    RenderTexture2D entrance{};
    float fadeRemaining=0;
    auto drawEntrance=[&](float alpha)
    {
        DrawTexturePro(entrance.texture,{0,0,float(entrance.texture.width),-float(entrance.texture.height)},
            {0,0,float(GetScreenWidth()),float(GetScreenHeight())},{0,0},0,Fade(WHITE,alpha));
    };
    auto showLoading=[&](const char* name,int percent,bool startup=false)
    {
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
        LayoutUI();
        float progress=percent*.01f;
        if (startup)
        {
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
            const char* stage=percent<20?"正在加载材质":percent<76?"正在生成山体":percent<89?"正在布置地物":"正在计算光照";
            Label(112,604,stage,20,paper);
            CenterText(1134,600,TextFormat("%d%%",percent),25,teal);
            Meter(112,644,1056,progress,teal);
            if (entrance.id)
            {
                EndTextureMode();
                rlColorMask(true,true,true,true);
                drawEntrance(1);
            }
        }
        // 加载进度条只显示填充，隐藏圆形滑块。
        // DrawCircleV(UIPos(460+360*progress,505),5*scaleUI,gold);
        DrawRenderPanel(GetScreenWidth(),GetScreenHeight(),0,0,0,0);
        EndDrawing();
        EndFrameStats();
    };
    Shader land{},sky{},depth{},display{};
    RenderTexture scene{},shadow{},peaks{};
    Material surface{},caster{};
    Texture2D flake{};
    int exposureLoc=-1;
    // 场景专用资源只在正式出发时创建。启动和选山只使用字体及二维绘图。
    auto loadSceneResources=[&]()
    {
        showLoading(routes[mountain].name,0);
        land=LoadShader("land.vert","land.frag");
        sky=LoadShader("sky.vert","sky.frag");
        depth=LoadShader("land.vert","depth.frag");
        display=LoadShader(nullptr,"display.frag");
        for (Shader s:{land,sky,depth,display})
        {
            if (!IsShaderValid(s) || s.id==rlGetShaderIdDefault())
            {
                TraceLog(LOG_ERROR,"SnowMountain shader failed");
                return false;
            }
        }
        shadow=LoadRenderTexture(3072,3072);
        if (!IsRenderTextureValid(shadow)) { TraceLog(LOG_ERROR,"Cannot allocate shadow map"); return false; }
        peaks=LoadRenderTexture(2048,2048);
        if (!IsRenderTextureValid(peaks)) { TraceLog(LOG_ERROR,"Cannot allocate ridge shadows"); return false; }
        surface=LoadMaterialDefault(); caster=LoadMaterialDefault();
        showLoading(routes[mountain].name,5);
        surface.shader=land;
        caster.shader=depth;
        const char* files[]={"snow_02_diff.png","snow_02_nor_gl.png","rock_face_03_diff.png","rock_face_03_nor_gl.png"};
        const char* maps[]={"snowTex","snowN","stoneTex","stoneN","depthTex"};
        for (int i=0;i<5;i++)
        {
            Texture2D tex=i==4?shadow.texture:LoadTexture(files[i]);
            if (!IsTextureValid(tex)) { TraceLog(LOG_ERROR,"Missing mountain texture"); return false; }
            if (i<4)
            {
                GenTextureMipmaps(&tex);
                SetTextureFilter(tex,TEXTURE_FILTER_TRILINEAR);
                SetTextureWrap(tex,TEXTURE_WRAP_REPEAT);
            }
            land.locs[SHADER_LOC_MAP_DIFFUSE+i]=GetShaderLocation(land,maps[i]);
            SetMaterialTexture(&surface,i,tex);
            if (i<4) { showLoading(routes[mountain].name,8+i*3); }
        }
        land.locs[SHADER_LOC_MAP_DIFFUSE+5]=GetShaderLocation(land,"ridgeTex");
        SetMaterialTexture(&surface,5,peaks.texture);
        Texture2D meadow=LoadTexture("meadow.png");
        if (!IsTextureValid(meadow)) { TraceLog(LOG_ERROR,"Missing meadow.png"); return false; }
        GenTextureMipmaps(&meadow);
        SetTextureFilter(meadow,TEXTURE_FILTER_TRILINEAR);
        SetTextureWrap(meadow,TEXTURE_WRAP_REPEAT);
        land.locs[SHADER_LOC_MAP_DIFFUSE+6]=GetShaderLocation(land,"meadowTex");
        SetMaterialTexture(&surface,6,meadow);
        exposureLoc=GetShaderLocation(land,"eyeBoost");
        for (Shader s:{land,sky}) { SetShaderValue(s,GetShaderLocation(s,"sun"),&sun,SHADER_UNIFORM_VEC3); }
        flake=FlakeTexture();
        ApplySettings(land,display,false);
        return true;
    };
    std::vector<Mesh> meshes;
    std::vector<int> kinds;
    Matrix lightVP{};
    Image sunDepth{};
    auto releaseScene=[&]()
    {
        ReleaseLandscape();
        wildlife.clear();
        plantRoots.clear();
        pasture.clear();
        brookGain.store(0);
        if (entrance.id) { UnloadRenderTexture(entrance); entrance={}; fadeRemaining=0; }
        for (Mesh m:meshes) { UnloadMesh(m); }
        meshes.clear(); meshParts.clear(); kinds.clear(); rocks.clear(); trees.clear(); posts.clear(); baseFootprints.clear();
        if (scene.id) { UnloadRenderTexture(scene); scene={}; }
        if (trailMap.id) { UnloadTexture(trailMap); trailMap={}; }
        if (sunDepth.data) { UnloadImage(sunDepth); sunDepth={}; }
        if (surface.maps)
        {
            // 阴影纹理由 RenderTexture 持有，不能随材质重复释放。
            surface.maps[4].texture={};
            surface.maps[5].texture={};
            UnloadMaterial(surface); surface={};
        }
        if (caster.maps) { UnloadMaterial(caster); caster={}; }
        if (display.id) { UnloadShader(display); }
        if (sky.id) { UnloadShader(sky); }
        if (peaks.id) { UnloadRenderTexture(peaks); peaks={}; }
        if (shadow.id) { UnloadRenderTexture(shadow); shadow={}; }
        if (flake.id) { UnloadTexture(flake); flake={}; }
        land={}; sky={}; depth={}; display={};
        if (clipQuery) { glDeleteQueries(1,&clipQuery); clipQuery=0; }
        if (renderTimer) { glDeleteQueries(1,&renderTimer); renderTimer=0; }
        timerPending=false;
        resolutionFactor=1;
        gpuMs=0;
        waitingForClip=false;
        lastStats={};
    };
    // 仅换山时重建地形和光照。重试沿用相同的岩石布局。
    auto buildMountain=[&](const char* title,int begin,int end)
    {
        // 前 20% 加载场景资源，其余按地形、地物和阴影实际完成步骤更新。
        auto progress=[&](int value){ showLoading(title,begin+(end-begin)*value/100); };
        progress(0);
        ReleaseLandscape();
        for (Mesh m:meshes) { UnloadMesh(m); }
        meshes.clear(); meshParts.clear(); kinds.clear(); rocks.clear();
        if (sunDepth.data) { UnloadImage(sunDepth); }
        SetRandomSeed(7182+mountain*103);
        for (int z=-440;z<440;z+=220)
        {
            for (int x=-330;x<330;x+=220)
            {
                meshes.push_back(Ground(x,z));
                kinds.push_back(0);
                progress(int(meshes.size())*5); // 12 块山体网格占场景进度的 60%
            }
        }
        meshes.push_back(Scree());
        kinds.push_back(1);
        progress(70);
        Landmarks(meshes,kinds);
        Trailhead(meshes,kinds);
        progress(74);
        Woodland(meshes,kinds);
        // 水面最后合批，可从烘焙阴影中单独排除。
        meshes.push_back(Creek()); kinds.push_back(8);
        IndexObstacles();
        // 山体及树石重新分布后，旧标记若被覆盖，优先找附近同一坡面的空地。
        for (Marker& p:marks[mountain])
        {
            if (CanWalk(p.x,p.z)) { continue; }
            float h=Height(p.x,p.z);
            bool found=false;
            for (float r=.5f;r<=8 && !found;r+=.5f)
            {
                for (int i=0;i<16;i++)
                {
                    float px=p.x+r*cosf(i*PI/8),pz=p.z+r*sinf(i*PI/8);
                    if (CanWalk(px,pz) && fabsf(Height(px,pz)-h)<3)
                    {
                        p.x=px; p.z=pz; found=true; break;
                    }
                }
            }
        }
        progress(78);
        UploadLandscape(meshes,kinds);
        progress(83);
        BuildTrailMap();
        progress(87);
        Vector3 biome{profiles[mountain].rise,profiles[mountain].snow,float(mountain)};
        SetShaderValue(land,GetShaderLocation(land,"biome"),&biome,SHADER_UNIFORM_VEC3);
        // 太阳位置固定，山体和岩石的投影只需生成一次。
        Vector3 focus{summitX[mountain]*.5f,profiles[mountain].rise*.5f,WorldZ(-40)};
        Camera3D light{focus+sun*425,focus,{0,1,0},183*Stretch(),CAMERA_ORTHOGRAPHIC};
        rlSetClipPlanes(.1,850);
        BeginTextureMode(shadow);
        ClearBackground(WHITE);
        BeginMode3D(light);
        lightVP=MatrixMultiply(rlGetMatrixModelview(),rlGetMatrixProjection());
        // for (Mesh m:meshes) { DrawMesh(m,caster,MatrixIdentity()); }
        DrawShadowBatch(depth,lightVP,landscapeBatch.count-3*meshes.back().triangleCount);
        EndMode3D();
        EndTextureMode();
        SetShaderValueMatrix(land,GetShaderLocation(land,"lightVP"),lightVP);
        // 静态阴影只读回一次，不在移动时同步读取显存。
        sunDepth=LoadImageFromTexture(shadow.texture);
        progress(95);
        // 大范围山体投影单独烘一次，保留近景岩石阴影的分辨率。
        Camera3D ridgeLight{focus+sun*1640,focus,{0,1,0},2450,CAMERA_ORTHOGRAPHIC};
        rlSetClipPlanes(1,3300);
        BeginTextureMode(peaks);
        ClearBackground(WHITE);
        BeginMode3D(ridgeLight);
        Matrix ridgeVP=MatrixMultiply(rlGetMatrixModelview(),rlGetMatrixProjection());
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
        progress(100);
    };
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
    ApplySettings(land,display,true);
    // showLoading("雪境之巅",100);
    Camera3D camera={{},{},{0,1,0},67,CAMERA_PERSPECTIVE};
    // 起点与光照在 startClimb 中按所选山脉初始化。
    // float x=Trail(startZ),z=startZ,y=Height(x,z)+eyeHeight;
    // float daylight=SunlightAt(x,z,sunDepth,lightVP),adapted=daylight;
    float x=0,z=startZ,y=eyeHeight,daylight=1,adapted=1;
    Vector2 floraTrail{};
    float yaw=.05f,pitch=.19f,time=0,stride=0,cycle=0;
    Vector3 climate=climates[0];
    int manual=-1;
    bool hud=true,locked=true;
    float restFade=0;
    int choice=mountain;
    auto startClimb=[&]()
    {
        // if (mountain!=choice)
        if (meshes.empty() || mountain!=choice)
        {
            mountain=choice;
            bool first=!land.id;
            if (first && !loadSceneResources()) { quitDemo=true; return; }
            buildMountain(routes[mountain].name,first?20:0,100);
        }
        run=Climb{};
        restFade=0;
        /* 原单件扣款改为两件合并结算，避免重复扣款。
        if (coins<guidePrice) { pack[4]=0; }
        if (pack[4])
        {
            coins-=guidePrice;
            if (SaveProgress()) { run.items[4]=1; }
            else { coins+=guidePrice; pack[4]=0; NotifyClimb("扣款失败，未携带引导仪"); }
        }
        */
        /* 基地交易已结清，出发与重试不再收费。
        int cost=GearCost();
        if (cost>coins) { pack[4]=pack[5]=0; cost=0; }
        if (cost>0)
        {
            coins-=cost;
            if (!SaveProgress())
            {
                coins+=cost;
                pack[4]=pack[5]=0;
                NotifyClimb("扣款失败，未携带付费装备");
            }
        }
        */
        run.items[4]=pack[4];
        run.items[5]=pack[5];
        if (run.items[5]) { run.battery=float(lampSeconds); }
        for (int i=0;i<4;i++)
        {
            run.items[i]=pack[i];
            run.equipped[i]=pack[i]>0;
        }
        run.coatOn=run.equipped[3];
        z=startZ; x=Trail(z); y=Height(x,z)+eyeHeight;
        floraTrail={x,z};
        ResetWildlife(time);
        yaw=atan2f(Trail(z-8)-x,8); pitch=.06f;
        // 旧版每局强制自动天气，现使用出发前的选择，重试也保持一致。
        // stride=cycle=0; manual=-1; climate=climates[0];
        stride=cycle=0; manual=departureWeather;
        climate=climates[manual<0?0:manual];
        daylight=adapted=SunlightAt(x,z,sunDepth,lightVP);
        hud=locked=true;
        // 淡入时先绘制实景，结束后才接受移动输入并开始计算体力。
        screen=entrance.id?Entering:Climbing;
        guide=false;
        // NotifyClimb("穿过木门，沿方向针前往橙色峰旗");
        if (!run.notice) { NotifyClimb(marks[mountain].empty()?"F 标记落脚点，避开陡崖":"按 G 查看本山标记并传送"); }
        DisableCursor();
    };
    auto resume=[&]()
    {
        screen=Climbing;
        locked=true;
        DisableCursor();
    };
    auto applyChanges=[&]()
    {
        // 帧结束后切换窗口，避免同一帧内鼠标坐标与绘制尺寸不一致。
        if (applyPending)
        {
            bool resize=settings.fullscreen!=draft.fullscreen || settings.resolution!=draft.resolution;
            if (resize || settings.render!=draft.render || settings.autoRender!=draft.autoRender)
            {
                resolutionFactor=1;
                gpuMs=0;
                lastScaleTime=GetTime();
            }
            settings=draft;
            if (!settings.groundGuide || settings.transparency==100) { run.guiding=false; }
            ApplySettings(land,display,resize);
            settingsNote=SaveSettings()?"已应用并保存":"已应用，无法保存，请检查目录写入权限。";
            applyPending=false;
        }
    };
    // 仅模拟启动进度，不连接服务器。持续刷新窗口，允许关闭。
    double boot=GetTime();
    while (!WindowShouldClose())
    {
        int percent=std::min(100,int((GetTime()-boot)*100));
        showLoading("雪境之巅",percent,true);
        if (percent==100) { break; }
    }
    while (!WindowShouldClose() && !quitDemo)
    {
        if (!settingsOpen && IsKeyPressed(KEY_F11))
        {
            settings.fullscreen=!settings.fullscreen;
            ApplySettings(land,display,true);
            SaveSettings();
        }
        // 准备阶段提前结束本帧，不执行任何相机、天气、阴影或场景后处理。
        if (screen==Menu)
        {
            UpdateRenderPanel(true);
            BeginSceneStats(true);
            BeginDrawing();
            ClearBackground({15,32,50,255});
            DrawRectangleGradientV(0,0,GetScreenWidth(),GetScreenHeight(),{25,48,73,255},{67,97,117,255});
            LayoutUI();
            bool start=false;
            if (settingsOpen) { DrawSettings(); }
            else { start=DrawMenu(choice); }
            DrawRenderPanel(GetScreenWidth(),GetScreenHeight(),0,0,0,0);
            EndDrawing();
            EndFrameStats();
            applyChanges();
            if (start) { startClimb(); }
            continue;
        }
        // 防止切出窗口、误按重开或返回键时直接损失进度。
        if (screen==Climbing && (!IsWindowFocused() || IsKeyPressed(KEY_ESCAPE) ||
            IsKeyPressed(KEY_M) || IsKeyPressed(KEY_R)))
        {
            screen=Paused;
            EnableCursor();
        }
        else if (screen==Paused && !guide && !settingsOpen && IsKeyPressed(KEY_ESCAPE)) { resume(); }
        else if (screen==Climbing && !run.falling && IsKeyPressed(KEY_G))
        {
            screen=Markers;
            markPage=0;
            EnableCursor();
        }
        else if (screen==Markers && IsKeyPressed(KEY_G)) { resume(); }
        else if (screen==Climbing && !run.falling && IsKeyPressed(KEY_E))
        {
            screen=Backpack;
            bagItem=-1;
            bagBinding=false;
            bagNote="";
            EnableCursor();
        }
        else if (screen==Backpack && IsKeyPressed(KEY_E) && !bagBinding && IsWindowFocused())
        {
            screen=Climbing;
            if (locked) { DisableCursor(); }
        }
        float dt=fminf(GetFrameTime(),.05f);
        if (screen==Paused || screen==Backpack || screen==Markers || screen==Result) { dt=0; }
        time+=dt;
        // if (screen==Climbing && IsKeyPressed(KEY_M)) { screen=Menu; EnableCursor(); }
        if (screen==Climbing && !run.falling && IsKeyPressed(settings.keys[5])) { run.resting=!run.resting; }
        if (screen==Climbing && !run.falling && IsKeyPressed(KEY_F))
        {
            auto& list=marks[mountain];
            bool duplicate=false;
            for (Marker p:list)
            {
                if (hypotf(x-p.x,z-p.z)<.1f) { duplicate=true; break; }
            }
            if (duplicate) { NotifyClimb("此处已有标记"); }
            else
            {
                list.push_back({x,z,yaw});
                NotifyClimb(SaveProgress()?"已标记，按 G 查看":"标记仅本次有效");
            }
        }
        if (screen==Climbing && IsKeyPressed(KEY_V))
        {
            if (!run.items[4]) { NotifyClimb("未携带引导仪"); }
            else if (!settings.groundGuide || settings.transparency==100) { NotifyClimb("请在设置中开启地面引导并降低透明度"); }
            else if (run.resting) { NotifyClimb("继续攀登后可操作引导仪"); }
            else
            {
                run.guiding=!run.guiding;
                NotifyClimb(run.guiding?"仅指示峰顶方位，注意陡崖":"引导仪已关闭");
            }
        }
        if (screen==Climbing && IsKeyPressed(KEY_TAB))
        {
            locked=!locked;
            if (locked) { DisableCursor(); } else { EnableCursor(); }
        }
        if (screen==Climbing && IsKeyPressed(KEY_H)) { hud=!hud; }
        /* 天气改在配装页选择，数字键留给快捷物资。
        if (screen==Climbing && IsKeyPressed(KEY_ZERO)) { manual=-1; cycle=0; }
        for (int i=0;screen==Climbing && i<4;i++)
        {
            if (IsKeyPressed(KEY_ONE+i)) { manual=i; }
        }
        */
        /* 直接重开改到暂停面板，保留重置逻辑。
        if (screen==Climbing && IsKeyPressed(KEY_R))
        {
            // 原来仅重置坐标，现同时重置本局体力、体温和物资。
            // z=startZ; x=Trail(z); y=Height(x,z)+eyeHeight; yaw=.05f; pitch=.19f;
            startClimb();
        }
        */
        cycle+=dt;
        const int order[]={0,1,2,3,1};
        int mode=manual>=0?manual:order[int(cycle/26)%5];
        // float altitude=screen==Menu?.77f:AltitudeFraction(z);
        float altitude=screen==Menu?.77f:AltitudeAt(x,z);
        float snowline=profiles[mountain].snow;
        float snowAmount=Smooth(snowline-.15f,snowline+.12f,altitude);
        Vector3 targetClimate=climates[mode];
        if (manual<0)
        {
            // 天气周期保留短时变化，海拔决定基础风力、低云和降雪。
            float summit=Smooth(snowline-.09f,1,altitude);
            float woodsFog=mountain==0?.061f:.009f;
            targetClimate.x=Clamp(.08f+.31f*climates[mode].x+.57f*summit,0,1);
            targetClimate.y=(1-snowAmount)*(woodsFog+.045f*climates[mode].y)
                +snowAmount*(.045f+.17f*climates[mode].y+.35f*summit);
            targetClimate.z=.036f+.19f*altitude+.13f*climates[mode].z+.61f*summit;
        }
        else { snowAmount=1; } // 手动天气仍供任意海拔预览。
        climate=Vector3Lerp(climate,targetClimate,1-expf(-dt*(manual<0?.29f:1.25f)));
        float gust=.86f+.1f*sinf(time*1.54f)+.04f*sinf(time*3.81f);
        float wind=climate.z*gust;
        Vector4 weather{time,climate.x,climate.y,wind*snowAmount};
        // 日照与天气独立。日出和日落各持续约两小时游戏时间。
        float phase=((screen==Menu?12.f:GameHour())-6.f)*PI/12.f;
        float daylightFactor=Smooth(-.24f,.28f,sinf(phase));
        Vector3 skySun=sun*sinf(phase)+Vector3{-.43f,0,.62f}*(cosf(phase)/hypotf(.43f,.62f));
        SetShaderValue(sky,GetShaderLocation(sky,"sun"),&skySun,SHADER_UNIFORM_VEC3);
        Vector3 flat{sinf(yaw),0,-cosf(yaw)};
        float moved=0;
        if (screen==Climbing && locked && IsWindowFocused())
        {
            Vector2 mouse=GetMouseDelta();
            float sensitivity=.002f*settings.sensitivity*.01f;
            yaw+=mouse.x*sensitivity;
            pitch=Clamp(pitch-mouse.y*sensitivity*(settings.invert?-1:1),-1.42f,1.42f);
            flat={sinf(yaw),0,-cosf(yaw)};
        }
        if (screen==Climbing)
        {
            // 直接采用画面中的风力、降雪和雾量，手动天气与自动天气规则一致。
            PrepareClimb(x,z,dt,flat,altitude,wind,weather.w,climate,1-daylightFactor);
        }
        if (screen==Climbing && (run.falling || (locked && IsWindowFocused())))
        {
            const int* k=settings.keys;
            Vector3 delta=flat*float(IsKeyDown(k[0])-IsKeyDown(k[1]))+
                Vector3{-flat.z,0,flat.x}*float(IsKeyDown(k[3])-IsKeyDown(k[2]));
            // 旧风速减成已计入综合步速，不再重复计算。
            // delta=Vector3Normalize(delta)*((IsKeyDown(KEY_LEFT_SHIFT)?4.2f:2.18f)*dt*(1-.27f*wind));
            delta=Vector3Normalize(delta)*((IsKeyDown(k[4])?4.2f:2.18f)*dt*run.pace);
            if (run.resting) { delta={}; }
            // 连续陡降时沿下坡方向滑落，缓坡或实体可截停短距离滑动。
            float h=Height(x,z);
            if (run.falling)
            {
                float speed=fminf(8.f,3.f+run.drop);
                delta={run.slide.x*speed*dt,0,run.slide.y*speed*dt};
            }
            float px=x,pz=z;
            // 只限制实际陡壁的上攀，沿岩壁横移仍可绕行；下坡交给滑坠逻辑。
            // if (CanWalk(x+delta.x,z)) { x+=delta.x; }
            // if (CanWalk(x,z+delta.z)) { z+=delta.z; }
            constexpr float maxRise=1.65f;
            if (delta.x!=0 && CanWalk(x+delta.x,z) && Height(x+delta.x,z)-h<=fabsf(delta.x)*maxRise)
            {
                x+=delta.x;
            }
            if (delta.z!=0 && CanWalk(x,z+delta.z) && Height(x,z+delta.z)-Height(x,z)<=fabsf(delta.z)*maxRise)
            {
                z+=delta.z;
            }
            moved=hypotf(x-px,z-pz);
            float descent=h-Height(x,z);
            if (dt>0 && moved>.00001f && descent>moved*(run.falling?.85f:1.65f))
            {
                run.falling=true;
                run.drop+=descent;
                run.slide=Vector2Normalize({Height(x-.25f,z)-Height(x+.25f,z),
                    Height(x,z-.25f)-Height(x,z+.25f)});
            }
            else if (dt>0) { run.falling=false; run.drop=0; }
        }
        if (screen==Climbing) { UpdateClimb(x,z,moved,dt); }
        float old=stride;
        stride+=moved*3.85f;
        if (int(old/PI)!=int(stride/PI))
        {
            footstep++;
            bool wading=InWater(x,z) && Height(x,z)<WaterAt(z).level;
            if (wading) { splash.store(true); }
            // 只在落脚时判断是否擦过植被，避免在空地和积雪上发出草叶声。
            if (!wading && settings.grass && altitude<profiles[mountain].snow)
            {
                Vector3 foot{x,y-eyeHeight,z};
                for (const Vector3& root:plantRoots)
                {
                    if (Vector3DistanceSqr(root,foot)<1.3f)
                    {
                        WildlifeSound(0,0);
                        break;
                    }
                }
            }
        }
        float move=Clamp(moved/fmaxf(.001f,dt*2),0,1);
        walking.store(move);
        windLevel.store(screen==Paused?.035f:.115f+.68f*wind+.08f*climate.x);
        auto brook=WaterAt(z);
        float bankDistance=fabsf(x-brook.x)-brook.width;
        brookGain.store(brook.width>0 && startZ-z>=18 && startZ-z<=springDistance[mountain] && screen==Climbing?
            (1-Smooth(0,10,bankDistance))*(1-.65f*brook.marsh):0);
        y=Lerp(y,Height(x,z)+eyeHeight,1-expf(-dt*14));
        camera.fovy=float(settings.fov);
        camera.position={x,y+.025f*sinf(stride*2)*move*settings.bob*.01f,z};
        camera.target=camera.position+flat*cosf(pitch)+Vector3{0,sinf(pitch),0};
        /* 纯二维菜单不再使用原来的远山演示相机。
        if (screen==Menu)
        {
            camera.position={-20,47*Stretch(),WorldZ(-48)};
            camera.target={-180+18*sinf(time*.07f),93*Stretch(),WorldZ(-48)-230};
        }
        */
        // 仅由暗转亮时短暂提亮。入阴影后逐渐适应，减少连续穿过碎影时的反复触发。
        daylight=Lerp(daylight,SunlightAt(x,z,sunDepth,lightVP),1-expf(-dt*10.f));
        adapted=Lerp(adapted,daylight,1-expf(-dt*(daylight>adapted?1.35f:.75f)));
        float eyeBoost=.065f*Smooth(.12f,.76f,daylight-adapted)*(1-climate.x)*daylightFactor;
        SetShaderValue(land,exposureLoc,&eyeBoost,SHADER_UNIFORM_FLOAT);
        for (Shader s:{sky,land})
        {
            SetShaderValue(s,GetShaderLocation(s,"weather"),&weather,SHADER_UNIFORM_VEC4);
            SetShaderValue(s,GetShaderLocation(s,"daylightFactor"),&daylightFactor,SHADER_UNIFORM_FLOAT);
        }
        SetShaderValue(land,GetShaderLocation(land,"eye"),&camera.position,SHADER_UNIFORM_VEC3);
        // 短暂保留上一段脚步压过的草，传送时直接重置，避免隔空拨草。
        Vector2 feet{x,z};
        if (Vector2DistanceSqr(feet,floraTrail)>9) { floraTrail=feet; }
        floraTrail=Vector2Lerp(floraTrail,feet,1-expf(-dt*5));
        Vector4 floraMotion{x,z,time,wind};
        SetShaderValue(land,GetShaderLocation(land,"floraMotion"),&floraMotion,SHADER_UNIFORM_VEC4);
        SetShaderValue(land,GetShaderLocation(land,"floraTrail"),&floraTrail,SHADER_UNIFORM_VEC2);
        // 直接使用含俯仰的镜头方向，零向量表示关灯。
        Vector3 beam{};
        if (run.lampOn && screen!=Menu && screen!=Result)
        {
            beam=Vector3Normalize(camera.target-camera.position);
        }
        SetShaderValue(land,GetShaderLocation(land,"lampDirection"),&beam,SHADER_UNIFORM_VEC3);
        // 位置跟随镜头的水平朝向，箭头方向与罗盘共用山路目标。
        Vector4 groundArrow{};
        // 箭头和文字共用开关，休息时临时隐藏，保留玩家设置。
        // 只有携带并主动开启引导仪时才投射箭头。
        // bool showGroundGuide=screen==Climbing && !run.resting && settings.groundGuide && settings.transparency<100;
        bool showGroundGuide=screen==Climbing && run.items[4] && run.guiding && !run.resting &&
            !run.falling && settings.groundGuide && settings.transparency<100;
        if (showGroundGuide)
        {
            Vector2 route=RouteDirection(x,z);
            groundArrow={x+flat.x*4.3f,z+flat.z*4.3f,route.x,route.y};
        }
        SetShaderValue(land,GetShaderLocation(land,"groundArrow"),&groundArrow,SHADER_UNIFORM_VEC4);
        // 场景与菜单分开绘制，降低渲染比例不影响界面清晰度。
        int sw=std::max(1,GetScreenWidth()),sh=std::max(1,GetScreenHeight());
        float scale=settings.render*.01f;
        if (settings.fullscreen) { scale*=fminf(1,float(widths[settings.resolution])/sw); }
        int rw=std::max(1,int(roundf(sw*scale))),rh=std::max(1,int(roundf(sh*scale)));
        // 原生尺寸、不需要后处理时直接绘制，省去一次全屏拷贝。
        bool useScene=settings.aa || settings.brightness!=100 || rw!=sw || rh!=sh || resolutionFactor<1;
        if (useScene && (scene.texture.width!=rw || scene.texture.height!=rh))
        {
            if (scene.id) { UnloadRenderTexture(scene); }
            scene=LoadRenderTexture(rw,rh);
            if (IsRenderTextureValid(scene)) { SetTextureFilter(scene.texture,TEXTURE_FILTER_BILINEAR); }
        }
        useScene=useScene && IsRenderTextureValid(scene);
        UpdateRenderPanel((screen!=Climbing && screen!=Entering) || !locked);
        BeginDrawing();
        BeginRenderTimer(screen==Climbing && IsWindowFocused());
        if (useScene)
        {
            BeginTextureMode(scene);
            // 固定显存大小，仅改变本帧视口，避免调节比例时反复销毁纹理。
            float factor=fmaxf(resolutionFactor,50.f/settings.render);
            rw=std::max(1,int(roundf(rw*factor)));
            rh=std::max(1,int(roundf(rh*factor)));
            rlViewport(0,0,rw,rh);
        }
        ClearBackground({181,202,220,255});
        BeginSceneStats();
        BeginMode3D(camera);
        // DrawSky(sky,meshes[0].vaoId); // 不透明物体之后绘制，跳过山体遮住的天空。
        Matrix vp=MatrixMultiply(rlGetMatrixModelview(),rlGetMatrixProjection());
        UpdateFrustum(vp);
        // 此处只裁剪主相机；加载时的两张阴影图仍使用完整场景。
        rlEnableShader(land.id);
        rlSetUniformMatrix(land.locs[SHADER_LOC_MATRIX_MVP],vp);
        for (int slot=0;slot<7;slot++)
        {
            rlActiveTextureSlot(slot);
            rlEnableTexture(surface.maps[slot].texture.id);
            rlSetUniform(land.locs[SHADER_LOC_MAP_DIFFUSE+slot],&slot,SHADER_UNIFORM_INT,1);
        }
        // int kindLoc=GetShaderLocation(land,"kind");
        // Scene 统计全部已加载网格，Submit 只统计实际绘制的几何。
        int triangles=1,vertices=0,meshCount=0;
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
        DrawLandscape(camera.position,meshes,kinds,triangles,vertices,meshCount);
        DrawMeadow(camera.position,triangles,vertices,meshCount);
        for (int slot=6;slot>=0;slot--)
        {
            rlActiveTextureSlot(slot);
            rlDisableTexture();
        }
        rlDisableShader();
        DrawSky(sky,landscapeBatch.vao);
        DrawWildlife(camera.position,dt,time,weather,beam,daylightFactor,triangles);
        if (screen!=Menu && run.fuel>0)
        {
            // DrawFire(time);
            Vector3 extent{.6f,1.1f,.6f};
            if (InFrustum({run.fire-extent,run.fire+extent})) { DrawFire(time); }
            // 一个 9 边火盆和九个 7 边火苗，每边对应两个侧面和上下盖。
            triangles+=4*(9+9*7);
        }
        int snowQuads=Snowfall(camera,flake,time,dt,wind,climate.y,snowAmount,daylightFactor,triangles);
        // triangles+=2*snowQuads; // 总面数按筛选前雪粒计，实际提交在 GL 调用中统计。
        EndMode3D();
        EndSceneStats();
        if (useScene)
        {
            EndTextureMode();
            Vector2 viewSize{float(rw),float(rh)};
            SetShaderValue(display,GetShaderLocation(display,"viewSize"),&viewSize,SHADER_UNIFORM_VEC2);
            BeginShaderMode(display);
            DrawTexturePro(scene.texture,{0,0,float(rw),-float(rh)},{0,0,float(sw),float(sh)},{0,0},0,WHITE);
            EndShaderMode();
        }
        EndRenderTimer();
        LayoutUI();
        // 原遮罩直接切换，改为从当前进度淡入淡出，快速切换也不会跳变。
        // if (screen==Climbing && run.resting) { DrawRectangle(0,0,sw,sh,{96,96,96,45}); }
        if (screen==Climbing)
        {
            restFade=Clamp(restFade+(run.resting?dt:-dt)/.35f,0.f,1.f);
            if (restFade>0)
            {
                unsigned char alpha=(unsigned char)roundf(45.f*Smooth(0,1,restFade));
                DrawRectangle(0,0,sw,sh,{96,96,96,alpha});
            }
        }
        if (showGroundGuide && scaleUI>0)
        {
            // 从箭头中心沿镜头水平朝向取地面锚点，路线转向时文字不会绕着箭头转。
            float tx=groundArrow.x+flat.x*1.75f,tz=groundArrow.y+flat.z*1.75f;
            Vector3 anchor{tx,Height(tx,tz)+.07f,tz};
            if (Vector3DotProduct(anchor-camera.position,camera.target-camera.position)>.1f)
            {
                Vector2 p=GetWorldToScreenEx(anchor,camera,sw,sh);
                float px=(p.x-ox)/scaleUI,py=(p.y-oy)/scaleUI-22;
                // 文字随箭头淡出，保留阴影以便在雪地辨认。
                float alpha=fminf(.9f,(100-settings.transparency)*.035f);
                Color color={(unsigned char)settings.red,(unsigned char)settings.green,(unsigned char)settings.blue,255};
                CenterText(px+1,py+1,"峰顶方位",18,Fade(ink,alpha));
                CenterText(px,py,"峰顶方位",18,Fade(color,alpha));
            }
        }
        int action=0;
        if (settingsOpen) { DrawSettings(); }
        // else if (screen==Menu) { action=DrawMenu(choice)?1:0; } // 已由独立二维界面处理。
        else if (screen==Markers)
        {
            int index=DrawMarkers(x,z);
            if (index==-2) { action=3; }
            if (index>=0)
            {
                Marker p=marks[mountain][index];
                float cost=TravelCost(x,z,p);
                if (run.energy>cost && CanWalk(p.x,p.z))
                {
                    // 仅转移位置和朝向，不补给、不重置天气或本局计时。
                    run.energy-=cost;
                    run.teleported=true;
                    run.resting=false;
                    restFade=0;
                    x=p.x; z=p.z; yaw=p.yaw; pitch=.06f;
                    y=Height(x,z)+eyeHeight;
                    daylight=adapted=SunlightAt(x,z,sunDepth,lightVP);
                    NotifyClimb("已抵达标记位置");
                }
                else { NotifyClimb("无法抵达此处"); }
                action=3;
            }
        }
        else if (screen==Backpack) { if (DrawBackpack()) { action=4; } }
        else if (screen==Paused) { action=DrawPause(); }
        else if (screen==Result) { action=DrawResult(); }
        // 地面箭头独立绘制，H 键只控制界面。
        else if (screen==Climbing || screen==Entering)
        {
            const char* weatherNames[]={"晴天","阴天","大雾","暴风雪"};
            const char* skyName=weatherNames[mode];
            int weatherIcon=SunIcon+mode;
            if (manual<0)
            {
                skyName=snowAmount>.1f?(wind>.53f?"暴风雪":"飘雪"):
                    (climate.y>.052f?"薄雾":climate.x>.3f?"阴天":"晴天");
                weatherIcon=snowAmount>.1f?SnowIcon:
                    (climate.y>.052f?FogIcon:climate.x>.3f?CloudIcon:SunIcon);
            }
            // 天气信息已合并至右上角图标面板。
            // Box(25,210,333,43,ink);
            // Label(42,220,TextFormat("%s  /  %s    气温 %.1f C",skyName,manual<0?"自动天气":"固定天气",run.air),19);
            DrawClimbHUD(z,x,flat,weatherIcon,skyName,manual<0,locked,hud);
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
        // 原左上角帧率移至最后一层绘制，保证所有游戏弹窗下都可查看。
        // if (settings.showFPS && (screen!=Climbing || hud)) { DrawFPS(10,2); }
        if (screen==Entering)
        {
            drawEntrance(Smooth(0,1,fadeRemaining/.8f));
            fadeRemaining=fmaxf(0,fadeRemaining-dt);
        }
        DrawRenderPanel(useScene?rw:sw,useScene?rh:sh,triangles,vertices,meshCount,snowQuads);
        EndDrawing();
        EndFrameStats();
        if (screen==Entering && fadeRemaining<=0)
        {
            UnloadRenderTexture(entrance);
            entrance={};
            screen=Climbing;
        }
        applyChanges();
        if (action==1) { startClimb(); }
        // 商店已购买的装备保留在背包中。
        // if (action==2) { screen=Menu; guide=false; manual=-1; pack[4]=pack[5]=0; EnableCursor(); }
        if (action==2)
        {
            screen=Menu; guide=false; manual=-1; EnableCursor();
            walking.store(0); windLevel.store(0);
            releaseScene();
        }
        if (action==3) { resume(); }
        if (action==4)
        {
            screen=Climbing;
            if (locked) { DisableCursor(); }
        }
    }
    releaseScene();
    UnloadFont(uiFont);
    if (IsAudioStreamValid(sound)) { UnloadAudioStream(sound); }
    if (IsAudioDeviceReady()) { CloseAudioDevice(); }
    CloseWindow();
    return 0;
}
