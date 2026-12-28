#include "Landscape.h"
#include "MountainMesh.h"
#include "TerrainCache.h"
#include "raymath.h"
#include <algorithm>
#include <cmath>

Vector3 mapStation{},summitPoint{};
float baseElevation=0;
static std::vector<WaterSection> river;

#ifdef SNOW_TERRAIN_IO
bool TransferSites(TerrainIO& io)
{
    return io.Field(summitPoint) && io.Field(baseElevation) && io.List(river) &&
           io.Field(mapStation) && io.Field(mapHouse) && io.Field(mapCamp) && io.Field(lakeHut);
}
#endif

// 水面、涉水、环境音、动物和到访任务共用进山时采样的横断面。
WaterSection WaterAt(float z)
{
    if (river.empty() || !HasMountainMesh()) { return OriginalWaterAt(z,mountain); }
    float row=(startZ-z-18)/waterStep;
    if (row<0 || row>river.size()-1) { return {}; }
    int i=int(row);
    float t=row-i;
    if (t==0) { return river[i]; }
    const auto& a=river[i];
    const auto& b=river[i+1];
    if (!a.width || !b.width) { return {}; }
    return {Lerp(a.x,b.x,t),Lerp(a.level,b.level,t),Lerp(a.width,b.width,t),Lerp(a.marsh,b.marsh,t)};
}

static float BedHeight(float x,float z)
{
    float y;
    Vector3 slope;
    return MeshFloor(x,z,INFINITY,y,slope)?y:noGround;
}

// 在原河谷两侧找有左右岸的凹地。断崖、贯通孔洞和没有岸的斜坡不生成悬空水片。
static WaterSection FitBanks(float z,WaterSection w,float level)
{
    constexpr float step=.5f;
    int range=int(ceilf((w.width+12)/step));
    std::vector<float> bed(2*range+1);
    for (int i=-range;i<=range;i++) { bed[i+range]=BedHeight(w.x+i*step,z); }
    WaterSection best{};
    float score=INFINITY;
    auto findPool=[&](float surface)
    {
        for (int i=1;i+1<int(bed.size());i++)
        {
            if (bed[i-1]<surface || bed[i]>=surface || bed[i]==noGround) { continue; }
            int left=i;
            float bottom=bed[i];
            while (i<int(bed.size()) && bed[i]<surface) { bottom=fminf(bottom,bed[i++]); }
            if (i==int(bed.size()) || bottom==noGround || surface-bottom<.1f || surface-bottom>6.f) { continue; }
            float a=left-(surface-bed[left])/(bed[left-1]-bed[left]);
            float b=i-1+(surface-bed[i-1])/(bed[i]-bed[i-1]);
            float offset=((a+b)*.5f-range)*step,width=(b-a)*step*.5f;
            float cost=fabsf(offset)+fabsf(width-w.width)*.65f;
            if (width<.45f || cost>=score) { continue; }
            best={w.x+offset,surface,width,w.marsh};
            score=cost;
        }
    };
    findPool(level);
    // 若溪床横移，尝试邻近低点。湖面始终使用整座湖的统一水位。
    bool lake=(mountain==1 && startZ-z<=74) || (mountain==3 && startZ-z<=70);
    if (!best.width && !lake)
    {
        float low=INFINITY;
        for (int i=1;i+1<int(bed.size());i++)
        {
            if (bed[i]!=noGround && bed[i]<bed[i-1] && bed[i]<=bed[i+1]) { low=fminf(low,bed[i]); }
        }
        if (std::isfinite(low)) { findPool(low+.48f); }
    }
    return best;
}

static void FitWater()
{
    river.clear();
    if (!HasMountainMesh()) { return; }
    int count=1+int((springDistance[mountain]-18)/waterStep);
    river.resize(count);
    std::vector<float> offsets(count),lakeOffsets;
    float lakeEnd=mountain==1?74.f:mountain==3?70.f:0.f;
    for (int i=0;i<count;i++)
    {
        float s=18+i*waterStep,z=startZ-s;
        auto& w=river[i];
        w=OriginalWaterAt(z,mountain);
        // 中间值使单块突起的石头、深坑不会把整段水面拉走。
        float delta[5];
        for (int j=0;j<5;j++)
        {
            float x=w.x+(j-2)*w.width*.45f;
            float y=BedHeight(x,z);
            delta[j]=y==noGround?0:y-Height(x,z,mountain);
        }
        std::sort(delta,delta+5);
        offsets[i]=fabsf(delta[2])<.12f?0:delta[2];
        if (s<=lakeEnd && w.width>6) { lakeOffsets.push_back(offsets[i]); }
    }
    std::sort(lakeOffsets.begin(),lakeOffsets.end());
    float lakeOffset=lakeOffsets.empty()?0:lakeOffsets[lakeOffsets.size()/2];
    for (int i=0;i<count;i++)
    {
        float s=18+i*waterStep,z=startZ-s;
        auto& w=river[i];
        float level=w.level+(s<=lakeEnd?lakeOffset:offsets[i]);
        // 原有水岸仍吻合时保留原轮廓，尤其是瀑布和芦苇泥洲。
        bool fits=true;
        for (float side:{-1.f,1.f})
        {
            float y=BedHeight(w.x+side*(w.width+1.25f),z);
            if (y<level || y>level+1.8f) { fits=false; }
        }
        // 不能只看两岸。水下新挖的天坑、穿过湖心的山脊也必须截断水面。
        for (float dx=-w.width;fits && dx<=w.width;dx+=.5f)
        {
            float h=BedHeight(w.x+dx,z);
            if (h==noGround || h<level-6 || h>level+.75f) { fits=false; }
        }
        float center=BedHeight(w.x,z);
        if (fits && center>level-2.f && center<level+(w.marsh>.4f?.35f:0.f)) { w.level=level; }
        else { w=FitBanks(z,w,level); }
        if (i && w.width && river[i-1].width)
        {
            const auto& last=river[i-1];
            // 不跨断谷连接两个孤立池塘，也不让上游出现明显倒流。
            if (fabsf(w.x-last.x)>fminf(3.f,w.width+last.width) || w.level<last.level-.28f ||
                w.level>last.level+4.f) { w={}; }
            else { w.level=fmaxf(w.level,last.level); }
        }
    }
    for (int i=0;i<count;i++)
    {
        if ((!i || !river[i-1].width) && (i+1==count || !river[i+1].width)) { river[i]={}; }
    }
}

bool NearBuilding(float x,float z,float margin)
{
    auto nearSite=[&](Vector3 p,float w,float d)
    {
        return p.y!=noGround && fabsf(x-p.x)<w+margin && fabsf(z-p.z)<d+margin;
    };
    return nearSite(mapStation,3.6f,3.1f) || nearSite(mapHouse,3.f,2.4f) ||
           nearSite(mapCamp,1.5f,1.8f) || (mountain==1 && nearSite(lakeHut,3.5f,3.2f));
}

// 先试原址，再逐圈找空地。以整块地基的高差评估，不能只看中心点。
static Vector3 BuildingSite(float x,float z,float w,float d,float radius)
{
    Vector3 best{x,noGround,z};
    float score=INFINITY;
    for (float r=0;r<=radius;r+=2)
    {
        int directions=r==0?1:24;
        for (int i=0;i<directions;i++)
        {
            float px=x+r*cosf(i*2*PI/directions),pz=z+r*sinf(i*2*PI/directions);
            if (hypotf(px,pz-startZ)<w+2 || hypotf(px-summitPoint.x,pz-summitPoint.z)<w+4 ||
                NearBuilding(px,pz,w+.7f)) { continue; }
            float low=INFINITY,high=-INFINITY;
            bool ok=true;
            for (int j=-2;j<=2 && ok;j++)
            {
                for (int k=-2;k<=2;k++)
                {
                    float tx=px+w*j*.5f,tz=pz+d*k*.5f;
                    float y=HasMountainMesh()?BedHeight(tx,tz):Height(tx,tz);
                    low=fminf(low,y); high=fmaxf(high,y);
                    if (y<-55 || high-low>2.1f || InWater(tx,tz,.4f)) { ok=false; break; }
                }
            }
            if (!ok || !MeshClear(px,pz,high,w,5.5f)) { continue; }
            float cost=high-low+r*.065f;
            if (cost<score) { score=cost; best={px,high,pz}; }
        }
        if (score<.32f || score<r*.065f) { break; }
    }
    return best;
}

void FitLandscapeSites()
{
    float end=WorldZ(-106);
    summitPoint=FindMeshSummit({Trail(end),Height(Trail(end),end),end});
    baseElevation=Height(Trail(startZ),startZ);
    if (baseElevation==noGround) { baseElevation=0; }
    FitWater();
    mapStation=mapCamp=mapHouse=lakeHut={0,noGround,0};
    mapStation=BuildingSite(-7,CampZ()-4,2.7f,2.45f,14);
    float hz=WorldZ(-98),cz=WorldZ(-46);
    mapHouse=BuildingSite(Trail(hz)+4,hz,2.56f,1.95f,32);
    mapCamp=BuildingSite(Trail(cz)-3.1f,cz,1.23f,1.57f,24);
    if (mountain==1) { lakeHut=BuildingSite(7,startZ-55,2.65f,2.4f,20); }
    TraceLog(LOG_INFO,"Summit (%.2f, %.2f, %.2f)",summitPoint.x,summitPoint.y,summitPoint.z);
}
