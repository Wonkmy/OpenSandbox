#include "Ui.h"
#include "Sea.h"
#include "Orbit.h"
#include <algorithm>
#include <vector>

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

// x、z、地形宽度、地形深度。原点预留给停泊的船，岛间留出水道。
static constexpr Vector4 layout[]={
    {0,-23,50,46}, {-27,-7,23,18}, {27,-13,19,26},
    {-13,5,16,13}, {16,4,21,15}, {-23,-43,19,24}, {22,-44,26,17},
    {14,-6,11,9}, {-34,-26,17,15}, {36,3,14,18}, {2,16,19,12}, {1,-52,16,12}
};
static constexpr int islandCount=sizeof(layout)/sizeof(layout[0]);

struct Island
{
    Vector3 center{};
    float width=0,depth=0;
    float shoreRadius=0;
    Model land{};
    Texture2D texture{};
    std::vector<Vector3> trees;
    float peak=0,flagY=0;

    void Clear()
    {
        if (land.meshCount) { UnloadModel(land); }
        if (texture.id) { UnloadTexture(texture); }
    }

    void Generate(Shader shader,int seed,int index)
    {
        Clear();
        trees.clear();
        shoreRadius=0;
        const auto area=layout[index];
        bool mainIsland=index==0;
        // 小岛只在各自海域内扰动，随机重建后也不会填平主航道。
        float dx=mainIsland ? 0.f : 1.5f*sinf(float(seed));
        float dz=mainIsland ? 0.f : 1.5f*cosf(float(seed));
        center={area.x+dx,0,area.y+dz};
        width=area.z;
        depth=area.w;
        float height=mainIsland ? 11.f : 7.f;
        float bottom=height*.36f;
        // 径向衰减生成浅滩边缘，使用同一高度图安放棕榈和塔楼。
        const int n=mainIsland ? 193 : 81;
        int mid=n/2;
        Image noise=GenImagePerlinNoise(n,n,seed,seed*3,mainIsland ? 5.f : 3.f);
        Image map=GenImageColor(n,n,BLACK), colors=GenImageColor(n,n,WHITE);
        for (int z=0;z<n;++z)
        {
            for (int x=0;x<n;++x)
            {
                float u=float(x-mid)/mid,v=float(z-mid)/mid;
                float a=GetImageColor(noise,x,z).r/255.f;
                float radius=sqrtf(u*u+v*v);
                float coast=1.02f-radius*1.12f+(a-.5f)*.54f;
                // 边缘沉入水下，避免出现方形截面；塔楼附近保留平顶。
                float t=Clamp(coast,0,.84f)*Clamp((.93f-radius)/.22f,0,1);
                if (mainIsland && radius<.13f) { t=.84f; }
                auto g=(unsigned char)(t*255);
                // 只统计露出水面的地形，不把高度图的水下边框计入岛屿间距。
                if (t*height>=bottom) { shoreRadius=std::max(shoreRadius,radius); }
                ImageDrawPixel(&map,x,z,{g,g,g,255});
                Color tint=t<.44f ? Color{239,210,153,255} : Color{111,178,72,255};
                if (t>.68f) { tint={87,148,72,255}; }
                ImageDrawPixel(&colors,x,z,ColorBrightness(tint,(a-.5f)*.24f));
            }
        }
        land=LoadModelFromMesh(GenMeshHeightmap(map,{width,height,depth}));
        texture=LoadTextureFromImage(colors);
        SetTextureFilter(texture,TEXTURE_FILTER_BILINEAR);
        land.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture=texture;
        land.materials[0].shader=shader;
        center.y=-bottom;
        auto altitude=[&](int x,int z){ return GetImageColor(map,x,z).r*(height/255)-bottom; };
        peak=altitude(mid,mid);
        flagY=altitude(mid+int(roundf(1.4f*(n-1)/width)),mid);
        // 同一张高度图决定树根高度，避开水面和塔楼。
        int count=mainIsland ? 36 : 9;
        for (int i=0;i<count;++i)
        {
            float angle=2.39996f*i+seed;
            float radius=mid*(.2f+.4f*sqrtf((i+.5f)/count));
            int x=int(cosf(angle)*radius),z=int(sinf(angle)*radius);
            float y=altitude(mid+x,mid+z);
            if (y>.35f) { trees.push_back({x*width/(n-1),y-.08f,z*depth/(n-1)}); }
        }
        UnloadImage(map);
        UnloadImage(colors);
        UnloadImage(noise);
    }
};

struct IslandLab
{
    float yaw=0, pitch=.68f, distance=44, size=1, level=0, rate=1;
    float count=7; // 含主岛，沿用整数滑条
    Vector3 target{-6,1,-9};
    float moveSpeed=12,rockSize=1;
    bool rocks=false,showLand=true;
    int seed=42;
    bool paused=false, showShip=true, owned=true;
    Island islands[islandCount]{};

    void Clear()
    {
        for (auto& island:islands) { island.Clear(); }
    }

    void Generate(Shader shader)
    {
        for (int i=0;i<islandCount;++i) { islands[i].Generate(shader,seed+137*i,i); }
    }

    // 沿两岛连线估计岸线范围，长岛和窄岛占用的空间不同。
    static float Shore(const Island& island,Vector2 direction)
    {
        return .5f*island.shoreRadius*Vector2Length({island.width*direction.x,island.depth*direction.y});
    }

    float IslandScale(int i) const
    {
        const auto& island=islands[i];
        Vector2 center{island.center.x,island.center.z};
        // 船停在原点，预留三格水面。相邻岛屿各自最多使用一半的空隙。
        float limit=(Vector2Length(center)-3.f)/Shore(island,Vector2Normalize(center));
        for (int j=0;j<int(count);++j)
        {
            if (i==j) { continue; }
            const auto& other=islands[j];
            Vector2 delta=Vector2{other.center.x,other.center.z}-center;
            Vector2 dir=Vector2Normalize(delta);
            float radius=Shore(island,dir);
            float gap=Vector2Length(delta)-radius-Shore(other,dir)-1.5f;
            limit=std::min(limit,1.f+gap*.5f/radius);
        }
        // 1 保留原貌，3 表示用满各岛可用的扩张空间，密集区域增长更少。
        float growth=Clamp((limit-1.f)/2.f,0.f,1.f);
        return 1.f+(size-1.f)*growth;
    }

    void DrawLand(Sea& sea,Vector3 origin) const
    {
        // 复用已经生成的岛屿，拖动数量滑条不重新生成地形。
        for (int i=0;i<int(count);++i)
        {
            const auto& island=islands[i];
            float scale=IslandScale(i);
            // 旧版 origin+corner*size 会把岛心一起推远。现在仅缩放岛内局部坐标。
            Vector3 base=origin+Vector3{island.center.x,0,island.center.z};
            Vector3 corner={-island.width*.5f,island.center.y,-island.depth*.5f};
            sea.DrawPart(island.land,base+corner*scale,scale);
            for (auto tree:island.trees) { sea.DrawPart(sea.models[Sea::Palm],base+tree*scale,.8f); }
            if (i==0)
            {
                sea.DrawPart(sea.models[Sea::Tower],base+Vector3{0,island.peak-.15f,0}*scale,.85f);
                sea.DrawPart(sea.models[owned ? Sea::Flag : Sea::BlackFlag],
                             base+Vector3{1.4f,island.flagY,0}*scale,1);
            }
        }
    }
};

int main()
{
    SetConfigFlags(FLAG_WINDOW_RESIZABLE|FLAG_VSYNC_HINT);
    InitWindow(1280,800,"Island + Water");
    SetWindowMinSize(960,600);
    InitUi();
    // 与地形实验一致，默认显示右上角统计面板。
    statsVisible=true;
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
        // 岛心固定后，镜头和海面范围只跟随实际观察距离。
        MoveOrbit(lab.target,lab.yaw,lab.pitch,lab.distance,lab.moveSpeed,over,3,186,true);
        if (IsKeyPressed(KEY_HOME))
        {
            lab.target={-6,1,-9};
            lab.distance=44;
            lab.yaw=0;
            lab.pitch=.68f;
        }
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
        float viewScale=std::max(1.f,lab.distance/62.f);
        // 大群岛拉远镜头时同步扩大海面覆盖，避免远岛被裁掉。
        sea.config.farClip=110*viewScale;
        sea.config.grid=352+2*int(ceilf(16*(viewScale-1)));
        // 网格间距已由 Sea::End 统一计算，海战也使用同一套抗闪烁处理。
        // sea.config.waterStep=std::max(12.f/224.f,2.f*lab.distance/sea.config.grid);
        SetShaderValue(sea.water,GetShaderLocation(sea.water,"viewScale"),&viewScale,SHADER_UNIFORM_FLOAT);
        sea.Begin(camera,time);
        Vector3 origin{0,-lab.level,0};
        if (lab.showLand)
        {
            lab.DrawLand(sea,origin);
        }
        if (lab.rocks)
        {
            for (int i=0;i<5;++i)
            {
                auto r=stones[i];
                float side=lab.showLand ? (r.x<0 ? -5.f : 5.f) : 0;
                sea.DrawPart(rocks[i],origin+Vector3{r.x+side,r.y,r.z},lab.rockSize*r.w);
            }
        }
        auto& c=sea.config;
        // 旧版环岛轨迹停用，船位和航向固定，只采样船身四周的波高。
        // float a=time*.18f,r=9*lab.size+2;
        // Vector2 p{r*sinf(a),r*cosf(a)}, f{cosf(a),-sinf(a)}, right{-f.y,f.x};
        if (lab.showShip)
        {
            constexpr Vector2 p{0,0};
            constexpr float heading=1.05f;
            Vector2 f{sinf(heading),-cosf(heading)},right{-f.y,f.x};
            float pitch=(WaveHeight(p+f*1.45f,time,c)-WaveHeight(p-f*1.45f,time,c))/2.9f;
            float roll=(WaveHeight(p+right*.8f,time,c)-WaveHeight(p-right*.8f,time,c))/1.6f;
            sea.ShipAt({p.x,WaveHeight(p,time,c),p.y},heading,pitch,roll,true);
        }
        // 停泊时没有推进速度，不绘制航行尾浪。
        // sea.End(time,{p.x,p.y,f.x,f.y},lab.showShip ? r*.18f : 0);
        sea.End(time);
        EndSceneStats();
        if (panel)
        {
            Panel({16,16,334,548});
            TextAt(34,34,"海岛与水面   /   ISLAND",GOLD,22);
            GuiComboBox({34,76,290,32},"风浪与海岛;水体光学;天空与光照;细节与礁石;色彩与相机",&page);
            if (page==0)
            {
                Slider(124,"振幅",c.amplitude,0,1.6f);
                Slider(156,"波长",c.wavelength,2,18);
                Slider(188,"风向",c.angle,-PI,PI);
                Slider(220,"陡度",c.steepness,0,1);
                Slider(252,"浪花",c.foam,0,1);
                Slider(284,"岸边泡沫",c.shore,0,2);
                Slider(316,"海平面",lab.level,-1,2);
                Slider(348,"岛屿数量",lab.count,1,float(islandCount),true);
                Slider(380,"群岛大小",lab.size,.75f,3.f);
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
                GuiCheckBox({36,348,20,20},"显示船",&lab.showShip);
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
            if (GuiButton({34,422,140,34},"随机群岛"))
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
