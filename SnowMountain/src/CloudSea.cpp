#include "MountainScene.h"
#include "Landscape.h"
#include "RenderStats.h"
#include "Settings.h"
#include "raymath.h"
#include "rlgl.h"
#include "external/glad.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

// 云层参数按实测营地到峰旗的高差取值，雕刻过的 OBJ 也能穿云。
void CloudSea::Update(float seconds,Vector3 front,float daylight,int realm,int room)
{
    if (!noise) { return; }
    struct Climate { float level,thickness,spanX,spanZ,windX,windZ,cover; };
    static constexpr Climate mountains[]={
        {.32f,.115f,310,430, .50f, .21f, .035f}, // 雾杉峰，低处的碎云
        {.48f,.130f,535,485, .88f,-.28f, .075f}, // 银脊山，宽阔的云毯
        {.42f,.160f,245,530,-.47f,1.08f,-.01f}, // 星落峰，顺峡谷流动
        {.36f,.095f,480,360,-.33f,-.22f, .03f}, // 沉月岭，浅薄的湖雾
        {.57f,.150f,690,410,1.58f, .46f, .06f}  // 天穹峰，刃脊下的高云
    };
    const auto& c=mountains[mountain];
    float rise=fmaxf(8.f,summitPoint.y-baseElevation);
    float seed=realm*1.73f+room*2.39f+mountain*3.17f;
    float tide=sinf(seconds*.034f+seed);
    float night=1-daylight;
    overcast=front.x;
    float center=c.level+.045f*tide-.055f*front.y-.027f*night;
    float halfHeight=rise*c.thickness*(.85f+.34f*overcast+.12f*front.y);
    float cover=c.cover+.19f*overcast+.05f*night+.075f*sinf(seconds*.049f+seed*.7f);
    // x 是云层中心，y 是半厚度，z 是云量偏移，w 是单位距离消光系数。
    layer={baseElevation+rise*center,halfHeight,cover,(2.55f+1.25f*front.y)/halfHeight};
    // 直接从房间时钟求风的位移。新加入的客户端无需从 0 积分，天气换挡也不会跳动。
    // 五段天气各 26 秒，风雪时段的云移得更快，跨周期速度保持连续。
    float drift=seconds+9.f*sinf((seconds-91.f)*(2*PI/130.f))+2.f*sinf(seconds*.052f+seed);
    // 细节层每八个大周期才重复，并沿竖向缓慢翻卷，避免整片云保持固定形状平移。
    flow={fmodf(drift*c.windX/c.spanX+seed*.37f,8.f),
          fmodf(drift*c.windZ/c.spanZ+seed*.53f,8.f),1.f/c.spanX,1.f/c.spanZ};
    billow=fmodf(drift*.003f+seed*.13f,1.f);
}

// 相同的可平铺体纹理只生成一次，独立种子不改变树木、岩石或动物的随机序列。
static constexpr int side=64;
static std::vector<unsigned char> MakeCloudNoise()
{
    std::vector<unsigned char> grid(side*side*side),data(grid.size());
    std::uint32_t random=0x8df93b73u;
    for (auto& v:grid)
    {
        random=random*1664525u+1013904223u;
        v=static_cast<unsigned char>(random>>24);
    }
    auto blend=[](float a,float b,float t){ return a+(b-a)*t; };
    for (int z=0;z<side;++z)
    for (int y=0;y<side;++y)
    for (int x=0;x<side;++x)
    {
        float value=0,weight=.52f;
        for (int step=16;step>=2;step/=2)
        {
            int mask=side/step-1;
            auto at=[&](int i,int j,int k){
                return grid[((k&mask)*side+(j&mask))*side+(i&mask)];
            };
            auto fraction=[&](int i){
                float t=float(i%step)/step;
                return t*t*(3-2*t);
            };
            int i=x/step,j=y/step,k=z/step;
            float fx=fraction(x),fy=fraction(y);
            auto slice=[&](int h){
                return blend(blend(at(i,j,h),at(i+1,j,h),fx),
                             blend(at(i,j+1,h),at(i+1,j+1,h),fx),fy);
            };
            value+=weight*blend(slice(k),slice(k+1),fraction(z));
            weight*=.54f;
        }
        data[(z*side+y)*side+x]=static_cast<unsigned char>(fminf(value,255));
    }
    return data;
}

void CloudSea::Load(Shader volumeShader,Shader resolveShader)
{
    volume=volumeShader;
    resolve=resolveShader;
    if (!IsShaderValid(volume) || !IsShaderValid(resolve) ||
        volume.id==rlGetShaderIdDefault() || resolve.id==rlGetShaderIdDefault())
    {
        TraceLog(LOG_WARNING,"Cloud sea unavailable, keeping original sky");
        Release();
        return;
    }
    static const auto pixels=MakeCloudNoise();
    glGenTextures(1,&noise);
    glBindTexture(GL_TEXTURE_3D,noise);
    glTexImage3D(GL_TEXTURE_3D,0,GL_R8,side,side,side,0,GL_RED,GL_UNSIGNED_BYTE,pixels.data());
    glTexParameteri(GL_TEXTURE_3D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_3D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_3D,GL_TEXTURE_WRAP_S,GL_REPEAT);
    glTexParameteri(GL_TEXTURE_3D,GL_TEXTURE_WRAP_T,GL_REPEAT);
    glTexParameteri(GL_TEXTURE_3D,GL_TEXTURE_WRAP_R,GL_REPEAT);
    glGenerateMipmap(GL_TEXTURE_3D);
    glBindTexture(GL_TEXTURE_3D,0);
    glGenTextures(1,&depthCopy);
    glGenTextures(1,&field);
    glGenFramebuffers(1,&buffer);
}

void CloudSea::Release()
{
    if (volume.id) { UnloadShader(volume); }
    if (resolve.id) { UnloadShader(resolve); }
    if (buffer) { glDeleteFramebuffers(1,&buffer); }
    if (field) { glDeleteTextures(1,&field); }
    if (depthCopy) { glDeleteTextures(1,&depthCopy); }
    if (noise) { glDeleteTextures(1,&noise); }
    *this={};
}

static void CloudTexture(unsigned id,int w,int h,bool depth)
{
    glBindTexture(GL_TEXTURE_2D,id);
    glTexImage2D(GL_TEXTURE_2D,0,depth?GL_DEPTH_COMPONENT24:GL_RGBA16F,w,h,0,
        depth?GL_DEPTH_COMPONENT:GL_RGBA,depth?GL_UNSIGNED_INT:GL_HALF_FLOAT,nullptr);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
}

void CloudSea::Draw(Vector3 eye,Vector3 skySun,float daylight,unsigned vao)
{
    if (!noise || layer.y<=0 || !vao) { return; }
    Matrix rotation=rlGetMatrixModelview();
    rotation.m12=rotation.m13=rotation.m14=0;
    Matrix inverse=MatrixInvert(MatrixMultiply(rotation,rlGetMatrixProjection()));
    // 取四角视线的纵向极值。整片云海在视野外时连深度复制也跳过。
    float centerY=inverse.m9+inverse.m13;
    float extentY=fabsf(inverse.m1)+fabsf(inverse.m5);
    if ((eye.y>layer.x+layer.y && centerY>=extentY) ||
        (eye.y<layer.x-layer.y && centerY<=-extentY)) { return; }
    rlDrawRenderBatchActive();
    int viewport[4];
    glGetIntegerv(GL_VIEWPORT,viewport);
    int w=viewport[2],h=viewport[3];
    if (w<1 || h<1) { return; }
    unsigned target=rlGetActiveFramebuffer();
    // 小窗、全尺寸照片、动态分辨率共用缓冲，只在窗口变大时扩容。
    constexpr int maxW=800,maxH=450;
    float quality=fminf(1.f,settings.render*.01f*resolutionFactor);
    float scale=std::min({.5f,maxW*quality/w,maxH*quality/h});
    int cw=std::max(1,int(w*scale+.5f)),ch=std::max(1,int(h*scale+.5f));
    rlActiveTextureSlot(0);
    if (width<w || height<h)
    {
        width=std::max(width,w);
        height=std::max(height,h);
        CloudTexture(depthCopy,width,height,true);
        CloudTexture(field,std::min(maxW,(width+1)/2),std::min(maxH,(height+1)/2),false);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER,buffer);
        glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,field,0);
        if (glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)
        {
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER,target);
            glBindTexture(GL_TEXTURE_2D,0);
            TraceLog(LOG_WARNING,"Cloud framebuffer unavailable, keeping original sky");
            Release();
            return;
        }
    }
    else { glBindFramebuffer(GL_DRAW_FRAMEBUFFER,buffer); }

    // 只切换写入目标，读取目标仍是当前场景。深度全程留在 GPU，不回读到 CPU。
    glBindTexture(GL_TEXTURE_2D,depthCopy);
    glCopyTexSubImage2D(GL_TEXTURE_2D,0,0,0,viewport[0],viewport[1],w,h);
    auto bind=[&](Shader s){
        rlEnableShader(s.id);
        rlSetUniformMatrix(GetShaderLocation(s,"inverseSky"),inverse);
        glUniform4f(GetShaderLocation(s,"sizes"),float(w),float(h),float(cw),float(ch));
        glUniform2f(GetShaderLocation(s,"clipPlanes"),float(rlGetCullDistanceNear()),float(rlGetCullDistanceFar()));
        glUniform3f(GetShaderLocation(s,"eye"),eye.x,eye.y,eye.z);
        glUniform4f(GetShaderLocation(s,"layer"),layer.x,layer.y,layer.z,layer.w);
        glUniform1i(GetShaderLocation(s,"sceneDepth"),0);
    };
    rlDisableDepthTest();
    rlDisableDepthMask();
    rlDisableColorBlend();
    rlEnableVertexArray(vao);
    rlViewport(0,0,cw,ch);
    rlActiveTextureSlot(1);
    glBindTexture(GL_TEXTURE_3D,noise);
    bind(volume);
    glUniform1i(GetShaderLocation(volume,"cloudNoise"),1);
    glUniform4f(GetShaderLocation(volume,"flow"),flow.x,flow.y,flow.z,flow.w);
    glUniform1f(GetShaderLocation(volume,"billow"),billow);
    glUniform3f(GetShaderLocation(volume,"sun"),skySun.x,skySun.y,skySun.z);
    rlDrawVertexArray(0,3);
    glBindTexture(GL_TEXTURE_3D,0);

    // 第二遍按真实视口和每像素深度合成，避免树梢、人物和雪峰边缘漏云。
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,target);
    rlViewport(viewport[0],viewport[1],w,h);
    rlEnableColorBlend();
    glBlendFuncSeparate(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,GL_ZERO,GL_ONE);
    glBindTexture(GL_TEXTURE_2D,field);
    bind(resolve);
    glUniform1i(GetShaderLocation(resolve,"cloudField"),1);
    glUniform2f(GetShaderLocation(resolve,"origin"),float(viewport[0]),float(viewport[1]));
    glUniform3f(GetShaderLocation(resolve,"sun"),skySun.x,skySun.y,skySun.z);
    glUniform2f(GetShaderLocation(resolve,"light"),daylight,overcast);
    glUniform1i(GetShaderLocation(resolve,"mountainId"),mountain);
    rlDrawVertexArray(0,3);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glBindTexture(GL_TEXTURE_2D,0);
    rlActiveTextureSlot(0);
    glBindTexture(GL_TEXTURE_2D,0);
    rlDisableVertexArray();
    rlDisableShader();
    rlEnableDepthMask();
    rlEnableDepthTest();
}
