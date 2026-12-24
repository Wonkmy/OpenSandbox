#include "Sea.h"
#include "raymath.h"
#include "rlgl.h"
#include <cmath>
#include <string>

float WaveHeight(Vector2 p,float time,const SeaConfig& sea)
{
    // 与 Water.vert 同步，浮力只跟随四道主浪。
    auto swell = [&](float offset,float ratio,float weight,float phase)
    {
        float a=sea.angle+offset;
        float k=2*PI/fmaxf(.32f,sea.wavelength*ratio);
        return sea.amplitude*weight*sinf(k*(p.x*cosf(a)+p.y*sinf(a))-sqrtf(9.81f*k)*time+phase);
    };
    return swell(0,1,.42f,0)+swell(.52f,.71f,.24f,1.7f)
         + swell(-.68f,.46f,.15f,4.1f)+swell(1.24f,.29f,.1f*sea.detail,2.2f);
}

static std::string Read(const std::string& path)
{
    char* data=LoadFileText(path.c_str());
    if (!data) { return {}; }
    std::string text(data);
    UnloadFileText(data);
    return text;
}

static Shader Program(const std::string& name)
{
    std::string path="Sea/Shaders/"+name;
    auto vs=Read(path+".vert"), fs=Read(path+".frag");
    const std::string include="#include \"Environment.glsl\"";
    auto at=fs.find(include);
    if (at==std::string::npos || vs.empty()) { return {}; }
    fs.replace(at,include.size(),Read("Sea/Shaders/Environment.glsl"));
    return LoadShaderFromMemory(vs.c_str(),fs.c_str());
}

bool Sea::Load()
{
    material=Program("Material");
    water=Program("Water");
    sky=Program("Sky");
    for (Shader s : {material,water,sky})
    {
        if (!s.id || s.id==rlGetShaderIdDefault()) { return false; }
        // 未使用的立方体贴图也不能与二维纹理共用同一个采样单元。
        int unit=7;
        SetShaderValue(s,GetShaderLocation(s,"skyCube"),&unit,SHADER_UNIFORM_INT);
    }
    vao=rlLoadVertexArray();
    const char* names[]={"ship-medium","ship-pirate-medium","cannon","cannon-ball",
        "patch-sand-foliage","tower-complete-small","palm-bend","flag-high","flag-pirate-high"};
    for (int i=0;i<Count;++i)
    {
        std::string path=std::string("Sea/Assets/")+names[i]+".obj";
        Model& m=models[i]=LoadModel(path.c_str());
        if (!IsModelValid(m)) { return false; }
        for (int j=0;j<m.materialCount;++j)
        {
            m.materials[j].shader=material;
            auto& tex=m.materials[j].maps[MATERIAL_MAP_DIFFUSE].texture;
            if (tex.id==rlGetTextureIdDefault() || !tex.id) { tex=LoadTexture("Sea/Assets/Textures/colormap.png"); }
            SetTextureFilter(tex,TEXTURE_FILTER_POINT);
        }
    }
    return vao!=0;
}

void Sea::Unload()
{
    for (Model& m : models)
    {
        for (int j=0;j<m.materialCount;++j)
        {
            Texture tex=m.materials[j].maps[MATERIAL_MAP_DIFFUSE].texture;
            if (tex.id!=rlGetTextureIdDefault()) { UnloadTexture(tex); }
        }
        UnloadModel(m);
    }
    if (scene.id) { UnloadRenderTexture(scene); }
    rlUnloadVertexArray(vao);
    for (Shader s : {material,water,sky})
    {
        if (s.id && s.id!=rlGetShaderIdDefault()) { UnloadShader(s); }
    }
}

static void Uniform(Shader s,const char* key,float v)
{
    SetShaderValue(s,GetShaderLocation(s,key),&v,SHADER_UNIFORM_FLOAT);
}

void Sea::Begin(Camera3D view,float time)
{
    camera=view;
    const int w=GetScreenWidth(),h=GetScreenHeight();
    // 用可采样深度纹理代替默认的深度缓冲，供接触泡沫和浅水吸收使用。
    if (scene.texture.width!=w || scene.texture.height!=h)
    {
        if (scene.id) { UnloadRenderTexture(scene); }
        scene.id=rlLoadFramebuffer();
        int format=PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
        scene.texture={rlLoadTexture(nullptr,w,h,format,1),w,h,1,format};
        scene.depth={rlLoadTextureDepth(w,h,false),w,h,1,19};
        rlFramebufferAttach(scene.id,scene.texture.id,RL_ATTACHMENT_COLOR_CHANNEL0,RL_ATTACHMENT_TEXTURE2D,0);
        rlFramebufferAttach(scene.id,scene.depth.id,RL_ATTACHMENT_DEPTH,RL_ATTACHMENT_TEXTURE2D,0);
    }
    const auto& c=config;
    float az=c.azimuth*DEG2RAD,el=c.elevation*DEG2RAD;
    Vector3 sun{sinf(az)*cosf(el),sinf(el),cosf(az)*cosf(el)};
    Vector2 drift=Vector2Scale(c.drift,time);
    for (Shader s : {sky,water,material})
    {
        SetShaderValue(s,GetShaderLocation(s,"sun"),&sun,SHADER_UNIFORM_VEC3);
        SetShaderValue(s,GetShaderLocation(s,"sky"),&c.sky,SHADER_UNIFORM_VEC3);
        SetShaderValue(s,GetShaderLocation(s,"cloudOffset"),&drift,SHADER_UNIFORM_VEC2);
        Uniform(s,"ambient",c.ambient);
        Uniform(s,"sunlight",c.sunlight);
        Uniform(s,"clouds",c.clouds);
    }
    rlSetClipPlanes(c.nearClip,c.farClip);
    BeginTextureMode(scene);
    ClearBackground(SKYBLUE);
    BeginMode3D(camera);
    rlDisableBackfaceCulling();
    Matrix rotation=rlGetMatrixModelview();
    rotation.m12=rotation.m13=rotation.m14=0;
    Matrix inverse=MatrixInvert(MatrixMultiply(rotation,rlGetMatrixProjection()));
    SetShaderValueMatrix(sky,GetShaderLocation(sky,"inverseSky"),inverse);
    rlDisableDepthMask();
    rlEnableShader(sky.id);
    rlEnableVertexArray(vao);
    rlDrawVertexArray(0,3);
    rlDisableVertexArray();
    rlDisableShader();
    rlEnableDepthMask();
}

void Sea::IslandAt(Vector3 center,bool owned,float size)
{
    auto place=[&](Part part,Vector4 p)
    {
        DrawModel(models[part],center+Vector3{p.x,p.y,p.z}*size,p.w*size,WHITE);
    };
    place(Sand,config.sand);
    place(Tower,config.tower);
    place(Palm,config.palmA);
    place(Palm,config.palmB);
    place(owned ? Flag : BlackFlag,config.flag);
}

void Sea::ShipAt(Vector3 pos,float yaw,float pitch,float roll,bool enemy)
{
    // 船身以水线为支点，甲板炮使用同一姿态。
    Matrix pose=MatrixMultiply(MatrixMultiply(MatrixRotateZ(-roll),MatrixRotateX(-pitch)),MatrixRotateY(PI-yaw));
    auto place=[&](Part part,Vector4 local)
    {
        Model m=models[part];
        m.transform=pose;
        DrawModel(m,pos+Vector3Transform({local.x,local.y,local.z},pose),local.w,WHITE);
    };
    place(enemy ? Pirate : Vessel,config.hull);
    place(Cannon,config.gun);
}

void Sea::End(float time,Vector4 wake,float speed)
{
    EndMode3D();
    EndTextureMode();
    float w=float(scene.texture.width),h=float(scene.texture.height);
    DrawTextureRec(scene.texture,{0,0,w,-h},{0,0},WHITE);
    BeginMode3D(camera);
    Matrix proj=rlGetMatrixProjection();
    SetShaderValueMatrix(water,GetShaderLocation(water,"vp"),MatrixMultiply(rlGetMatrixModelview(),proj));
    const auto& c=config;
    Vector2 clip{c.nearClip,c.farClip};
    Vector2 origin{roundf(camera.target.x*224/12)*12/224,roundf(camera.target.z*224/12)*12/224};
    int environment=1;
    SetShaderValue(water,GetShaderLocation(water,"environment"),&environment,SHADER_UNIFORM_INT);
    SetShaderValue(water,GetShaderLocation(water,"grid"),&c.grid,SHADER_UNIFORM_INT);
    SetShaderValue(water,GetShaderLocation(water,"clipPlanes"),&clip,SHADER_UNIFORM_VEC2);
    SetShaderValue(water,GetShaderLocation(water,"origin"),&origin,SHADER_UNIFORM_VEC2);
    SetShaderValue(water,GetShaderLocation(water,"eye"),&camera.position,SHADER_UNIFORM_VEC3);
    SetShaderValue(water,GetShaderLocation(water,"wake"),&wake,SHADER_UNIFORM_VEC4);
    SetShaderValue(water,GetShaderLocation(water,"base"),&c.base,SHADER_UNIFORM_VEC3);
    SetShaderValue(water,GetShaderLocation(water,"crest"),&c.crest,SHADER_UNIFORM_VEC3);
    Uniform(water,"speed",speed);
    Uniform(water,"time",time);
    Uniform(water,"pixelFocal",.5f*h*proj.m5);
    Uniform(water,"amplitude",c.amplitude);
    Uniform(water,"wavelength",c.wavelength);
    Uniform(water,"angle",c.angle);
    Uniform(water,"detail",c.detail);
    Uniform(water,"steepness",c.steepness);
    Uniform(water,"roughness",c.roughness);
    Uniform(water,"ripples",c.ripples);
    Uniform(water,"scale",c.scale);
    Uniform(water,"depth",c.depth);
    Uniform(water,"absorption",c.absorption);
    Uniform(water,"ior",c.ior);
    Uniform(water,"reflection",c.reflection);
    Uniform(water,"caustics",c.caustics);
    Uniform(water,"foam",c.foam);
    Uniform(water,"threshold",c.threshold);
    Uniform(water,"foamScale",c.foamScale);
    Uniform(water,"shore",c.shore);
    rlEnableShader(water.id);
    rlActiveTextureSlot(0);
    rlEnableTexture(scene.depth.id);
    rlEnableVertexArray(vao);
    rlDrawVertexArray(0,c.grid*c.grid*6);
    rlDisableVertexArray();
    rlDisableTexture();
    rlDisableShader();
    rlEnableBackfaceCulling();
    EndMode3D();
}
