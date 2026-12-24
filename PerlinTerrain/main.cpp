#include "Player.h"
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
    Terrain world;
    Player player;
    player.Spawn(world);
    Mesh cube=GenMeshCube(1,1,1);
    Material material=LoadMaterialDefault();
    std::map<std::pair<int,int>,Mesh> meshes;
    float seed=42, height=24, sea=6, scale=31, octaves=4, density=2.4f, range=4;
    int biome=0;
    bool islands=true;
    float yaw=.72f,pitch=.56f,zoom=65;
    const char* blocks[]={"草地","岩石","泥土","沙地","木材"};
    while (!WindowShouldClose())
    {
        if (IsKeyPressed(KEY_TAB)) { player.Capture(!player.Captured()); }
        player.Update(world,GetFrameTime());
        auto eye=player.Eye();
        Camera3D camera{Point(eye),Point(eye+player.Forward()),{0,1,0},65,CAMERA_PERSPECTIVE};
        if (!player.Captured())
        {
            if (GetMouseX()>350)
            {
                if (IsMouseButtonDown(MOUSE_BUTTON_RIGHT))
                {
                    yaw-=GetMouseDelta().x*.006f;
                    pitch=std::clamp(pitch+GetMouseDelta().y*.006f,.12f,1.5f);
                }
                zoom=std::clamp(zoom-GetMouseWheelMove()*4,10.f,135.f);
            }
            camera.target=Point(eye);
            camera.position=camera.target+Vector3{sinf(yaw)*cosf(pitch),sinf(pitch),cosf(yaw)*cosf(pitch)}*zoom;
        }
        int cx=int(floorf(eye.x/Terrain::Size)), cz=int(floorf(eye.z/Terrain::Size));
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
        BeginDrawing();
        ClearBackground({149,207,234,255});
        BeginMode3D(camera);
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
        EndMode3D();
        if (player.Captured())
        {
            int x=GetScreenWidth()/2,y=GetScreenHeight()/2;
            DrawLine(x-7,y,x+7,y,WHITE);
            DrawLine(x,y-7,x,y+7,WHITE);
            Panel({16,16,440,86});
            TextAt(30,29,"Tab 返回面板    WASD 移动    Shift 加速    空格跳跃");
            TextAt(30,53,"左键拆除    右键放置    T 种树    F 整平    G 起伏");
            TextAt(30,77,TextFormat("1-5 选择方块    %s",blocks[player.Selected()]),GOLD);
        }
        else
        {
            Panel({16,16,334,500});
            TextAt(34,34,"方块地形   /   PERLIN",GOLD,22);
            Slider(80,"种子",seed,0,999,true);
            Slider(116,"地形高度",height,1,48,true);
            Slider(152,"海平面",sea,0,24,true);
            Slider(188,"噪声尺度",scale,4,100);
            Slider(224,"噪声层数",octaves,1,6,true);
            Slider(260,"树木 %",density,0,10);
            Slider(296,"区块半径",range,2,8,true);
            GuiCheckBox({34,336,20,20},"群岛",&islands);
            GuiComboBox({134,330,190,32},"自然;森林;沙漠;雪原",&biome);
            if (GuiButton({34,378,140,36},"重建地形"))
            {
                world.CreateEcosystem({int(seed),int(height),int(sea),int(octaves),scale,density*.01f,islands,Biome(biome)});
                player.Spawn(world);
            }
            if (GuiButton({184,378,140,36},"平坦世界"))
            {
                world.CreateTerrain(64,48,0);
                player.Spawn(world);
            }
            if (GuiButton({34,426,290,36},"Tab    进入第一人称")) { player.Capture(true); }
            TextAt(34,478,"右键旋转    滚轮缩放    重建清空编辑");
        }
        Stats();
        EndDrawing();
    }
    for (auto& [key,m]:meshes)
    {
        if (m.vertexCount) { UnloadMesh(m); }
    }
    UnloadMesh(cube);
    UnloadMaterial(material);
    UnloadFont(uiFont);
    CloseWindow();
}
