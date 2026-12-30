#include "Wind.h"
#include "Landscape.h"
#include "Settings.h"
#include "raymath.h"
#include "rlgl.h"
#include <algorithm>
#include <cmath>
#include <vector>

std::atomic<float> windLevel{.1f},walking{0};
std::atomic<float> brookGain{0};
std::atomic<float> fireGain{0};
std::atomic<bool> splash{false};
std::atomic<int> footstep{0};
std::atomic<bool> uiClick{false};
std::atomic<bool> cameraShutter{false};
// 草叶、振翅、奔逃、蝶翼共用环境音通道，回调只接收距离衰减后的强度。
static std::atomic<float> natureCue[6]{};
static std::atomic<float> flyLevel{0},gnatLevel{0},rockLevel{0},gustLevel{0};
void WildernessSound(float flies,float gnats,float rocks,float gust)
{
    flyLevel.store(flies);
    gnatLevel.store(gnats);
    rockLevel.store(rocks);
    gustLevel.store(gust);
}
void WildlifeSound(int type,float distance)
{
    natureCue[type].store(1-Smooth(.8f,type>=4?24.f:9.f,distance));
}
// 回调线程只读各声道的原子音量，避免应用设置时读取到修改中的结构体。
std::atomic<float> windGain{1},stepGain{1},breathGain{1},clickGain{1};

// 用不同频段的噪声模拟阵风、踏雪和呼吸，回调只读取主线程的强度参数。
void WindAudio(void *data,unsigned frames)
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
    float fire=fireGain.load();
    static float fireVolume=0,pop=0;
    // 只在音频块开始时读取主线程的距离衰减。缓慢追随响度，进出水岸和暂停时不爆音。
    float fly=flyLevel.load(),gnat=gnatLevel.load(),rock=rockLevel.load(),gust=gustLevel.load();
    static float callTime=1,callPhase=0,callVol=0;
    static bool birdCall=false;
    float chirp=natureCue[4].exchange(0),croak=natureCue[5].exchange(0);
    if (chirp+croak>0)
    {
        birdCall=chirp>croak;
        callVol=fmaxf(chirp,croak);
        callTime=callPhase=0;
    }
    static float flyVol=0,gnatVol=0,rockVol=0,gustVol=0,low=0;
    static float flyPhase=0,gnatPhase=0,waver=0;
    if (splash.exchange(false)) { waterStep=1; }
    if (uiClick.exchange(false)) { click=1; }
    constexpr int shutterLength=44100*180/1000;
    static int shutterSample=shutterLength;
    if (cameraShutter.exchange(false)) { shutterSample=0; }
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
        // 单反的反光镜抬起、帘幕滑过和回弹，约 180 毫秒。只响应本机快门。
        if (shutterSample<shutterLength)
        {
            float t=shutterSample++/44100.f;
            float lift=expf(-t*92);
            float curtain=t<.014f?0:expf(-135*(t-.014f));
            float reset=t<.071f?0:expf(-66*(t-.071f));
            float latch=t<.086f?0:expf(-148*(t-.086f));
            tap+=(hiss-air)*(.74f*lift+.59f*reset)+(n-hiss)*(.36f*curtain+.23f*latch);
            tap+=(air-bass)*(.57f*lift+.78f*reset)+.105f*lift*sinf(2*PI*318*t)
                 +.085f*reset*sinf(2*PI*209*(t-.071f));
        }
        beat+=.00113f;
        if (beat>2*PI) { beat-=2*PI; }
        float leaves=(hiss-air)*(.155f*rustle+.05f*wings);
        float pulse=1-fabsf(beat-PI)/PI;
        float scramble=(bass*1.4f+air*.36f)*scurry*pulse*pulse*pulse*pulse;
        float flap=(air-bass)*flutter*(.14f+.48f*pulse*pulse);
        // 水岸的高频细流和涉水声随距离渐变，沿用环境与脚步音量。
        brook+=(nearby-brook)*.00032f;
        float stream=(air-bass)*brook*(.18f+.085f*pulse)+.018f*(hiss-air)*brook;
        // 同房只混合一层近处火声。短促的爆裂声随添柴增强，离开火堆逐渐淡出。
        fireVolume+=(fire-fireVolume)*.0004f;
        if (fireVolume>.0001f)
        {
            if (seed<520000u) { pop=.2f+.36f*pulse; }
            pop*=.992f;
            stream+=fireVolume*((air-bass)*.14f+(n-hiss)*(.016f+pop));
        }
        flyVol+=(fly-flyVol)*.00053f;
        gnatVol+=(gnat-gnatVol)*.00061f;
        rockVol+=(rock-rockVol)*.0014f;
        gustVol+=(gust-gustVol)*.00036f;
        float buzz=0;
        if (flyVol+gnatVol>.0001f)
        {
            // 低频振翅叠一层泛音，细蚊声有轻微变调，两种飞虫各自间歇掠过。
            constexpr float tick=2*PI/44100.f;
            waver+=tick*3.16f;
            if (waver>=2*PI) { waver-=2*PI; }
            float flutterPitch=sinf(waver+.62f*sinf(beat));
            flyPhase+=tick*(173+16*flutterPitch+8*pulse);
            gnatPhase+=tick*(468+37*sinf(beat)+16*flutterPitch);
            if (flyPhase>=2*PI) { flyPhase-=2*PI; }
            if (gnatPhase>=2*PI) { gnatPhase-=2*PI; }
            buzz=(sinf(flyPhase)+.44f*sinf(2*flyPhase+.13f))*flyVol*(.023f+.009f*pulse);
            buzz+=sinf(gnatPhase)*gnatVol*(.013f+.004f*flutterPitch);
        }
        low+=(n-low)*.0052f;
        float surge=rockVol*(low*2.3f+(hiss-air)*.18f*pulse)+gustVol*((air-bass)*.28f+hiss*.047f);
        // 林鸟短促滑音，水蛙低沉颤音。空闲时跳过合成。
        if (callTime<.47f)
        {
            float t=callTime;
            float f=birdCall?2020+810*sinf(18*t)+104*sinf(99*t):287+33*sinf(17*t)+9*n;
            callPhase+=f*(2*PI/44100.f);
            if (callPhase>2*PI) { callPhase-=2*PI; }
            float envelope=Smooth(0,.022f,t)*(1-Smooth(.29f,.47f,t));
            if (birdCall) { envelope*=1-Smooth(.071f,.098f,t)+.62f*Smooth(.19f,.217f,t); }
            else { envelope*=.52f+.46f*sinf(157*t); }
            float voice=sinf(callPhase)+(birdCall?.09f:.72f)*sinf(2*callPhase);
            buzz+=voice*envelope*callVol*(birdCall?.025f:.041f);
            callTime+=1/44100.f;
        }
        float splatter=(air+.21f*hiss)*waterStep;
        waterStep*=.99964f;
        rustle*=.99969f; flutter*=.99988f; scurry*=.99986f; wings*=.99953f;
        out[i]=Clamp((bass*1.65f+air*.24f)*volume*env+crunch*feet+tap*buttons+
            (leaves+flap+scramble+stream+buzz+surge)*env+splatter*feet+
            (hiss-air)*breath*breath*(.026f+.12f*move)*breathing,-.97f,.97f);
    }
}

Texture2D FlakeTexture()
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
int Snowfall(Camera3D cam,Texture2D tex,float time,float dt,float wind,float fog,float amount,float daylight,int& sceneTriangles,bool fromTripod)
{
    amount*=settings.particles*.01f;
    if (amount<=0) { return 0; }
    int quads=0;
    static std::vector<Vector3> flakes;
    static Vector3 playerCenter=cam.position;
    const Vector3 center=cam.position;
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
    // 小窗只读取同一批雪粒，不改变主视角的粒子中心或推进第二次风雪。
    Vector3 shift=center-playerCenter;
    if (!fromTripod) { playerCenter=center; }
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
            // 原来横移镜头会拖着整片雪烟走。现在风决定位置，镜头只选最近的重复区块。
            // float x=center.x-10+age*20+Hash(row,i/26)*4;
            float x=age*20+Hash(row,i/26)*4;
            x+=24*floorf((center.x-x)/24+.5f);
            float opacity=amount*wind*.19f*sinf(age*PI)*(1-Smooth(18,29,fabsf(z-center.z)));
            opacity*=1-Smooth(8,12,fabsf(x-center.x));
            if (opacity<=0) { continue; }
            Vector3 spot{x,Height(x,z)+age*.64f,z};
            Vector3 extent{3.75f,3.75f,3.75f};
            // if (opacity<=0 || !InFrustum({spot-extent,spot+extent})) { continue; } // 已在采样地形前排除透明雪烟。
            if (!InFrustum({spot-extent,spot+extent})) { continue; }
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
        Vector3 p=flakes[i];
        float scale=.55f+(i%19)*.05f;
        p+=flow*(dt*scale)-shift;
        p.y+=sinf(time*2+i)*dt*.42f;
        p.x-=32*floorf((p.x+16)/32);
        p.y-=18*floorf((p.y+9)/18);
        p.z-=32*floorf((p.z+16)/32);
        if (!fromTripod) { flakes[i]=p; }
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
