#pragma once
#include <atomic>
#include "Settings.h"
#include "rlgl.h"

static std::atomic<float> windLevel{.1f},walking{0};
static std::atomic<float> brookGain{0};
static std::atomic<bool> splash{false};
static std::atomic<int> footstep{0};
static std::atomic<bool> uiClick{false};
// 草叶、振翅、奔逃、蝶翼共用环境音通道，回调只接收距离衰减后的强度。
static std::atomic<float> natureCue[4]{};
static void WildlifeSound(int type,float distance)
{
    natureCue[type].store(1-Smooth(.8f,9.f,distance));
}
// 回调线程只读各声道的原子音量，避免应用设置时读取到修改中的结构体。
static std::atomic<float> windGain{1},stepGain{1},breathGain{1},clickGain{1};

// 用不同频段的噪声模拟阵风、踏雪和呼吸，回调只读取主线程的强度参数。
static void WindAudio(void *data,unsigned frames)
{
    static unsigned seed=87;
    static float bass=0,air=0,hiss=0,step=0,phase=0,volume=0;
    static int last=0;
    static float click=0;
    static float rustle=0,flutter=0,scurry=0,wings=0;
    float* cues[]={&rustle,&flutter,&scurry,&wings};
    for (int j=0;j<4;j++)
    {
        *cues[j]=fmaxf(*cues[j],natureCue[j].exchange(0));
        if (*cues[j]<.00001f) { *cues[j]=0; }
    }
    static float beat=0;
    static float brook=0,waterStep=0;
    float nearby=brookGain.load();
    if (splash.exchange(false)) { waterStep=1; }
    if (uiClick.exchange(false)) { click=1; }
    float *out=(float*)data;
    int count=footstep.load();
    if (last!=count) { last=count; step=1; }
    float wind=windLevel.load(),move=walking.load();
    float env=windGain.load(),feet=stepGain.load(),breathing=breathGain.load(),buttons=clickGain.load();
    for (unsigned i=0;i<frames;i++)
    {
        seed=seed*1664525u+1013904223u;
        float n=(seed>>8)*(2.f/16777216.f)-1;
        bass+=(n-bass)*.018f;
        air+=(n-air)*.092f;
        hiss+=(n-hiss)*.36f;
        volume+=(wind-volume)*.0002f;
        phase+=.000041f+move*.000019f;
        if (phase>2*PI) { phase-=2*PI; }
        float breath=fmaxf(0,sinf(phase));
        float crunch=step*(.42f*bass+.32f*air+.16f*n*fabsf(n));
        step*=.99968f;
        // 很短的机械按键声，与环境音共用音量。
        float tap=(hiss-air)*click*.37f;
        click*=.995f;
        beat+=.00113f;
        if (beat>2*PI) { beat-=2*PI; }
        float leaves=(hiss-air)*(.155f*rustle+.05f*wings);
        float pulse=1-fabsf(beat-PI)/PI;
        float scramble=(bass*1.4f+air*.36f)*scurry*pulse*pulse*pulse*pulse;
        float flap=(air-bass)*flutter*(.14f+.48f*pulse*pulse);
        // 水岸的高频细流和涉水声随距离渐变，沿用环境与脚步音量。
        brook+=(nearby-brook)*.00032f;
        float stream=(air-bass)*brook*(.18f+.085f*pulse)+.018f*(hiss-air)*brook;
        float splatter=(air+.21f*hiss)*waterStep;
        waterStep*=.99964f;
        rustle*=.99969f; flutter*=.99988f; scurry*=.99986f; wings*=.99953f;
        out[i]=Clamp((bass*1.65f+air*.24f)*volume*env+crunch*feet+tap*buttons+
            (leaves+flap+scramble+stream)*env+splatter*feet+
            (hiss-air)*breath*breath*(.026f+.12f*move)*breathing,-.97f,.97f);
    }
}

static Texture2D FlakeTexture()
{
    Image im=GenImageColor(64,64,BLANK);
    for (int y=0;y<64;y++)
    {
        for (int x=0;x<64;x++)
        {
            float d=hypotf(x-31.5f,y-31.5f)/32;
            ((Color*)im.data)[y*64+x]=Color{255,255,255,(unsigned char)(255*(1-Smooth(.05f,1,d)))};
        }
    }
    Texture2D tex=LoadTextureFromImage(im);
    UnloadImage(im);
    SetTextureFilter(tex,TEXTURE_FILTER_BILINEAR);
    return tex;
}

// 返回实际提交的风雪四边形数，包含低空雪烟和通过视野筛选的雪粒。
static int Snowfall(Camera3D cam,Texture2D tex,float time,float dt,float wind,float fog,float amount,float daylight,int& sceneTriangles)
{
    amount*=settings.particles*.01f;
    if (amount<=0) { return 0; }
    int quads=0;
    static std::vector<Vector3> flakes;
    static Vector3 center=cam.position;
    if (flakes.empty())
    {
        for (int i=0;i<16500;i++)
        {
            flakes.push_back({Random01()*32-16,Random01()*18-9,Random01()*32-16});
        }
    }
    Vector3 forward=Vector3Normalize(cam.target-cam.position);
    Vector3 right=Vector3Normalize(Vector3CrossProduct(forward,cam.up));
    Vector3 up=Vector3CrossProduct(right,forward);
    Vector3 flow{.96f+wind*11,-1.5f-wind*1.4f,.43f+wind*7};
    Vector3 shift=cam.position-center;
    center=cam.position;
    rlDisableDepthMask();
    rlDisableBackfaceCulling();
    // 沿山脊掠过的雪烟，贴着地面升起后消散，避免随视角一起转动。
    if (wind>.08f)
    {
        sceneTriangles+=156*2;
        for (int i=0;i<156;i++)
        {
            int row=int(floorf(center.z/2.4f))+i%26-13;
            float z=row*2.4f;
            float age=fmodf(time*.43f+1+Hash(row,i/26),1.f);
            // 侧坡也有吹雪，按相邻的地面区块生成。
            // float x=Trail(z)-10+age*20+Hash(row,i/26)*4;
            float x=center.x-10+age*20+Hash(row,i/26)*4;
            float opacity=amount*wind*.19f*sinf(age*PI)*(1-Smooth(18,29,fabsf(z-center.z)));
            Vector3 spot{x,Height(x,z)+age*.64f,z};
            Vector3 extent{3.75f,3.75f,3.75f};
            if (opacity<=0 || !InFrustum({spot-extent,spot+extent})) { continue; }
            quads++;
            DrawBillboardPro(cam,tex,{0,0,64,64},spot,cam.up,{7,1.15f+age},
                             {3.5f,.575f+age*.5f},0,Fade({229,241,252,255},opacity*(.32f+.68f*daylight)));
        }
    }
    rlSetTexture(tex.id);
    rlBegin(RL_QUADS);
    // 在相机周围循环雪粒，近景沿风向拉长，远景淡出。
    int total=std::min(int(flakes.size()),int((1550+wind*14600)*amount));
    // 雪烟在上面按筛选前的数量统计。
    // sceneTriangles+=2*(total+quads);
    sceneTriangles+=2*total;
    for (int i=0;i<total;i++)
    {
        Vector3& p=flakes[i];
        float scale=.55f+(i%19)*.05f;
        p+=flow*(dt*scale)-shift;
        p.y+=sinf(time*2+i)*dt*.42f;
        p.x-=32*floorf((p.x+16)/32);
        p.y-=18*floorf((p.y+9)/18);
        p.z-=32*floorf((p.z+16)/32);
        float depth=Vector3DotProduct(forward,p);
        // 原检查只覆盖左右方向，改用实际相机六个平面。
        // if (depth<.26f || fabsf(Vector3DotProduct(p,right))>depth*1.8f) { continue; }
        Vector3 c=center+p;
        // 16 米以外的雪粒已经完全透明，不再提交四边形。
        if (Vector3LengthSqr(p)>=256) { continue; }
        Vector3 extent{.18f,.18f,.18f};
        if (depth<.26f || !InFrustum({c-extent,c+extent})) { continue; }
        quads++;
        float fade=Smooth(.26f,1.3f,depth)*(1-Smooth(10,16,Vector3Length(p)));
        Vector3 a=right*(.027f*scale),b=up*(.029f*scale);
        Vector3 tail=flow*(.004f*scale);
        // Vector3 c=center+p; // 已提前计算用于剔除。
        rlColor4ub(244,250,255,(unsigned char)(fade*(145+fog*90)*(.39f+.61f*daylight)));
        auto vertex=[](float u,float v,Vector3 q){rlTexCoord2f(u,v);rlVertex3f(q.x,q.y,q.z);};
        vertex(0,0,c-a+b-tail); vertex(0,1,c-a-b+tail);
        vertex(1,1,c+a-b+tail); vertex(1,0,c+a+b-tail);
    }
    rlEnd();
    rlSetTexture(0);
    rlDrawRenderBatchActive();
    rlEnableBackfaceCulling();
    rlEnableDepthMask();
    return quads;
}
