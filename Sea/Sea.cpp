#include "Sea.h"
#include "SceneShader.h"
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

void Sea::Begin(Camera3D view,float time)
{
    camera=view;
    // 统计场景提交，包含水面、背景与不透明画面的合成四边形。
    calls=config.background ? 3 : 2;
    triangles=config.grid*config.grid*2+2+(config.background ? 1 : 0);
    vertices=config.grid*config.grid*6+4+(config.background ? 3 : 0);
    indices=6;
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
    ClearBackground(c.background ? SKYBLUE : Color{13,61,87,255});
    BeginMode3D(camera);
    rlDisableBackfaceCulling();
    if (config.background) { DrawSky(sky,vao); }
}

void Sea::IslandAt(Vector3 center,bool owned,float size)
{
    auto place=[&](Part part,Vector4 p)
    {
        DrawPart(models[part],center+Vector3{p.x,p.y,p.z}*size,p.w*size);
    };
    place(Sand,config.sand);
    place(Tower,config.tower);
    place(Palm,config.palmA);
    place(Palm,config.palmB);
    place(owned ? Flag : BlackFlag,config.flag);
}

Matrix Sea::ShipPose(float yaw,float pitch,float roll)
{
    return MatrixMultiply(MatrixMultiply(MatrixRotateZ(-roll),MatrixRotateX(-pitch)),MatrixRotateY(PI-yaw));
}

void Sea::ShipAt(Vector3 pos,float yaw,float pitch,float roll,bool enemy,bool fixedGun)
{
    Matrix pose=ShipPose(yaw,pitch,roll);
    auto place=[&](Part part,Vector4 local)
    {
        Model m=models[part];
        m.transform=pose;
        DrawPart(m,pos+Vector3Transform({local.x,local.y,local.z},pose),local.w);
    };
    place(enemy ? Pirate : Vessel,config.hull);
    if (fixedGun) { place(Cannon,config.gun); }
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
    // 群岛与海战共用世界网格，平移时重叠区域的采样点不变。
    float waterStep=c.waterStep;
    if (waterStep<0)
    {
        float distance=Vector3Distance(camera.position,camera.target);
        waterStep=fmaxf(12.f/224.f,2.f*distance/c.grid);
    }
    Vector2 origin;
    if (waterStep>0)
    {
        origin={roundf(camera.target.x/waterStep),roundf(camera.target.z/waterStep)};
    }
    else
    {
        origin={roundf(camera.target.x*224/12)*12/224,roundf(camera.target.z*224/12)*12/224};
    }
    Uniform(water,"waterStep",waterStep);
    int environment=c.background ? 1 : 0;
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
    if (c.wire) { rlEnableWireMode(); }
    rlDrawVertexArray(0,c.grid*c.grid*6);
    if (c.wire) { rlDisableWireMode(); }
    rlDisableVertexArray();
    rlDisableTexture();
    rlDisableShader();
    rlEnableBackfaceCulling();
    EndMode3D();
}

void Sea::DrawPart(Model m,Vector3 pos,float scale)
{
    calls+=m.meshCount;
    for (int i=0;i<m.meshCount;++i)
    {
        auto& mesh=m.meshes[i];
        vertices+=mesh.vertexCount;
        triangles+=mesh.triangleCount;
        if (mesh.indices) { indices+=mesh.triangleCount*3; }
    }
    DrawModel(m,pos,scale,WHITE);
}
