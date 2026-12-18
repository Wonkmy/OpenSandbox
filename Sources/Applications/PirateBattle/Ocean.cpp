#include "Battle.h"
#include <glm/gtc/matrix_transform.hpp>
#include <cmath>

using namespace OpenSandbox;
using glm::vec2;
using glm::vec3;
using Stage = Render::StatsPanel;

Battle::Battle()
{
    Render::LoadProgram(water, PIRATE_DIR "Shaders/Water.vert", PIRATE_DIR "Shaders/Water.frag");
    Render::LoadMaterialProgram(material);
    const std::filesystem::path assets = PIRATE_DIR "Assets";
    vessel.Load(assets / "ship-medium.obj");
    pirate.Load(assets / "ship-pirate-medium.obj");
    cannon.Load(assets / "cannon.obj");
    ball.Load(assets / "cannon-ball.obj");
    island.Load(assets / "patch-sand-foliage.obj");
    tower.Load(assets / "tower-complete-small.obj");
    palm.Load(assets / "palm-bend.obj");
    flag.Load(assets / "flag-high.obj");
    blackFlag.Load(assets / "flag-pirate-high.obj");
    sky.settings.elevation = 52;
    sky.settings.azimuth = 52;
    sky.settings.ambient = 1.32f;
    Reset();
}

static glm::mat4 Place(vec2 p, float h)
{
    return glm::translate(glm::mat4(1), vec3(p.x,h,p.y));
}

void Battle::Draw(int width, int height)
{
    driver.SetViewport(0,0,width,height);
    driver.Clear(true,true,false,glm::vec4(0.05f,0.24f,0.34f,1));
    stats.Mark(Stage::Clear);
    // 相机只跟随水平位置，船体摇晃不会传给镜头。画面上方始终向北。
    const vec3 center(player.pos.x, 0, player.pos.y);
    const vec3 eye = center + vec3(0,19,15);
    auto view = glm::lookAt(eye,center,vec3(0,1,0));
    auto projection = glm::perspective(glm::radians(54.f), float(width)/height, 0.1f, 110.f);
    vp = projection * view;
    sky.settings.cloudOffset = vec2(0.012f,0.006f)*time;
    stats.Mark(Stage::Camera);

    auto state = driver.CreatePipelineState();
    state.Culling = false;
    state.DepthTest = true;
    material.Bind();
    sky.Apply(material);
    material.SetUniform("vp",vp);
    material.SetUniform("eye",eye);
    auto draw = [&](const Render::Mesh& mesh, glm::mat4 transform, float scale)
    {
        material.SetUniform("model",glm::scale(transform,vec3(scale)));
        mesh.Draw(driver,state,&material);
    };
    for (const auto& b : bases)
    {
        draw(island,Place(b.pos,-0.26f),1.36f);
        draw(tower,Place(b.pos,0.24f),0.61f);
        draw(palm,Place(b.pos + vec2(-2,0.6f),0.16f),0.84f);
        draw(palm,Place(b.pos + vec2(2,-1),0.18f),0.63f);
        draw(b.owned ? flag : blackFlag,Place(b.pos + vec2(1.6f,1.3f),0.14f),0.9f);
    }
    auto drawShip = [&](const Ship& s, const Render::Mesh& mesh)
    {
        if (s.hp <= 0)
        {
            return;
        }
        // Kenney 船头沿本地 +Z，绕水线旋转，火炮跟随甲板。
        auto pose = glm::rotate(Place(s.pos,s.height),3.14159265f-s.yaw,vec3(0,1,0));
        pose = glm::rotate(pose,-s.pitch,vec3(1,0,0));
        pose = glm::rotate(pose,-s.roll,vec3(0,0,1));
        draw(mesh,glm::translate(pose,vec3(0,-0.4f,0)),0.36f);
        draw(cannon,glm::translate(pose,vec3(0,0.55f,1.45f)),0.5f);
    };
    drawShip(player,vessel);
    for (const auto& s : enemies)
    {
        drawShip(s,pirate);
    }
    for (const auto& shot : shots)
    {
        float t = shot.age/rules.shotLifetime;
        draw(ball,Place(shot.pos,shot.height*(1-t)+4.f*t*(1-t)),0.61f);
    }
    material.Unbind();
    stats.Mark(Stage::Models);
    depth.Capture(0,0,width,height);
    stats.Mark(Stage::Depth);
    DrawOcean(width,height,eye,projection);
    stats.Mark(Stage::Surface);
    sky.DrawSky(driver,view,projection);
    stats.Mark(Stage::Sky);
    Hud();
    stats.Mark(Stage::UI);
}

void Battle::DrawOcean(int width, int height, const vec3& eye, const glm::mat4& projection)
{
    constexpr int grid = 352;
    depth.Texture().Bind(0);
    water.Bind();
    sky.Apply(water);
    water.SetUniform("vp",vp);
    water.SetUniform("eye",eye);
    water.SetUniform("grid",grid);
    // 高精度区跟随玩家，以整格移动，波形始终按世界坐标采样。
    water.SetUniform("origin",glm::round(player.pos*(224.f/12.f))*(12.f/224.f));
    water.SetUniform("time",time);
    water.SetUniform("amplitude",0.62f);
    water.SetUniform("wavelength",7.5f);
    water.SetUniform("angle",0.48f);
    water.SetUniform("detail",1.f);
    water.SetUniform("steepness",0.5f);
    water.SetUniform("environment",1);
    water.SetUniform("roughness",0.095f);
    water.SetUniform("ripples",0.115f);
    water.SetUniform("scale",0.7f);
    water.SetUniform("depth",2.1f);
    water.SetUniform("absorption",0.85f);
    water.SetUniform("ior",1.333f);
    water.SetUniform("reflection",0.85f);
    water.SetUniform("caustics",0.35f);
    water.SetUniform("foam",0.95f);
    water.SetUniform("threshold",0.33f);
    water.SetUniform("foamScale",0.68f);
    water.SetUniform("shore",0.48f);
    water.SetUniform("viewportLeft",0);
    water.SetUniform("clipPlanes",vec2(0.1f,110.f));
    water.SetUniform("pixelFocal",0.5f * height * projection[1][1]);
    water.SetUniform("base",vec3(0.015f,0.22f,0.34f));
    water.SetUniform("crest",vec3(0.24f,0.84f,0.76f));
    water.SetUniform("wake",glm::vec4(player.pos,player.Forward()));
    water.SetUniform("speed",glm::dot(player.velocity,player.Forward()));
    auto state = driver.CreatePipelineState();
    state.DepthTest = true;
    state.Culling = false;
    driver.Draw(state,vao,Settings::EPrimitiveMode::TRIANGLES,grid*grid*6);
    water.Unbind();
    depth.Texture().Unbind(0);
}
