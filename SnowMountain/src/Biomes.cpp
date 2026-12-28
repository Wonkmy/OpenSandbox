#include "Biomes.h"
#include "MountainMesh.h"
#include "Trial.h"
#include "raymath.h"
#include <algorithm>
#include <cmath>

// 叶片沿用双面网格。UV 的 X 是离根部的高度，Y 区分草叶、灌木、花瓣和枝干。
static void PlantFace(Vector3 a,Vector3 b,Vector3 c,float ground,float material)
{
    Face(a,b,c);
    Face(b,a,c);
    for (Vector3 v:{a,b,c,b,a,c}) { plantUV.push_back({fmaxf(0,v.y-ground),material}); }
}

std::vector<Vector3> plantRoots;
static void Undergrowth(Vector3 p,bool bush,bool bloom,float height)
{
    plantRoots.push_back(p);
    float h=height*(.8f+.4f*Random01()),angle=Random01()*2*PI;
    Vector3 root=p-Vector3{0,.1f,0};
    for (int i=0;i<(bush?6:5);i++)
    {
        float a=angle+i*2.4f;
        Vector3 out{cosf(a),0,sinf(a)},side{-out.z,0,out.x};
        Vector3 tip=p+out*(h*(bush?.49f:.38f))+Vector3{0,h*(.53f+.47f*Random01()),0};
        Vector3 edge=side*(bush?.019f:.028f);
        PlantFace(root-edge,root+edge,tip,p.y,bush?3.f:0.f);
        if (bush)
        {
            // 侧枝上长出三层错开的宽叶，灌木中心保留空隙。
            for (int j=0;j<3;j++)
            {
                Vector3 stem=Vector3Lerp(p,tip,.27f+.24f*j);
                Vector3 mid=stem+(out*.105f+side*(j==1?-.135f:.135f)+Vector3{0,.12f,0})*h;
                Vector3 wing=(out-side*(j==1?-1.f:1.f))*(h*.097f);
                PlantFace(stem,mid-wing,mid+wing,p.y,1);
                PlantFace(mid-wing,mid+(mid-stem)*.86f-Vector3{0,.09f*h,0},mid+wing,p.y,1);
            }
        }
    }
    if (bloom)
    {
        Vector3 bud=p+Vector3{.07f,h*1.08f,.03f};
        Vector3 width{.012f,0,0};
        PlantFace(root-width,root+width,bud,p.y,3);
        for (int i=0;i<5;i++)
        {
            float a=angle+i*2*PI/5;
            Vector3 petal=bud+Vector3{cosf(a)*.066f,.029f,sinf(a)*.066f};
            Vector3 side{-sinf(a)*.036f,0,cosf(a)*.036f};
            PlantFace(bud,petal-side,petal+side,p.y,2);
        }
    }
}

std::vector<GrazingPatch> pasture;

std::vector<GrassSeed> grassSeeds;
std::vector<DrawPart> grassTiles;

// 花色按小片分布，在草尖以上露出花瓣，保留大片纯草地。
static void MeadowFlowers(Vector3 center,float height)
{
    float material=6.f+int(Random01()*3.99f);
    for (int i=0;i<8;i++)
    {
        float x=center.x+(Random01()-.5f)*1.85f,z=center.z+(Random01()-.5f)*1.85f;
        Vector3 slope;
        float y=SurfaceAt(x,z,slope);
        if (InWater(x,z) || NearBuilding(x,z) || Vector3LengthSqr(slope)>1.15f || fabsf(y-center.y)>.65f) { continue; }
        if (IceTongue(x,z)>.08f) { continue; }
        if (mountain==0 && z<startZ+12 && startZ-z<30 && fabsf(x-Trail(z))<1.36f) { continue; }
        if (hypotf(x,z-startZ)<6.8f || (z<startZ+12 && startZ-z<19 && fabsf(x-Trail(z))<1.35f)) { continue; }
        Vector3 root{x,y-.055f,z},bud{x+.045f,y+height*(1.25f+.52f*Random01()),z};
        Vector3 stem{.013f,0,.008f};
        PlantFace(root-stem,root+stem,bud,y,3);
        for (int j=0;j<5;j++)
        {
            float a=i+j*2*PI/5;
            Vector3 petal=bud+Vector3{cosf(a)*.057f,.024f,sinf(a)*.057f};
            Vector3 edge{-sinf(a)*.031f,0,cosf(a)*.031f};
            PlantFace(bud,petal-edge,petal+edge,y,material);
        }
    }
    FinishObject();
}

// 银脊山林缘的穗状野花。每个花序下宽上尖，沿坡成小片生长，复用草丛的风摆与拨动。
static void AlpineFlowers()
{
    constexpr Vector2 clumps[]={{-5.2f,13.3f},{3.9f,16.1f},{-8.4f,17.6f},{-4.1f,22.8f},
        {2.6f,26.3f},{2.8f,34.9f},{-35.8f,38.1f},{1.8f,46.1f},{-29.6f,63.8f}};
    for (Vector2 center:clumps)
    {
        int seed=int(center.y*17);
        int first=int(points.size());
        for (int i=0;i<27;i++)
        {
            float x=center.x+1.46f*Hash(seed,i),z=startZ-center.y+.92f*Hash(i,seed);
            Vector3 slope;
            float y=SurfaceAt(x,z,slope);
            if (InWater(x,z,.28f) || NearBuilding(x,z,.5f) || Vector3LengthSqr(slope)>.63f) { continue; }
            float h=.54f+.19f*Hash(seed+2,i);
            Vector3 foot{x,y-.035f,z},axis{.083f*Hash(i,seed+7),h,.077f*Hash(seed+9,i)};
            Vector3 stem{.009f,0,.002f};
            PlantFace(foot-stem,foot+stem,foot+axis,y,4);
            for (int j=0;j<8;j++)
            {
                float a=i+j*2.4f;
                Vector3 bloom=foot+axis*(.62f+.05f*j);
                Vector3 ray{cosf(a),0,sinf(a)},edge{-ray.z,0,ray.x};
                float r=.045f-.0028f*j;
                Vector3 tip=bloom+ray*r+Vector3{0,r*.48f,0};
                PlantFace(bloom,tip-edge*r*.67f,tip+edge*r*.67f,y,j>=6?11.f:10.f);
                PlantFace(bloom,tip-Vector3{0,r*.66f,0},tip+Vector3{0,r*.66f,0},y,j>=6?11.f:10.f);
            }
        }
        if (int(points.size())==first) { continue; }
        FinishObject();
        objectParts.back().farFirst=objectParts.back().first;
        objectParts.back().farDistance=39;
    }
}

// 保留原有花草、灌木和湿地植被，在林带下铺连续草甸。每四米一块参与视锥剔除。
static void GroundCover(float bladeHeight)
{
    pasture.clear();
    const auto& profile=profiles[mountain];
    /* 原先每块仅有几十束低草，每束三片三角叶，坡面留白过多。
    constexpr int density[]={44,52,32,41,28};
    for (float s=10;s<profile.length*(profile.woods+.2f);s+=4)
    {
        float center=MassifOffset(mountain,startZ-s);
        for (int cell=-21;cell<21;cell++)
        {
            float left=center+cell*4;
            float lush=.76f+.38f*Noise(left*.083f,s*.077f);
            int count=int(density[mountain]*lush);
            bool first=true;
            for (int i=0;i<count;i++)
            {
                float x=left+4*Random01(),z=startZ-s-4*Random01();
                if (z>startZ-19 && fabsf(x)<1.75f) { continue; }
                Vector3 slope;
                float y=SurfaceAt(x,z,slope);
                if (y<-7 || Vector3LengthSqr(slope)>1.26f || InWater(x,z)) { continue; }
                float growth=1-Smooth(profile.snow-.23f,profile.snow-.08f,y/profile.rise);
                if (Random01()>growth) { continue; }
                Vector3 root{x,y-.055f,z};
                if (first)
                {
                    pasture.push_back({{x,y,z}});
                    first=false;
                }
                if (i%5==0) { plantRoots.push_back(root); }
                float h=bladeHeight*(.66f+.85f*Random01())*(.6f+.5f*lush)*growth;
                float angle=Random01()*2*PI;
                for (int k=0;k<3;k++)
                {
                    float a=angle+k*2.1f;
                    Vector3 outward{cosf(a),0,sinf(a)},side{-outward.z*.043f,0,outward.x*.043f};
                    Vector3 tip=root+outward*h*(.29f+.17f*k)+Vector3{.025f,h*(1-.16f*k),0};
                    PlantFace(root-side,root+side,tip,y,0);
                }
            }
            if (first) { continue; }
            FinishObject();
            auto& box=objectParts.back().bounds;
            box.min-=Vector3{.85f,.4f,.85f}; box.max+=Vector3{.85f,0,.85f};
        }
    }
    */
    grassSeeds.clear();
    grassTiles.clear();
    if (mountain==1) { AlpineFlowers(); }
    constexpr int rows[]={18,21,15,18,14};
    // 原 s=-22..length、cell=-22..22 只覆盖中央 176 米。全山分块，先筛除雪线和岩壁。
    Rectangle region=SurfaceBounds();
    grassSeeds.reserve(size_t(3100*rows[mountain]*rows[mountain]));
    for (float s=startZ-region.y-region.height;s<startZ-region.y;s+=4)
    {
        for (float left=region.x;left<region.x+region.width;left+=4)
        {
            float cx=left+2,cz=startZ-s-2;
            Vector3 grade;
            float ground=SurfaceAt(cx,cz,grade);
            if (ground>profile.rise*(profile.snow-.065f)+5 || ground<-10 ||
                Vector3LengthSqr(grade)>4 || !OnMountain(cx,cz,1)) { continue; }
            // 基地草甸保持原密度，远处按湿度成片生长，保留原来的分块剔除与距离分级。
            float lowland=1-Smooth(85,188,hypotf(cx,s-53));
            float moisture=Smooth(-.45f,.47f,Noise(cx*.026f,cz*.031f));
            if (lowland==0 && moisture<.24f) { continue; }
            int n=int(Lerp(3+4*moisture,float(rows[mountain]),lowland));
            int first=int(grassSeeds.size());
            BoundingBox box{};
            int offset=int(Random01()*n*n);
            for (int i=0;i<n*n;i++)
            {
                // 同一块中远景仍均匀取样，不沿行列依次消失。
                int k=(i*137+offset)%(n*n);
                float x=left+4*(k%n+.08f+.84f*Random01())/n;
                float z=startZ-s-4*(k/n+.08f+.84f*Random01())/n;
                float fromCamp=hypotf(x,z-startZ);
                // bool insideHut=x>-10.2f && x<-3.9f && z>startZ-7 && z<startZ-.8f;
                // 旧版只排除固定站房矩形，现在按本局实际建筑位置留出空地。
                bool insideHut=NearBuilding(x,z,.15f);
                // if (fromCamp<6.5f || insideHut || InWater(x,z,.05f)) { continue; }
                if (hypotf(x,z-CampZ())<6.5f || insideHut || InWater(x,z,.05f)) { continue; }
                float verge=1;
                if (mountain==0 && startZ-z<31 && z<startZ+3)
                {
                    float edge=fabsf(x-Trail(z))+.13f*Noise(x*1.8f,z*1.3f);
                    verge=Lerp(Smooth(1.09f,1.67f,edge),1,Smooth(22,31,startZ-z));
                    if (verge<.06f) { continue; }
                }
                else if (fromCamp<25)
                {
                    float path=fabsf(x-Trail(z))+.21f*Noise(x*.9f,z*.8f);
                    verge=Lerp(Smooth(.89f,1.73f,path),1,Smooth(15,25,fromCamp));
                    if (verge<.06f) { continue; }
                }
                Vector3 slope;
                float y=SurfaceAt(x,z,slope);
                if (y<-7 || Vector3LengthSqr(slope)>1.45f) { continue; }
                float growth=verge*(1-Smooth(profile.snow-.22f,profile.snow-.065f,y/profile.rise));
                // 侧坡、营地背面和高海拔过渡区逐渐稀疏，避免整齐的矩形边界。
                // growth*=(1-Smooth(77,88,fabsf(x-center)))*Smooth(-22,-14,startZ-z);
                // growth*=1-Smooth(length-12,length,startZ-z);
                growth*=Lerp(.36f+.64f*moisture,1,lowland);
                // 岩柱脚下草甸聚在溪边，冰川前缘仅有低矮、断续的草甸。
                if (mountain==2 || mountain==4)
                {
                    if (IceTongue(x,z)>.08f) { continue; }
                    float patch=Smooth(-.51f,.46f,Noise(x*.087f,z*.092f));
                    growth*=InWater(x,z,3.5f)?.93f:(mountain==2?.22f+.72f*patch:.09f+.56f*patch);
                }
                if (growth<.04f || Random01()>growth) { continue; }
                float lush=Noise(x*.16f,z*.16f);
                float h=bladeHeight*(1.07f+.29f*lush)*(.73f+.57f*Random01())*(.45f+.55f*growth);
                if (mountain==3) { h*=.72f; }
                if (mountain==4) { h*=.58f; }
                // 林下保留草束密度，压低局部高度，露出枯叶和蕨丛。
                if (mountain==0)
                {
                    // 林床只在天光较好的小片区域长出高草，露出落叶与苔石。
                    h*=.43f+.51f*Smooth(-.42f,.5f,lush);
                    h*=Lerp(.38f+.5f*Smooth(.12f,.61f,lush),1,Smooth(25,48,y));
                }
                Vector3 root{x,y-.028f,z};
                if (int(grassSeeds.size())==first)
                {
                    pasture.push_back({{x,y,z}});
                    box={root,root};
                }
                else { IncludePoint(box,root); }
                if (i%26==0) { plantRoots.push_back(root); }
                // 近、中、远三档保留同一批根的位置。每束单独渐隐，避免整块跳变。
                float range=i<n*n/7?68.f:i<n*n/2?39.f:20.f;
                grassSeeds.push_back({root,slope,h,range-4*Random01()});
            }
            int count=int(grassSeeds.size())-first;
            if (!count) { continue; }
            box.min-=Vector3{1,.5f,1}; box.max+=Vector3{1,1,1};
            grassTiles.push_back({box,first,count});
            if (count>n*n/2 && Random01()<(mountain==1?.32f:.14f)*Lerp(.08f,1,lowland))
            {
                MeadowFlowers(pasture.back().pos,bladeHeight);
            }
        }
    }
    // 湿地边缘长出成簇的香蒲。浅水中允许根部没入水下。
    for (int i=0;i<390;i++)
    {
        // 同一段河岸的几株香蒲放在一组，避免包围盒横跨整条河。
        float z=startZ-21-((i/6)+Random01())/65.f*(springDistance[mountain]-23);
        auto w=WaterAt(z);
        if (!w.width) { continue; }
        // 急流和冰碛岸没有高大的香蒲，秋林主要在缓流湿地长芦苇。
        if (mountain==4 || (mountain==2 && fabsf(startZ-z-45)>8)) { continue; }
        if (mountain==3 && w.marsh<.32f && i%4!=0) { continue; }
        float x=w.x+((i/6)%2?1.f:-1.f)*(w.width+Random01()*1.65f-.58f);
        if (w.marsh>.45f && i%3==0) { x=w.x+Hash(i,53)*w.width; }
        Vector3 slope;
        float y=SurfaceAt(x,z,slope);
        if (y<w.level-.38f || y>w.level+.58f) { continue; }
        Vector3 root{x,y-.1f,z};
        plantRoots.push_back(root);
        float h=.61f+.52f*Random01()+w.marsh*.32f;
        for (int k=0;k<6;k++)
        {
            Vector3 dir{cosf(k*2.4f+i),0,sinf(k*2.4f+i)},side{-dir.z*.035f,0,dir.x*.035f};
            PlantFace(root-side,root+side,root+dir*.32f+Vector3{0,h*(.53f+.4f*Random01()),0},y,4);
        }
        Vector3 stem=root+Vector3{.07f,h,0},thin{.016f,0,.012f};
        PlantFace(root-thin,root+thin,stem,y,4);
        PlantFace(stem-thin*2,stem+thin*2,stem+Vector3{0,.22f,0},y,5);
        if (i%6==5)
        {
            FinishObject();
            auto& box=objectParts.back().bounds;
            box.min-=Vector3{1.45f,.65f,1.45f}; box.max+=Vector3{1.45f,0,1.45f};
        }
    }
    FinishObject();
}

// 与 Landscape.h 共用静态网格、碰撞表和分块剔除。所有长度均为场景米。
static Vector3 Radial(float angle)
{
    return {cosf(angle),0,sinf(angle)};
}

// 树干、侧枝、板根与藤条沿各自的轴向铺树皮，避免树皮随世界坐标横向拉伸。
static void Limb(Vector3 a,Vector3 b,float radius,float tip,int sides)
{
    Vector3 axis=Vector3Normalize(b-a);
    Vector3 right=Vector3Normalize(Vector3CrossProduct(axis,fabsf(axis.y)>.9f?Vector3{0,0,1}:Vector3{0,1,0}));
    Vector3 out=Vector3CrossProduct(right,axis);
    float height=Vector3Distance(a,b)*.48f;
    Vector3 prev=right;
    for (int i=1;i<=sides;i++)
    {
        float angle=2*PI*i/sides;
        Vector3 next=right*cosf(angle)+out*sinf(angle);
        Vector3 lo=a+prev*radius,hi=b+prev*tip,lo2=a+next*radius,hi2=b+next*tip;
        Face(lo,hi,lo2); Face(lo2,hi,hi2);
        // 树干横向使用连续法线，保留树皮纹理，避免近看树干像棱柱。
        if (sides>=7)
        {
            size_t first=normals.size()-6;
            for (int j=0;j<6;j++) { normals[first+j]=(j==0 || j==1 || j==4)?prev:next; }
        }
        float u=float(i-1)/sides,v=float(i)/sides;
        plantUV.insert(plantUV.end(),{{u,height},{u,0},{v,height},{v,height},{u,0},{v,0}});
        prev=next;
    }
}

// 图集四个象限依次为复叶、蕨叶、冷杉、阔叶与花朵。UV 从枝基指向叶尖。
// 将摆动权重存入 U 的整数部分，阴影和主相机共用同一份叶片位置与透明轮廓。
static void Frond(Vector3 a,Vector3 b,Vector3 half,Vector2 root,Vector2 end,Vector2 edge,int startFlex=0,int endFlex=2)
{
    Vector3 l=a-half,r=a+half,t=b-half,u=b+half;
    root.x+=float(startFlex);
    end.x+=float(endFlex);
    Vector2 left=root-edge,right=root+edge;
    Vector2 top=end-edge,tip=end+edge;
    Face(l,r,t); Face(t,r,u); Face(l,t,r); Face(t,u,r);
    plantUV.insert(plantUV.end(),{left,right,top,top,right,tip,left,top,right,top,tip,right});
}

// 溪边竹丛。竹竿下段挺直，上段朝林隙弯曲；枝和叶共用枝轴，避免凌空飘叶。
static void BambooGrove(std::vector<Mesh>& meshes,std::vector<int>& kinds)
{
    struct Spray { Vector3 root,tip; };
    std::vector<Spray> sprays;
    for (int i=0;i<148;i++)
    {
        float side=i%2?1.f:-1.f;
        float s=2.8f+Random01()*58;
        float offset=2.5f+17*Random01();
        // 近处保留几丛高低不同的前景，深处沿湿地自然散开。
        if (i<18)
        {
            s=3.6f+i*1.37f+Random01()*1.35f;
            offset=2.35f+Random01()*1.45f;
        }
        float z=startZ-s,x=Trail(z)+side*offset;
        if (InWater(x,z,.6f)) { continue; }
        int stalks=3+int(4*Random01());
        int firstSpray=int(sprays.size());
        for (int j=0;j<stalks;j++)
        {
            Vector3 out=Radial(i*1.95f+j*2.4f);
            Vector3 p=Vector3{x,0,z}+out*(.17f+Random01()*.89f),slope;
            p.y=SurfaceAt(p.x,p.z,slope);
            if (fabsf(p.x-Trail(p.z))<1.67f || NearBuilding(p.x,p.z,.4f) ||
                InWater(p.x,p.z,.2f) || Vector3LengthSqr(slope)>1.65f) { continue; }
            if (!MeshClear(p.x,p.z,p.y,.12f,15.f)) { continue; }
            bool occupied=false;
            for (const auto& r:rocks)
            {
                float dx=r.x-p.x,dz=r.z-p.z;
                if (dx*dx+dz*dz<(r.r+.09f)*(r.r+.09f)) { occupied=true; break; }
            }
            if (occupied) { continue; }
            if (int(sprays.size())==firstSpray) { trees.push_back(p); }
            float h=7.4f+Random01()*7.3f,r=.046f+.069f*Random01();
            rocks.push_back({p.x,p.z,r+.19f,h});
            Vector3 bend=out*(.46f+Random01()*.94f)+Vector3{-side*(.38f+Random01()*2.45f),0,0};
            Vector3 axis=out*(.036f+.071f*Random01())+Vector3{0,1,0};
            auto stem=[&](float t){return p+axis*(h*t)+bend*(t*t*t);};
            float joint=.32f+.16f*Random01();
            Vector3 a=stem(-.046f);
            for (int k=1;k<=4;k++)
            {
                Vector3 b=stem(k*.25f);
                size_t first=points.size();
                Limb(a,b,r*(1-.18f*(k-1)),r*(1-.18f*k),7);
                // 竹节坐标沿整根竹竿连续，圆周法线消除硬质棱面。
                for (size_t v=first;v<points.size();v++)
                {
                    Vector3 center=plantUV[v].y==0?b:a;
                    normals[v]=Vector3Normalize(points[v]-center);
                    plantUV[v].y=(center.y-p.y)/joint;
                }
                a=b;
            }
            for (int k=0;k<7;k++)
            {
                float t=.35f+.094f*k+.07f*Random01();
                if (k==0 && j%3==0) { t=.17f+.08f*Random01(); }
                // Vector3 root=stem(t);
                // 枝根落在实际的直线段上，避免上段弯曲后枝条与竹竿分离。
                float lo=t<.25f?-.046f:floorf(4*t)*.25f;
                float hi=lo<0?.25f:lo+.25f;
                Vector3 root=Vector3Lerp(stem(lo),stem(hi),(t-lo)/(hi-lo));
                Vector3 dir=Radial(i+j*1.83f+k*2.41f);
                float length=(.65f+1.34f*Random01())*(.43f+.81f*t);
                // 林缘朝开阔处伸展，交错遮住部分天空，保留路面上方的通行空间。
                if (offset<4.2f && k==1 && j%2==0)
                {
                    dir=Vector3Normalize(Vector3{-side,0,.74f*dir.z});
                    length+=.85f;
                }
                Vector3 tip=root+dir*length+Vector3{0,.22f+Random01()*.72f,0};
                Limb(root,tip,.016f,.003f,3);
                sprays.push_back({root,tip});
            }
        }
        if (int(sprays.size())!=firstSpray) { FinishObject(); }
    }
    if (!points.empty()) { meshes.push_back(FinishMesh()); kinds.push_back(13); }
    // 用图集中完整的一片叶构成细长竹叶，一次合批。远处每枝只保留交错的一半。
    for (int i=0;i<int(sprays.size());i+=7)
    {
        int start=int(points.size()),coarse=0;
        for (int pass=0;pass<2;pass++)
        {
            for (int k=i;k<i+7;k++)
            {
                auto branch=sprays[k];
                Vector3 axis=Vector3Normalize(branch.tip-branch.root);
                Vector3 side={-axis.z,0,axis.x};
                for (int j=pass;j<12;j+=2)
                {
                    float t=.14f+j*.076f;
                    Vector3 root=Vector3Lerp(branch.root,branch.tip,t);
                    float len=.23f+.36f*Random01();
                    Vector3 dir=axis*(.44f+.59f*t)+side*((j%4<2?1.f:-1.f)*(.37f+.5f*Random01()));
                    dir.y-=.19f+Random01()*.93f;
                    Vector3 width=Vector3Normalize(Vector3CrossProduct(dir,{.27f,.85f,Random01()-.5f}));
                    Frond(root,root+dir*len,width*(len*.098f),{.546f,.704f},{.546f,.509f},{.043f,0});
                }
            }
            if (!pass) { coarse=int(points.size())-start; }
        }
        FinishObject();
        auto& leaves=objectParts.back();
        leaves.farFirst=start; leaves.farCount=coarse; leaves.farDistance=23;
        leaves.bounds.min-=Vector3{.3f,.1f,.3f};
        leaves.bounds.max+=Vector3{.3f,.1f,.3f};
    }
    // 落叶顺着石径边缘聚集，贴合地形，不跟着树梢摆动。远处整簇剔除。
    for (int i=0;i<48;i++)
    {
        float z=startZ-1-26*Random01();
        float x=Trail(z)+(i%2?1.f:-1.f)*(.79f+.48f*Random01());
        size_t firstLeaf=points.size();
        for (int j=0;j<6;j++)
        {
            Vector3 a{x+.34f*Hash(i,j),0,z+.56f*Hash(j,i)},slope;
            a.y=SurfaceAt(a.x,a.z,slope)+.009f;
            if (Vector3LengthSqr(slope)>2) { continue; }
            Vector3 d=Radial(2*PI*Random01())*(.105f+.16f*Random01());
            Vector3 side=Vector3{-d.z,0,d.x}*.106f;
            side.y=Vector3DotProduct(side,slope);
            Vector3 b=a+d;
            b.y=SurfaceAt(b.x,b.z,slope)+.011f;
            if (fabsf(a.y-b.y)>.36f) { continue; }
            Frond(a,b,side,{.79f,.678f},{.79f,.509f},{.037f,0},0,0);
        }
        if (points.size()==firstLeaf) { continue; }
        FinishObject();
        objectParts.back().farDistance=20;
    }
    if (!points.empty()) { meshes.push_back(FinishMesh()); kinds.push_back(11); }
}

// 树干、分枝和叶丛使用同一个风偏方向，避免树冠与树干错位。
static Vector3 TreeAxis(int index)
{
    if (mountain==4) { return {.16f+.06f*Hash(index,6),1,.055f}; }
    float lean[]={.067f,.013f,.088f,.064f};
    return Vector3{0,1,0}+Radial(index*2.4f)*lean[mountain];
}

static void ScenicForest(std::vector<Mesh>& meshes,std::vector<int>& kinds)
{
    bool jungle=mountain==0;
    const auto& profile=profiles[mountain];
    std::vector<float> heights;
    // int candidates=jungle?1410:535;
    constexpr int density[]={1410,535,760,1740,480};
    int candidates=density[mountain]*2;
    for (int i=0;i<candidates;i++)
    {
        // float x=MassifOffset(mountain,z)+(Random01()-.5f)*185; // 不再按主轴限定林带。
        Vector2 site=MountainSite(Random01(),Random01(),i%3==0);
        float x=site.x,z=site.y,s=startZ-z;
        // 从门口就能看到近处树皮、蕨叶和林冠，同时留出朝向瀑布或湖面的视线。
        if (i<48)
        {
            s=9+Random01()*57; z=startZ-s;
            x=(i%2?1.f:-1.f)*(4+Random01()*13);
        }
        // 湖岸原有整片留白。只在视野两侧留几株前景老松，中间能看到水面和雪峰。
        bool lakeside=mountain==1 && i<6;
        if (lakeside)
        {
            constexpr Vector2 pine[]={{-10.5f,15.4f},{4.8f,18.6f},{-16.7f,19.7f},
                {1.9f,31.4f},{-37.8f,40.5f},{3.6f,47.9f}};
            x=pine[i].x; s=pine[i].y; z=startZ-s;
        }
        if (!OnMountain(x,z,3) || hypotf(x,s)<13 || hypotf(x,z-CampZ())<12 ||
            (s>-18 && s<24 && fabsf(x)<4.1f) || InWater(x,z,1.22f) || NearBuilding(x,z,1) ||
            hypotf(x-summitPoint.x,z-summitPoint.z)<5) { continue; }
        if (TrialLookout(x,z,.9f)) { continue; }
        // 溪谷由竹林逐渐过渡到阔叶林，保留外围大树的遮阴。
        if (jungle && s>-18 && s<53 && fabsf(x-Trail(z))<13+5*Noise(x*.13f,z*.1f)) { continue; }
        if (jungle && s<49 && s>0 && x>-.7f && x<4+s*.24f) { continue; }
        // 只在湖口留出观景视线。峡谷松柏沿沟槽扎根，秋林混生冷杉，冰川前缘逐渐矮化。
        if (mountain==1 && !lakeside && s>0 && s<82 && x>-36 && x<6) { continue; }
        if (mountain==3 && s>0 && s<54 && x>-.72f*s && x<3) { continue; }
        if (mountain==4 && s>0 && s<100 && x>3 && x<24) { continue; }
        if (IceTongue(x,z)>.02f) { continue; }
        constexpr float clearing[]={-1,.29f,.07f,-.44f,.24f};
        // 开阔地由当地地表斑块决定，避免沿 Trail 留下一条可辨认的空带。
        // if (!jungle && fabsf(x-Trail(z))<32 && Noise(x*.053f,z*.057f)<clearing[mountain]) { continue; }
        if (!jungle && i>=48 && Noise(x*.053f,z*.057f)<clearing[mountain]-.23f) { continue; }
        Vector3 slope;
        float y=SurfaceAt(x,z,slope);
        if (y< -6 || y>profile.rise*profile.woods || Vector3LengthSqr(slope)>1.78f) { continue; }
        bool blocked=false;
        for (const auto& rock:rocks)
        {
            float dx=x-rock.x,dz=z-rock.z;
            if (dx*dx+dz*dz<(rock.r+.62f)*(rock.r+.62f)) { blocked=true; break; }
        }
        if (blocked) { continue; }
        float h=(jungle?8.6f+Random01()*11:5.f+Random01()*10)*(1-.48f*Smooth(.14f,profile.woods,y/profile.rise));
        if (lakeside) { h=14.8f+2.9f*Hash(i,7); }
        if (mountain==2) { h*=.66f; }
        if (mountain==4) { h*=.55f*(1-.49f*Smooth(12,77,y)); }
        // 树干不能穿过悬岩。树根的四个支点都要在同一小片地面，避开断口。
        float radius=h*(jungle?.027f:.019f);
        if (!MeshClear(x,z,y,radius,h)) { continue; }
        for (Vector2 d:{Vector2{1,0},Vector2{-1,0},Vector2{0,1},Vector2{0,-1}})
        {
            if (fabsf(Height(x+d.x*radius,z+d.y*radius)-y)>radius*1.6f+.08f) { blocked=true; break; }
        }
        if (blocked) { continue; }
        Vector3 p{x,y,z};
        trees.push_back(p); heights.push_back(h);
        rocks.push_back({x,z,radius+.23f,h});
        // Vector3 lean=Radial(float(i)*2.4f)*(jungle?.067f:.013f);
        // Vector3 trunk=Vector3{0,1,0}+lean;
        int index=int(trees.size())-1;
        Vector3 trunk=TreeAxis(index);
        Limb(p-Vector3{0,1.22f,0},p+trunk*(h*(jungle?.83f:.98f)),radius*1.25f,radius*.21f,7);
        int trunkCount=int(points.size());
        if (mountain==1 && h>8 && s<112 && s>0 && fabsf(x)<72)
        {
            // 根随地面弯曲，末端埋回土里，短枯枝从裸露树干侧面伸出。
            for (int j=0;j<6;j++)
            {
                Vector3 d=Radial(index*1.7f+j*1.05f+.18f*Hash(j,index));
                Vector3 mid=p+d*(radius*2.5f);
                Vector3 tip=p+d*(radius*(5.1f+1.5f*Hash(j+1,index)))+Vector3{-d.z,0,d.x}*.16f;
                mid.y=SurfaceAt(mid.x,mid.z,slope)+.025f;
                tip.y=SurfaceAt(tip.x,tip.z,slope)-.06f;
                if (fabsf(mid.y-y)>1.2f || fabsf(tip.y-mid.y)>1.5f) { continue; }
                Limb(p+trunk*radius*1.6f,mid,radius*.80f,radius*.32f,5);
                Limb(mid,tip,radius*.34f,.015f,4);
                if (j%2==0)
                {
                    Vector3 joint=p+trunk*(h*(.15f+.04f*j));
                    Limb(joint,joint+d*(.54f+.21f*Hash(j,index))+Vector3{0,.24f,0},radius*.26f,.018f,4);
                }
            }
        }
        if (jungle)
        {
            // 板根逐条贴合坡面。树杈和下垂藤蔓用较少的侧面。
            for (int k=0;k<5;k++)
            {
                Vector3 d=Radial(index*2.4f+k*1.257f);
                Vector3 foot=p+d*(radius*(3.1f+.36f*k));
                foot.y=SurfaceAt(foot.x,foot.z,slope)-.23f;
                if (fabsf(foot.y-y)<1.8f) { Limb(foot,p+trunk*(radius*4),.14f,radius*.64f,3); }
                Vector3 branch=p+(trunk*(.63f+.037f*k)+d*.146f)*h;
                Limb(p+trunk*(h*(.46f+.043f*k)),branch,radius*.52f,.041f,4);
                if ((i+k)%5==0)
                {
                    Vector3 joint=branch-d*.42f-Vector3{0,h*.265f,0};
                    Limb(branch,joint,.041f,.032f,3);
                    Limb(joint,joint+d*.34f-Vector3{0,h*.22f,0},.032f,.016f,3);
                }
            }
        }
        if (mountain==3 && index%5!=0)
        {
            for (int k=0;k<5;k++)
            {
                Vector3 fork=Radial(index*2.4f+k*1.257f);
                Vector3 end=p+(trunk*(.52f+.077f*k)+fork*.153f)*h;
                Limb(p+trunk*(h*(.31f+.06f*k)),end,radius*.61f,.032f,5);
            }
        }
        FinishObject();
        if (mountain==1 && int(points.size())>trunkCount)
        {
            auto& tree=objectParts.back();
            tree.farFirst=tree.first; tree.farCount=trunkCount-tree.first; tree.farDistance=48;
        }
    }
    if (!points.empty()) { meshes.push_back(FinishMesh()); kinds.push_back(10); }

    for (int i=0;i<int(trees.size());i++)
    {
        Vector3 p=trees[i];
        float h=heights[i];
        // 一半枝叶交错摆放为远景轮廓。追加的近景枝叶紧随其后，仍然按整棵树合批。
        bool autumn=mountain==3 && i%5!=0;
        bool broadleaf=jungle || autumn;
        int layers=broadleaf?6:8;
        int start=int(points.size()),farCount=0;
        for (int pass=0;pass<2;pass++)
        {
            for (int k=0;k<layers;k++)
            {
                float t=float(k)/layers;
                Vector3 trunk=TreeAxis(i);
                Vector3 center=p+trunk*(h*(.19f+.78f*t));
                // 老松下部落枝，树冠高低错落，同一层的枝梢也不在一个平面上。
                if (mountain==1 && h>8)
                {
                    float base=.37f+.13f*Hash(i,54);
                    center=p+trunk*(h*Lerp(base,.985f,t));
                }
                if (jungle)
                {
                    center=p+trunk*(h*(.63f+.037f*k));
                    if (k<5) { center+=Radial(i*2.4f+k*1.257f)*(h*.146f); }
                }
                if (autumn)
                {
                    center=p+trunk*(h*(.52f+.077f*k));
                    if (k<5) { center+=Radial(i*2.4f+k*1.257f)*(h*.153f); }
                }
                for (int j=pass;j<8;j+=2)
                {
                    float angle=j*PI*.25f+i*.71f+k*1.91f;
                    Vector3 d=Radial(angle),side=Radial(angle+PI*.5f);
                    float len=h*(.85f+.28f*Random01())*(broadleaf?.185f:.207f*(1-.87f*t));
                    float lift=broadleaf?-.26f+.86f*Random01():-.32f+.51f*t+.14f*sinf(angle*2.6f);
                    Vector3 end=center+(d+Vector3{0,lift,0})*len;
                    if (mountain==1)
                    {
                        len*=1+.19f*Hash(i*8+k,j);
                        end=center+(d+Vector3{0,lift+.18f*Hash(j,i+k),0})*len;
                    }
                    side.y=.57f*sinf(angle*3.9f);
                    if (broadleaf)
                    {
                        Frond(center,end,side*(len*(autumn?.46f:.31f)),{.077f,.13f},{.498f,.125f},{0,.124f});
                    }
                    else
                    {
                        Frond(center,end,side*(len*.49f),{.399f,.916f},{.399f,.72f},{.083f,0});
                    }
                }
            }
            if (!pass && !broadleaf)
            {
                Vector3 tip=p+(Vector3{0,1,0}+Radial(i*2.4f)*.013f)*h;
                for (int j=0;j<3;j++)
                {
                    Frond(tip-Vector3{0,h*.18f,0},tip+Vector3{0,.18f,0},Radial(i+j*PI/3)*(h*.054f),
                          {.399f,.916f},{.399f,.72f},{.083f,0});
                }
            }
            if (!pass) { farCount=int(points.size())-start; }
        }
        FinishObject();
        auto& tree=objectParts.back();
        tree.farFirst=start; tree.farCount=farCount; tree.farDistance=jungle?72.f:96.f;
        tree.bounds.min-=Vector3{.32f,.18f,.32f};
        tree.bounds.max+=Vector3{.32f,.18f,.32f};
    }
    if (!points.empty()) { meshes.push_back(FinishMesh()); kinds.push_back(11); }
    if (jungle) { BambooGrove(meshes,kinds); }

    // 林下蕨类从地面向外展开，草甸花丛随坡面成片生长，近处拨动仍使用玩家轨迹。
    constexpr int understory[]={3100,2050,1290,2420,860};
    for (int i=0;i<understory[mountain]*2;i++)
    {
        // float x=MassifOffset(mountain,startZ-s)+(Random01()-.5f)*151; // 旧林下分布。
        Vector2 site=MountainSite(Random01(),Random01(),i%3==0);
        float x=site.x,s=startZ-site.y;
        if (i<175) { s=9+Random01()*44; x=(i%2?1:-1)*(1.6f+Random01()*14); }
        float z=startZ-s;
        if (jungle && i<110)
        {
            s=2.1f+Random01()*24; z=startZ-s;
            x=Trail(z)+(i%2?1.f:-1.f)*(1.59f+Random01()*5.4f);
        }
        if (jungle && s>-14 && s<29 && fabsf(x-Trail(z))<1.55f) { continue; }
        // if (s<8 || (s<19 && fabsf(x-Trail(z))<1.6f) || InWater(x,z,.16f) || NearChalet(x,z)) { continue; }
        if (!OnMountain(x,z,2) || hypotf(x,z-CampZ())<7 || (s>-13 && s<19 && fabsf(x-Trail(z))<1.6f) ||
            InWater(x,z,.16f) || NearBuilding(x,z,.4f)) { continue; }
        if (IceTongue(x,z)>.08f) { continue; }
        Vector3 slope;
        float y=SurfaceAt(x,z,slope);
        if (y< -4 || y>profile.rise*(profile.snow-.14f) || Vector3LengthSqr(slope)>1.2f) { continue; }
        Vector3 p{x,y-.038f,z};
        plantRoots.push_back(p);
        bool broad=jungle && i%3==0;
        float h=(.55f+.8f*Random01())*(broad?1.24f:.78f);
        for (int j=0;j<(jungle?8:6);j++)
        {
            Vector3 d=Radial(i+j*2.4f),side={-d.z,0,d.x};
            if (jungle || (mountain==3 && i%4!=0))
            {
                float len=h*(.66f+.39f*Random01());
                Vector3 end=p+(d*(.38f+.083f*j)+Vector3{0,1.08f-.114f*j,0})*len;
                side.y=.29f*sinf(i+j);
                // 蕨叶中段拱起、外圈叶尖下垂，接缝两侧使用相同的风摆权重。
                Vector3 mid=(p+end)*.5f+Vector3{0,len*(.086f+.023f*j),0};
                Vector3 width=side*(len*(broad?.195f:.087f));
                Vector2 rootUV=broad?Vector2{.546f,.749f}:Vector2{.587f,.479f};
                Vector2 tipUV=broad?Vector2{.546f,.505f}:Vector2{.587f,.046f};
                Vector2 edgeUV={broad?.043f:.037f,0},midUV=(rootUV+tipUV)*.5f;
                Frond(p,mid,width,rootUV,midUV,edgeUV,0,1);
                Frond(mid,end,width,midUV,tipUV,edgeUV,1,2);
            }
            else
            {
                Vector3 root=p+d*(.11f+.13f*j);
                root.y=SurfaceAt(root.x,root.z,slope)-.02f;
                if (InWater(root.x,root.z) || fabsf(root.y-y)>.68f) { continue; }
                float height=(.42f+.27f*Random01())*(mountain==4?.51f:mountain==2?.7f:1.f);
                Vector3 bud=root+d*.068f+Vector3{0,height,0};
                Frond(root,bud,side*.019f,{.546f,.705f},{.546f,.531f},{.019f,0});
                Vector3 tilt=d*.054f+Vector3{0,.042f,0};
                Frond(bud-tilt,bud+tilt,side*.072f,{.617f,.994f},{.617f,.828f},{.084f,0},2,2);
            }
        }
        int first=objectParts.empty()?0:objectParts.back().first+objectParts.back().count;
        if (int(points.size())==first) { continue; }
        FinishObject();
        auto& box=objectParts.back().bounds;
        box.min-=Vector3{.7f,.36f,.7f}; box.max+=Vector3{.7f,.2f,.7f};
    }
    if (!points.empty()) { meshes.push_back(FinishMesh()); kinds.push_back(12); }
}

void Woodland(std::vector<Mesh>& meshes,std::vector<int>& kinds)
{
    plantRoots.clear();
    const auto& profile=profiles[mountain];
    trees.clear();
    ScenicForest(meshes,kinds);
#if 0 // 旧版圆锥林，五座山现均使用带近远景分级的实拍枝叶。
    std::vector<float> sizes;
    // 扩展林带，覆盖侧坡而非只在主脊两侧密集生成。
    // for (int i=0;i<profile.trees;i++)
    // 前两座山单独生成有树皮、枝叶和林下植物的林带，其他山沿用原树型。
    if (mountain<2) { ScenicForest(meshes,kinds); }
    else
    {
    for (int i=0;i<profile.trees*2;i++)
    {
        float z=startZ+22-Random01()*(profile.length*.76f+22);
        // 基地外让树木自然散布，不再沿山道留出连续的空带。
        // float x=Trail(z)+(Random01()<.5f?-1:1)*(3.6f+Random01()*31);
        // float x=Trail(z)+(Random01()<.5f?-1:1)*((z>startZ-25?3.6f:0.f)+Random01()*31);
        float x=Trail(z)+(Random01()<.5f?-1:1)*((z>startZ-25?3.6f:0.f)+Random01()*87);
        if (!posts.empty() && hypotf(x-posts.front().x,z-posts.front().z)<2.5f) { continue; }
        float y=Height(x,z);
        if (hypotf(x,z-startZ)<13 || y/profile.rise>profile.woods || y<-13) { continue; }
        if (InWater(x,z,.6f)) { continue; }
        if (AltitudeFraction(z)>profile.woods+.12f) { continue; }
        if (fabsf(z-WorldZ(-46))<4 && fabsf(x-Trail(z)+3.1f)<3) { continue; }
        float h=(4.3f+Random01()*6.3f)*(1-.48f*Smooth(.1f,profile.woods,y/profile.rise));
        Vector3 p{x,y,z};
        trees.push_back(p); sizes.push_back(h);
        Block(p-Vector3{0,1.2f,0},h*.023f,h*.95f+1.2f,h*.023f,.35f);
        // 离开原有路线后也保留树干碰撞。
        // if (fabsf(x-Trail(z))<10) { rocks.push_back({x,z,h*.023f+.26f}); }
        rocks.push_back({x,z,h*.023f+.26f});
    }
    if (!trees.empty()) { meshes.push_back(FinishMesh()); kinds.push_back(2); }
    // 错开每一圈下垂的枝梢，避免整片树林呈规则圆锥。
    for (size_t i=0;i<trees.size();i++)
    {
        /* 原有树冠统一使用 7 层、每层 20 个点。按山脉区分树形并降低轮廓面数。
        float h=sizes[i],width=h*(mountain==0?.155f:.212f);
        for (int level=0;level<7;level++)
        {
            float u=level/7.f,r=width*(1-.83f*u);
            Vector3 p=trees[i]+Vector3{0,h*(.18f+.72f*u),0};
            Vector3 tip=p+Vector3{0,h*(.31f-.11f*u),0};
            Vector3 rim[20];
            for (int j=0;j<20;j++)
            {
                float a=j*PI*.1f+level*1.38f+i;
                float radius=r*(j%2?.56f:.9f+Random01()*.36f);
                rim[j]=p+Vector3{cosf(a)*radius,(j%2?.1f:-.13f*Random01())*r,sinf(a)*radius};
            }
            for (int j=0;j<20;j++)
            {
                Face(tip,rim[(j+1)%20],rim[j]);
                Face(p,rim[j],rim[(j+1)%20]);
            }
        }
        */
        constexpr float spread[]={.155f,.21f,.17f,.235f,.192f};
        constexpr int tiers[]={7,5,6,5,4};
        int levels=tiers[mountain],sides=mountain==0 || mountain==3?14:12;
        float h=sizes[i],width=h*spread[mountain];
        for (int level=0;level<levels;level++)
        {
            float u=float(level)/levels,r=width*(1-.84f*u);
            Vector3 p=trees[i]+Vector3{0,h*(.18f+.72f*u),0};
            Vector3 tip=p+Vector3{0,h*(.28f+.72f/levels-.19f*u),0};
            Vector3 rim[14];
            for (int j=0;j<sides;j++)
            {
                float a=j*(2*PI/sides)+level*1.38f+i;
                float radius=r*(j%2?.58f:.87f+Random01()*.36f);
                rim[j]=p+Vector3{cosf(a)*radius,(j%2?.1f:-.13f*Random01())*r,sinf(a)*radius};
            }
            for (int j=0;j<sides;j++)
            {
                Face(tip,rim[(j+1)%sides],rim[j]);
                Face(p,rim[j],rim[(j+1)%sides]);
            }
        }
        FinishObject();
    }
    if (!trees.empty()) { meshes.push_back(FinishMesh()); kinds.push_back(5); }
    }
#endif

    /* 原有草束逐株散布，改为按生境成片生长，按片剔除。
    for (int i=0;i<5100;i++)
    {
        float z=startZ+9-Random01()*(profile.length*.67f+9);
        // float x=Trail(z)+(Random01()<.5f?-1:1)*(1.4f+Random01()*9);
        float x=Trail(z)+(Random01()<.5f?-1:1)*(1.4f+Random01()*74);
        float y=Height(x,z);
        if (y/profile.rise>profile.snow-.12f || hypotf(x,z-startZ)<7 || fabsf(x)<3.4f && z>startZ-19) { continue; }
        if (z>startZ-10 && x<-4) { continue; }
        Vector3 p{x,y-.075f,z};
        for (int j=0;j<4;j++)
        {
            float a=i+j*1.9f;
            Vector3 side{cosf(a)*.04f,0,sinf(a)*.04f};
            Vector3 top=p+side*3+Vector3{.04f,.18f+Random01()*.23f,0};
            Face(p-side,p+side,top); Face(p+side,p-side,top);
        }
        FinishObject();
    }
    */
    // 雾林多灌木、草甸多花、岩峡稀疏、秋林暖色、寒岭植株低矮。
    struct Growth { int patches; float grass,shrub,bushChance,bloomChance; };
    constexpr Growth plants[]={{1500,.32f,.79f,.25f,.2f},{1840,.42f,.58f,.07f,.54f},
        {1050,.28f,.6f,.18f,.17f},{1250,.34f,.72f,.28f,.21f},{970,.23f,.41f,.14f,.13f}};
    const Growth& g=plants[mountain];
    for (int i=0;i<g.patches;i++)
    {
        // float x=MassifOffset(mountain,startZ-s)+(Random01()-.5f)*160; // 旧版灌木沿山路排列。
        Vector2 site=MountainSite(Random01(),Random01(),i%2==0);
        float s=startZ-site.y,x=site.x;
        // 营地门口两侧留出草丛，让玩家离开广场就能遇到互动植被。
        if (i<78)
        {
            s=9+Random01()*24;
            x=(i%2?-1:1)*(1.7f+Random01()*7);
        }
        if (i<6)
        {
            s=21+Random01()*10;
            x=(i%2?-1:1)*(.52f+Random01()*.9f);
        }
        float z=startZ-s,y=Height(x,z);
        if (hypotf(x,z-CampZ())<9 || y<-9 || y>profile.rise*(profile.snow-.1f) ||
            !OnMountain(x,z,2)) { continue; }
        float scale=1-.45f*Smooth(profile.woods-.14f,profile.snow,y/profile.rise);
        bool flowerPatch=Random01()<g.bloomChance;
        size_t first=points.size();
        for (int j=0;j<5;j++)
        {
            float px=x+Random01()*2.2f-1.1f,pz=z+Random01()*2.2f-1.1f;
            if (mountain==0 && pz<startZ+12 && startZ-pz<30 && fabsf(px-Trail(pz))<1.47f) { continue; }
            if (hypotf(px,pz-CampZ())<9 || (pz<startZ+12 && pz>startZ-18 && fabsf(px)<1.8f)) { continue; }
            Vector3 slope;
            float py=SurfaceAt(px,pz,slope);
            if (Vector3LengthSqr(slope)>(mountain>=2?1.62f:2.25f)) { continue; }
            if (IceTongue(px,pz)>.08f) { continue; }
            if (InWater(px,pz)) { continue; }
            if (NearBuilding(px,pz,.4f)) { continue; }
            if (fabsf(py-y)>.79f) { continue; }
            bool bush=j==0 && (i<2 || Random01()<g.bushChance) && (pz<startZ-18 || fabsf(px)>2.4f);
            Undergrowth({px,py,pz},bush,flowerPatch && j<3,(bush?g.shrub:g.grass)*scale);
        }
        if (first==points.size()) { continue; }
        FinishObject();
        // 包围盒覆盖风吹和玩家拨动后的最大叶尖范围，避免视野边缘闪烁。
        BoundingBox& box=objectParts.back().bounds;
        box.min=box.min-Vector3{.85f,.38f,.85f};
        box.max=box.max+Vector3{.85f,0,.85f};
    }
    GroundCover(g.grass);
    if (!points.empty()) { meshes.push_back(FinishMesh()); kinds.push_back(6); }
}
