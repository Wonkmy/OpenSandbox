#include "Ui.h"
#include "Sea.h"
#include "raymath.h"
#include <algorithm>

struct IslandLab
{
    float yaw=.48f, pitch=.48f, distance=27, size=1, level=0, rate=1;
    int seed=42;
    bool paused=false, showShip=true, owned=true;
    Model land{};
    Texture2D texture{};
    Vector3 trees[7]{};
    float peak=0;

    void Clear()
    {
        if (land.meshCount) { UnloadModel(land); }
        if (texture.id) { UnloadTexture(texture); }
    }

    void Generate(Shader shader)
    {
        Clear();
        // 径向衰减生成浅滩边缘，使用同一高度图安放棕榈和塔楼。
        const int n=129;
        Image noise=GenImagePerlinNoise(n,n,seed,seed*3,4);
        Image map=GenImageColor(n,n,BLACK), colors=GenImageColor(n,n,WHITE);
        for (int z=0;z<n;++z)
        {
            for (int x=0;x<n;++x)
            {
                float u=(x-64)/64.f,v=(z-64)/64.f;
                float a=GetImageColor(noise,x,z).r/255.f;
                float t=Clamp(1.02f-sqrtf(u*u+v*v)*1.12f+(a-.5f)*.48f,0,.84f);
                auto g=(unsigned char)(t*255);
                ImageDrawPixel(&map,x,z,{g,g,g,255});
                Color tint=t<.42f ? Color{239,210,153,255} : Color{111,178,72,255};
                if (t>.68f) { tint={87,148,72,255}; }
                ImageDrawPixel(&colors,x,z,ColorBrightness(tint,(a-.5f)*.24f));
            }
        }
        land=LoadModelFromMesh(GenMeshHeightmap(map,{22,5,22}));
        texture=LoadTextureFromImage(colors);
        SetTextureFilter(texture,TEXTURE_FILTER_BILINEAR);
        land.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture=texture;
        land.materials[0].shader=shader;
        auto altitude=[&](int x,int z){ return GetImageColor(map,x,z).r*(5.f/255)-1.65f; };
        peak=altitude(64,64);
        for (int i=0;i<7;++i)
        {
            float a=i*2*PI/7;
            int x=int(cosf(a)*26),z=int(sinf(a)*26);
            trees[i]={x*11.f/64,altitude(64+x,64+z),z*11.f/64};
        }
        UnloadImage(map);
        UnloadImage(colors);
        UnloadImage(noise);
    }
};

int main()
{
    SetConfigFlags(FLAG_WINDOW_RESIZABLE|FLAG_VSYNC_HINT);
    InitWindow(1280,800,"Island + Water");
    SetWindowMinSize(960,600);
    InitUi();
    ChangeDirectory(GetApplicationDirectory());
    Sea sea;
    IslandLab lab;
    bool loaded=sea.Load();
    if (loaded) { lab.Generate(sea.material); }
    float time=0;
    bool panel=true;
    int page=0;
    while (!WindowShouldClose())
    {
        if (IsKeyPressed(KEY_TAB)) { panel=!panel; }
        if (IsKeyPressed(KEY_SPACE)) { lab.paused=!lab.paused; }
        if (!lab.paused) { time+=GetFrameTime()*lab.rate; }
        if (!panel || GetMouseX()>350)
        {
            if (IsMouseButtonDown(MOUSE_BUTTON_RIGHT))
            {
                lab.yaw-=GetMouseDelta().x*.006f;
                lab.pitch=std::clamp(lab.pitch+GetMouseDelta().y*.006f,.11f,1.5f);
            }
            lab.distance=std::clamp(lab.distance-GetMouseWheelMove()*1.5f,12.f,62.f);
        }
        Vector3 target{0,1,0};
        Vector3 dir{sinf(lab.yaw)*cosf(lab.pitch),sinf(lab.pitch),cosf(lab.yaw)*cosf(lab.pitch)};
        Camera3D camera{target+dir*lab.distance,target,{0,1,0},48,CAMERA_PERSPECTIVE};
        BeginDrawing();
        ClearBackground({9,27,40,255});
        if (!loaded)
        {
            TextAt(40,40,"资源加载失败，请检查 Sea 目录及控制台日志。");
            EndDrawing();
            continue;
        }
        sea.Begin(camera,time);
        Vector3 origin{0,-lab.level,0};
        DrawModel(lab.land,origin+Vector3{-11,-1.65f,-11}*lab.size,lab.size,WHITE);
        Vector3 top=origin+Vector3{0,lab.peak-.15f,0}*lab.size;
        DrawModel(sea.models[Sea::Tower],top,.72f,WHITE);
        DrawModel(sea.models[lab.owned ? Sea::Flag : Sea::BlackFlag],top+Vector3{1.4f,0,0},1,WHITE);
        for (auto tree:lab.trees) { DrawModel(sea.models[Sea::Palm],origin+tree*lab.size,.8f,WHITE); }
        auto& c=sea.config;
        float a=time*.18f,r=9*lab.size+2;
        Vector2 p{r*sinf(a),r*cosf(a)}, f{cosf(a),-sinf(a)}, right{-f.y,f.x};
        if (lab.showShip)
        {
            float pitch=(WaveHeight(p+f*1.45f,time,c)-WaveHeight(p-f*1.45f,time,c))/2.9f;
            float roll=(WaveHeight(p+right*.8f,time,c)-WaveHeight(p-right*.8f,time,c))/1.6f;
            sea.ShipAt({p.x,WaveHeight(p,time,c),p.y},PI/2-a,pitch,roll,true);
        }
        sea.End(time,{p.x,p.y,f.x,f.y},lab.showShip ? r*.18f : 0);
        if (panel)
        {
            Panel({16,16,334,548});
            TextAt(34,34,"海岛与水面   /   ISLAND",GOLD,22);
            GuiComboBox({34,76,290,32},"风浪与海岛;水体光学;天空与光照",&page);
            if (page==0)
            {
                Slider(128,"振幅",c.amplitude,0,1.6f);
                Slider(164,"波长",c.wavelength,2,18);
                Slider(200,"风向",c.angle,-PI,PI);
                Slider(236,"陡度",c.steepness,0,1);
                Slider(272,"浪花",c.foam,0,1);
                Slider(308,"岸边泡沫",c.shore,0,2);
                Slider(344,"海平面",lab.level,-1,2);
                Slider(380,"岛屿大小",lab.size,.5f,1.5f);
            }
            else if (page==1)
            {
                Slider(128,"水深",c.depth,.2f,8);
                Slider(164,"吸收",c.absorption,0,2);
                Slider(200,"折射率",c.ior,1,2);
                Slider(236,"反射",c.reflection,0,2);
                Slider(272,"焦散",c.caustics,0,2);
                Slider(308,"粗糙度",c.roughness,.02f,.6f);
                Slider(344,"细波",c.ripples,0,.4f);
                Slider(380,"浪尖阈值",c.threshold,.05f,1);
            }
            else
            {
                Slider(128,"太阳方位",c.azimuth,-180,180);
                Slider(164,"太阳高度",c.elevation,0,90);
                Slider(200,"环境光",c.ambient,0,3);
                Slider(236,"太阳光",c.sunlight,0,10);
                Slider(272,"云量",c.clouds,0,1);
                Slider(308,"时间倍率",lab.rate,0,3);
                GuiCheckBox({36,348,20,20},"环岛航行",&lab.showShip);
                GuiCheckBox({180,348,20,20},"友方旗帜",&lab.owned);
            }
            if (GuiButton({34,422,140,34},"随机海岛"))
            {
                lab.seed=GetRandomValue(1,9000);
                lab.Generate(sea.material);
            }
            if (GuiButton({184,422,140,34},"恢复默认"))
            {
                lab.Clear();
                lab=IslandLab{};
                c=SeaConfig{};
                time=0;
                lab.Generate(sea.material);
            }
            if (GuiButton({34,466,290,32},lab.paused ? "继续模拟" : "暂停模拟")) { lab.paused=!lab.paused; }
            TextAt(34,520,"右键旋转    滚轮缩放    Tab 隐藏");
        }
        Stats();
        EndDrawing();
    }
    lab.Clear();
    sea.Unload();
    UnloadFont(uiFont);
    CloseWindow();
}
