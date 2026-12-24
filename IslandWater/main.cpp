#include "Ui.h"
#include "Sea.h"
#include "Orbit.h"
#include <algorithm>

// 原流体实验的五块礁石。沿球面法线扰动，直接更新 raylib 生成的网格。
static constexpr Vector4 stones[]={
    {-2.6f,-.14f,1.3f,.88f},{-1.5f,-.1f,1.8f,.43f},{-3.2f,-.12f,.4f,.52f},
    {2.2f,-.09f,-1.2f,.67f},{2.95f,-.13f,-.55f,.36f}
};

static Model MakeRock(float seed,Shader shader,Texture texture)
{
    Mesh m=GenMeshSphere(1,24,48);
    for (int i=0;i<m.vertexCount;++i)
    {
        float* v=m.vertices+3*i;
        float b=asinf(Clamp(v[1],-1,1));
        float bump=1+.065f*sinf(4*atan2f(v[2],v[0])+seed)*cosf(b)*cosf(5*b)+.04f*sinf(7*v[2]+4*v[1]);
        v[0]*=1.12f*bump;
        v[1]*=.86f*bump;
        v[2]*=.9f*bump;
    }
    UpdateMeshBuffer(m,0,m.vertices,m.vertexCount*3*sizeof(float),0);
    Model model=LoadModelFromMesh(m);
    model.materials[0].shader=shader;
    model.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture=texture;
    return model;
}

struct IslandLab
{
    float yaw=.48f, pitch=.48f, distance=27, size=1, level=0, rate=1;
    Vector3 target{0,1,0};
    float moveSpeed=12,rockSize=1;
    bool rocks=false,showLand=true;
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
    Model rocks[5]{};
    Image stone=GenImageColor(1,1,{105,99,87,255});
    Texture stoneTexture=LoadTextureFromImage(stone);
    UnloadImage(stone);
    if (loaded)
    {
        lab.Generate(sea.material);
        for (int i=0;i<5;++i) { rocks[i]=MakeRock(stones[i].x,sea.material,stoneTexture); }
    }
    float time=0;
    bool panel=true;
    int page=0,colorIndex=0;
    while (!WindowShouldClose())
    {
        if (IsKeyPressed(KEY_TAB)) { panel=!panel; }
        if (IsKeyPressed(KEY_SPACE)) { lab.paused=!lab.paused; }
        if (!lab.paused) { time+=std::min(GetFrameTime(),.05f)*lab.rate; }
        bool over=OverStats() || (panel && CheckCollisionPointRec(GetMousePosition(),{16,16,334,548}));
        // 与地形统一为左键旋转、右键拖动；旧版右键旋转由 MoveOrbit 接管。
        MoveOrbit(lab.target,lab.yaw,lab.pitch,lab.distance,lab.moveSpeed,over,3,62,true);
        if (IsKeyPressed(KEY_HOME)) { lab.target={0,1,0}; lab.distance=27; lab.yaw=.48f; lab.pitch=.48f; }
        Vector3 target=lab.target;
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
        BeginSceneStats();
        sea.Begin(camera,time);
        Vector3 origin{0,-lab.level,0};
        if (lab.showLand)
        {
            sea.DrawPart(lab.land,origin+Vector3{-11,-1.65f,-11}*lab.size,lab.size);
            Vector3 top=origin+Vector3{0,lab.peak-.15f,0}*lab.size;
            sea.DrawPart(sea.models[Sea::Tower],top,.72f);
            sea.DrawPart(sea.models[lab.owned ? Sea::Flag : Sea::BlackFlag],top+Vector3{1.4f,0,0},1);
            for (auto tree:lab.trees) { sea.DrawPart(sea.models[Sea::Palm],origin+tree*lab.size,.8f); }
        }
        if (lab.rocks)
        {
            for (int i=0;i<5;++i)
            {
                auto r=stones[i];
                float side=lab.showLand ? (r.x<0 ? -5.f : 5.f)*lab.size : 0;
                sea.DrawPart(rocks[i],origin+Vector3{r.x+side,r.y,r.z},lab.rockSize*r.w);
            }
        }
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
        EndSceneStats();
        if (panel)
        {
            Panel({16,16,334,548});
            TextAt(34,34,"海岛与水面   /   ISLAND",GOLD,22);
            GuiComboBox({34,76,290,32},"风浪与海岛;水体光学;天空与光照;细节与礁石;色彩与相机",&page);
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
                Slider(164,"吸收",c.absorption,0,3);
                Slider(200,"折射率",c.ior,1,2);
                Slider(236,"反射",c.reflection,0,2);
                Slider(272,"焦散",c.caustics,0,2);
                Slider(308,"粗糙度",c.roughness,.02f,.6f);
                Slider(344,"细波",c.ripples,0,.4f);
                Slider(380,"浪尖阈值",c.threshold,.05f,1);
            }
            else if (page==2)
            {
                Slider(128,"太阳方位",c.azimuth,-180,180);
                Slider(164,"太阳高度",c.elevation,0,90);
                Slider(200,"环境光",c.ambient,0,3);
                Slider(236,"太阳光",c.sunlight,0,12);
                Slider(272,"云量",c.clouds,0,1);
                Slider(308,"时间倍率",lab.rate,0,5);
                GuiCheckBox({36,348,20,20},"环岛航行",&lab.showShip);
                GuiCheckBox({180,348,20,20},"友方旗帜",&lab.owned);
            }
            else if (page==3)
            {
                Slider(128,"波面细节",c.detail,0,1);
                Slider(164,"白沫密度",c.foamScale,.3f,3);
                Slider(200,"细波密度",c.scale,.3f,3);
                Slider(236,"礁石大小",lab.rockSize,.5f,1.5f);
                GuiCheckBox({36,280,20,20},"显示礁石",&lab.rocks);
                GuiCheckBox({180,280,20,20},"显示海岛",&lab.showLand);
                GuiCheckBox({36,322,20,20},"水面线框",&c.wire);
                GuiCheckBox({180,322,20,20},"环境背景",&c.background);
                TextAt(34,368,"隐藏海岛可观察礁石接触泡沫");
            }
            else
            {
                GuiComboBox({34,126,290,30},"深水;浅水;天色",&colorIndex);
                Vector3& v=colorIndex==0 ? c.base : (colorIndex==1 ? c.crest : c.sky);
                Color col=ColorFromNormalized({v.x,v.y,v.z,1});
                Color before=col;
                GuiColorPicker({34,172,246,144},nullptr,&col);
                if (col.r!=before.r || col.g!=before.g || col.b!=before.b)
                {
                    v={col.r/255.f,col.g/255.f,col.b/255.f};
                }
                Slider(348,"移动速度",lab.moveSpeed,1,80);
                TextAt(34,384,"Home 重置相机    滚轮缩放");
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
            TextAt(34,520,"WASD 平移   左键旋转   右键拖动");
        }
        Stats(TextFormat("绘制 %u 次    三角形 %u\n顶点 %u    索引 %u\n水面网格 %d x %d\n相机 X %.1f   Z %.1f",
            sea.calls,sea.triangles,sea.vertices,sea.indices,c.grid,c.grid,target.x,target.z));
        EndDrawing();
    }
    lab.Clear();
    for (auto rock:rocks)
    {
        if (rock.meshCount) { UnloadModel(rock); }
    }
    UnloadTexture(stoneTexture);
    sea.Unload();
    UnloadUi();
    CloseWindow();
}
