#include "Player.h"
#include "TerrainRenderer.h"
#include "Orbit.h"
#include "rlgl.h"
#include "Ui.h"
#include "raymath.h"
#include <algorithm>
#include <cstring>

static Vector3 Point(glm::vec3 p) { return {p.x,p.y,p.z}; }

// 复用 raylib 单位立方体，只向每个区块的 Mesh 写入外露面。
static Mesh BuildChunk(Terrain& world,int cx,int cz,const Mesh& cube)
{
    constexpr Color palette[]={
        BLANK,{116,181,68,255},{147,96,61,255},{138,144,148,255},{244,213,144,255},
        {237,248,255,255},{37,164,193,255},{123,81,48,255},{55,142,69,255}
    };
    constexpr float light[]={.88f,.72f,1,.48f,.79f,.62f};
    auto& chunk=world.GetChunk(cx,cz);
    std::vector<Vector3> vertices;
    std::vector<Color> colors;
    for (int z=0;z<Terrain::Size;++z)
    {
        for (int x=0;x<Terrain::Size;++x)
        {
            glm::ivec3 cell{cx*Terrain::Size+x,0,cz*Terrain::Size+z};
            for (int y=Terrain::MinY;y<=Terrain::MaxY;++y)
            {
                auto type=chunk.cells[z][x][y-Terrain::MinY];
                if (type==BlockType::Air) { continue; }
                cell.y=y;
                for (int face=0;face<6;++face)
                {
                    const float* n=cube.normals+face*12;
                    glm::ivec3 next=cell+glm::ivec3(n[0],n[1],n[2]);
                    if (next.y<Terrain::MinY) { continue; }
                    // 只有跨区块的面才需要查询邻居。
                    int nx=next.x-cx*Terrain::Size, nz=next.z-cz*Terrain::Size;
                    bool here=nx>=0 && nx<Terrain::Size && nz>=0 && nz<Terrain::Size && next.y<=Terrain::MaxY;
                    auto neighbor=here ? chunk.cells[nz][nx][next.y-Terrain::MinY] : world.GetBlock(next);
                    if (neighbor!=BlockType::Air) { continue; }
                    Color tint=ColorBrightness(palette[int(type)],light[face]-1);
                    for (int i=0;i<6;++i)
                    {
                        const float* v=cube.vertices+3*cube.indices[face*6+i];
                        vertices.push_back({cell.x+v[0],cell.y+v[1],cell.z+v[2]});
                        colors.push_back(tint);
                    }
                }
            }
        }
    }
    chunk.dirty=false;
    Mesh mesh{};
    if (!vertices.empty())
    {
        mesh.vertexCount=int(vertices.size());
        mesh.triangleCount=mesh.vertexCount/3;
        mesh.vertices=(float*)MemAlloc(mesh.vertexCount*sizeof(Vector3));
        mesh.colors=(unsigned char*)MemAlloc(mesh.vertexCount*sizeof(Color));
        mesh.texcoords=(float*)MemAlloc(mesh.vertexCount*2*sizeof(float));
        std::memcpy(mesh.vertices,vertices.data(),mesh.vertexCount*sizeof(Vector3));
        std::memcpy(mesh.colors,colors.data(),mesh.vertexCount*sizeof(Color));
        std::memset(mesh.texcoords,0,mesh.vertexCount*2*sizeof(float));
        UploadMesh(&mesh,false);
    }
    return mesh;
}

int main()
{
    SetConfigFlags(FLAG_WINDOW_RESIZABLE|FLAG_VSYNC_HINT);
    InitWindow(1280,800,"Perlin Terrain");
    SetWindowMinSize(960,600);
    InitUi();
    // 与 main 分支一致，启动时显示右上角的 FPS 和垂直同步开关。
    statsVisible=true;
    ChangeDirectory(GetApplicationDirectory());
    SetExitKey(KEY_NULL);
    Terrain world;
    TerrainRenderer renderer{world};
    const bool accelerated=renderer.Init();
    Player player;
    player.Spawn(world);
    Mesh cube=GenMeshCube(1,1,1);
    Material material=LoadMaterialDefault();
    std::map<std::pair<int,int>,Mesh> meshes;
    float seed=42, height=24, sea=6, scale=31, octaves=4, density=2.4f, range=4;
    int biome=0;
    bool islands=true;
    float yaw=.72f,pitch=.56f,zoom=112,moveSpeed=25,viewRange=90;
    Vector3 focus{};
    bool firstPerson=false;
    int page=0;
    auto toggleView=[&]()
    {
        if (firstPerson)
        {
            focus=Point(player.Eye());
            focus.y=0;
        }
        firstPerson=!firstPerson;
        player.Capture(firstPerson);
    };
    const char* blocks[]={"草地","岩石","泥土","沙地","木材"};
    while (!WindowShouldClose())
    {
        if (IsKeyPressed(KEY_TAB) || IsKeyPressed(KEY_F4)) { toggleView(); }
        if (IsKeyPressed(KEY_ESCAPE))
        {
            if (!firstPerson) { break; }
            player.Capture(!player.Captured());
        }
        if (!IsWindowFocused() && player.Captured()) { player.Capture(false); }
        player.Update(world,GetFrameTime());
        auto eye=player.Eye();
        Camera3D camera{Point(eye),Point(eye+player.Forward()),{0,1,0},72,CAMERA_PERSPECTIVE};
        float farPlane=viewRange;
        if (!firstPerson)
        {
            MoveOrbit(focus,yaw,pitch,zoom,moveSpeed,OverStats() || CheckCollisionPointRec(GetMousePosition(),{16,16,334,562}),8,220);
            auto& settings=world.Settings();
            float y=world.Infinite() ? std::max(0.f,settings.height*.43f-settings.sea) : 0;
            camera.target=focus+Vector3{0,y,0};
            camera.position=camera.target+Vector3{sinf(yaw)*cosf(pitch),sinf(pitch),cosf(yaw)*cosf(pitch)}*zoom;
            int ground=world.GetHeight(int(roundf(camera.position.x)),int(roundf(camera.position.z)));
            camera.position.y=std::max(camera.position.y,std::max(0,ground)+5.f);
            camera.fovy=48;
            farPlane+=Vector3Distance(camera.position,camera.target);
        }
        BeginDrawing();
        ClearBackground({149,207,234,255});
        rlSetClipPlanes(firstPerson ? .04 : .1,farPlane);
        BeginSceneStats();
        BeginMode3D(camera);
        if (accelerated)
        {
            Vector3 selected=player.HasTarget() ? Point(glm::vec3(player.Target())) : Vector3{0,Terrain::MinY-1,0};
            renderer.Draw(cube,camera,farPlane,viewRange,selected);
        }
        else
        {
            // 着色器不可用时保留原逐区块网格路径，俯视以相机焦点为中心。
            Vector3 center=firstPerson ? Point(eye) : focus;
            int cx=int(floorf(center.x/Terrain::Size)),cz=int(floorf(center.z/Terrain::Size));
            bool reset=false;
            world.ConsumeChanges(reset);
            // 只回收远处显存，保留已编辑的方块数据。
            for (auto it=meshes.begin();it!=meshes.end();)
            {
                if (reset || abs(it->first.first-cx)>range || abs(it->first.second-cz)>range)
                {
                    if (it->second.vertexCount) { UnloadMesh(it->second); }
                    it=meshes.erase(it);
                }
                else { ++it; }
            }
            for (int z=cz-int(range);z<=cz+int(range);++z)
            {
                for (int x=cx-int(range);x<=cx+int(range);++x)
                {
                    if (!world.Infinite() && !world.HasChunk(x,z)) { continue; }
                    auto [it,fresh]=meshes.try_emplace({x,z});
                    auto& mesh=it->second;
                    if (fresh || world.GetChunk(x,z).dirty)
                    {
                        if (mesh.vertexCount) { UnloadMesh(mesh); }
                        mesh=BuildChunk(world,x,z,cube);
                    }
                    if (mesh.vertexCount) { DrawMesh(mesh,material,MatrixIdentity()); }
                }
            }
            if (player.HasTarget()) { DrawCubeWires(Point(glm::vec3(player.Target())),1.01f,1.01f,1.01f,BLACK); }
        }
        EndMode3D();
        EndSceneStats();
        if (player.Captured())
        {
            int x=GetScreenWidth()/2,y=GetScreenHeight()/2;
            DrawLine(x-7,y,x+7,y,WHITE);
            DrawLine(x,y-7,x,y+7,WHITE);
            Panel({16,16,440,112});
            TextAt(30,29,"F4 俯视   Esc 面板   WASD 移动   Shift 加速   空格跳");
            TextAt(30,53,"左键拆除    右键放置    T 种树    F 整平    G 起伏");
            TextAt(30,77,TextFormat("1-5 选择方块    %s",blocks[player.Selected()]),GOLD);
            TextAt(30,101,player.Flying() ? "飞行中    长按空格上升    松开悬停    双击退出"
                                         : "行走    双击空格进入飞行",SKYBLUE);
        }
        else
        {
            Panel({16,16,334,562});
            TextAt(34,34,"方块地形   /   PERLIN",GOLD,22);
            GuiComboBox({34,72,290,32},"相机与光照;地形与生态",&page);
            if (page==0)
            {
                Slider(122,"视野距离",viewRange,32,160,true);
                Slider(154,"移动速度",moveSpeed,5,80,true);
                Slider(186,"环境光",renderer.ambient,0,3);
                Slider(218,"阳光",renderer.sunlight,0,10);
                Slider(250,"太阳方位",renderer.azimuth,-180,180,true);
                Slider(282,"太阳高度",renderer.elevation,5,90,true);
                Slider(314,"云量",renderer.clouds,0,1);
                if (GuiButton({34,350,290,32},"重置俯视相机"))
                {
                    focus={}; yaw=.72f; pitch=.56f; zoom=112;
                }
                Vector3 at=firstPerson ? Point(eye) : focus;
                TextAt(34,396,TextFormat("X %.1f   Z %.1f   %s",at.x,at.z,world.Infinite() ? "无限地形" : "有限地图"));
                TextAt(34,420,TextFormat("可见区块 %u / %u    绘制 %u 次",renderer.visibleChunks,
                      unsigned(renderer.chunks.size()),renderer.drawCalls));
                TextAt(34,444,TextFormat("%s   %u 方块   %u MiB",accelerated ? (renderer.mdi ? "MDI" : "实例") : "兼容网格",
                      renderer.blockCount,unsigned(renderer.pages.size())*renderer.pageMiB),GOLD);
            }
            else
            {
                Slider(120,"种子",seed,0,9999,true);
                Slider(152,"地形高度",height,1,48,true);
                Slider(184,"海平面",sea,0,24,true);
                Slider(216,"噪声尺度",scale,4,100);
                Slider(248,"噪声层数",octaves,1,6,true);
                Slider(280,"树木 %",density,0,10);
                if (!accelerated) { Slider(312,"区块半径",range,2,8,true); }
                GuiCheckBox({34,352,20,20},"群岛",&islands);
                GuiComboBox({134,346,190,32},"自然;森林;沙漠;雪原",&biome);
                if (GuiButton({34,390,140,36},"重建地形"))
                {
                    world.CreateEcosystem({int(seed),int(height),int(sea),int(octaves),scale,density*.01f,islands,Biome(biome)});
                    player.Spawn(world);
                    focus={};
                }
                if (GuiButton({184,390,140,36},"平坦世界"))
                {
                    world.CreateTerrain(64,48,0);
                    player.Spawn(world);
                    focus={};
                }
                TextAt(34,440,"重建会清空编辑",GOLD);
            }
            if (GuiButton({34,476,290,34},firstPerson ? "Esc  回到游戏" : "Tab / F4  进入第一人称"))
            {
                if (firstPerson) { player.Capture(true); }
                else { toggleView(); }
            }
            TextAt(34,522,firstPerson ? "F4 俯视    Ctrl+F8 平地 / Ctrl+F9 森林" : "WASD 平移    左键旋转    右键拖动");
            TextAt(34,546,firstPerson ? "重建会清空编辑" : "滚轮缩放    Esc 退出");
        }
        Stats(accelerated ? TextFormat("可见区块 %u / %u    批次 %u\n提交方块 %u    绘制 %u 次\n三角形 %u    索引 %u\n实例缓冲 %u MiB",
            renderer.visibleChunks,unsigned(renderer.chunks.size()),renderer.visibleChunks,renderer.blockCount,renderer.drawCalls,
            renderer.blockCount*12,renderer.blockCount*36,unsigned(renderer.pages.size())*renderer.pageMiB) : "兼容网格");
        EndDrawing();
    }
    for (auto& [key,m]:meshes)
    {
        if (m.vertexCount) { UnloadMesh(m); }
    }
    renderer.Clear();
    if (renderer.shader.id) { UnloadShader(renderer.shader); }
    if (renderer.sky.id) { UnloadShader(renderer.sky); }
    UnloadMesh(cube);
    UnloadMaterial(material);
    UnloadUi();
    CloseWindow();
}
