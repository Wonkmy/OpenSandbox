#include "Battle.h"
#include "Ui.h"
#include "raymath.h"
#include <algorithm>

static float ShotHeight(const Shot& s)
{
    float t=s.age/rules.shotLifetime;
    return s.height*(1-t)+rules.shotArc*t*(1-t);
}

static void Hud(Battle& b,Camera3D camera)
{
    float w=float(GetScreenWidth()), h=float(GetScreenHeight()), x=w*.5f;
    const auto& c=rules;
    const Ship& p=b.player;
    auto project=[&](glm::vec2 pos,float y)
    {
        Vector3 point{pos.x,y,pos.y};
        if (Vector3DotProduct(point-camera.position,camera.target-camera.position)<=0)
        {
            return Vector2{-500,-500};
        }
        return GetWorldToScreen(point,camera);
    };
    auto label=[&](Vector2 v,const char* text,Color color)
    {
        float half=MeasureTextEx(uiFont,text,18,1).x*.5f;
        DrawRectangleRounded({v.x-half-11,v.y-6,half*2+22,29},.36f,6,c.navy);
        TextAt(v.x-half,v.y,text,color);
    };
    if (!b.started || b.Finished())
    {
        float y=h*.5f-(b.started ? 82 : 132);
        Panel({x-210,y,420,b.started ? 164.f : 264.f});
        const char* title=b.waves>0 ? "海上生存战    /    PIRATE BATTLE" : "群岛争夺战    /    PIRATE BATTLE";
        if (b.started)
        {
            title=p.hp<=0 ? "战舰沉没    /    远航失败" : (b.waves>0 ? "海战胜利    /    远航成功" : "群岛归航    /    占领成功");
        }
        TextAt(x-185,y+22,title,c.gold,23);
        DrawLineV({x-185,y+57},{x+185,y+57},Fade(c.cyan,.5f));
        if (!b.started)
        {
            TextAt(x-185,y+74,c.moveHint,c.ivory);
            TextAt(x-185,y+103,c.attackHint,c.ivory);
            TextAt(x-185,y+132,"击沉目标后，火炮自动瞄准最近敌船。",c.cyan);
            if (b.waves>0)
            {
                TextAt(x-185,y+170,TextFormat("%d 波敌船    击沉目标 %d    占岛恢复 %d",b.waves,c.enemyCount,c.islandHeal),c.gold);
            }
            else
            {
                float goal=float(b.goal);
                TextAt(x-185,y+170,"胜利岛数",c.gold);
                if (c.islandCount>1)
                {
                    GuiSlider({x-90,y+169,206,20},nullptr,nullptr,&goal,1,float(c.islandCount));
                }
                b.goal=int(roundf(goal));
                TextAt(x+135,y+170,TextFormat("%d 座",b.goal),c.gold);
            }
            if (GuiButton({x-185,y+206,370,38},"扬帆出航")) { b.started=true; }
        }
        else
        {
            TextAt(x-185,y+72,b.waves>0 ? TextFormat("第 %d 波    击沉 %d / %d    %.1f 秒",b.wave,b.sunk,c.enemyCount,b.time)
                                        : TextFormat("已占领 %d / %d 座岛屿",b.captured,b.goal),c.ivory);
            if (GuiButton({x-185,y+105,370,38},"再次出航")) { b.Reset(); }
        }
        return;
    }
    // 与自动炮的水平测距一致，投影到海平面，保持线宽不随透视变化。
    Vector3 gun=b.GunPosition();
    glm::vec2 gunCenter(gun.x,gun.z);
    auto rangePoint=[&](float angle)
    {
        return gunCenter+c.playerRange*glm::vec2(cosf(angle),sinf(angle));
    };
    Vector2 prev=project(rangePoint(0),0);
    for (int i=1;i<=144;++i)
    {
        Vector2 next=project(rangePoint(2*PI*i/144),0);
        DrawLineEx(prev,next,2.f,Fade(WHITE,.85f));
        prev=next;
    }
    for (int i=0;i<c.islandCount;++i)
    {
        auto& a=b.bases[i];
        label(project(a.pos,c.flagLabel),TextFormat("%c  %s",'A'+i,a.owned ? "已占领" : "据点"),a.owned ? c.cyan : c.gold);
    }
    for (auto& e:b.enemies)
    {
        if (e.hp<=0) { continue; }
        Vector2 v=project(e.pos,e.height+c.enemyLabel);
        DrawRectangleRounded({v.x-26,v.y-5,52,10},.6f,4,c.navy);
        DrawRectangleRounded({v.x-24,v.y-3,48.f*e.hp/c.enemyHP,6},.6f,4,e.hit>0 ? c.ivory : c.red);
    }
    auto f=p.Forward();
    /* 旧版船头点线改为单个准星。
    for (int i=0;i<c.dots;++i)
    {
        auto at=project(p.pos+(c.aimStart+i*c.aimSpacing)*f,c.aimHeight);
        DrawCircleV(at,c.dotOutline,c.navy);
        DrawCircleV(at,c.dotRadius,p.reload>0 ? c.ivory : c.gold);
    }
    */
    for (auto& s:b.shots)
    {
        float y=ShotHeight(s);
        auto at=project(s.pos,y);
        Color tint=s.friendly ? c.gold : c.red;
        DrawLineEx(project(s.pos-s.velocity*c.tracer,y),at,c.tracerWidth,tint);
        DrawRing(at,c.shellRadius-1,c.shellRadius+1,0,360,16,tint);
    }
    for (auto& hit:b.impacts)
    {
        float t=hit.age/c.impactDuration;
        float radius=c.impactStart+c.impactGrowth*t;
        DrawRing(project(hit.pos,c.impactY),radius-c.impactWidth/2,radius+c.impactWidth/2,
                 0,360,24,Fade(hit.damage ? c.hitColor : c.splashColor,1-t));
    }
    Vector2 hp=project(p.pos,p.height+c.playerLabel);
    DrawRectangleRounded({hp.x-38,hp.y-6,76,12},.7f,5,c.navy);
    DrawRectangleRounded({hp.x-36,hp.y-4,72.f*p.hp/c.playerHP,8},.7f,5,c.health);
    if (p.hit>0)
    {
        DrawRectangleRoundedLinesEx({hp.x-38,hp.y-6,76,12},.7f,5,2,c.ivory);
        DrawRectangleLinesEx({0,0,w,h},8,Fade(c.flash,p.hit/c.flashTime*c.flash.a/255.f));
    }

    // 海图方向与主相机一致，半径随世界边界缩放。
    auto center=c.mapCenter;
    auto map=[&](glm::vec2 a){ return center+Vector2{a.x,a.y}*(c.mapRadius/c.boundary); };
    DrawCircleV(center,c.mapRadius+5,c.navy);
    DrawRing(center,c.mapRadius-1,c.mapRadius+1,0,360,64,Fade(c.gold,.7f));
    DrawRing(center,c.mapRadius/2,c.mapRadius/2+1,0,360,48,Fade(c.gold,.25f));
    // 射程常超出主视野，小地图只显示海域边界以内的白圈。
    glm::vec2 last=rangePoint(0);
    for (int i=1;i<=96;++i)
    {
        glm::vec2 next=rangePoint(2*PI*i/96);
        if (glm::length(last)<=c.boundary && glm::length(next)<=c.boundary)
        {
            DrawLineEx(map(last),map(next),1.5f,Fade(WHITE,.8f));
        }
        last=next;
    }
    TextAt(center.x-5,center.y-c.mapRadius+2,"N",c.ivory);
    for (auto& a:b.bases) { DrawCircleV(map(a.pos),c.baseMarker,a.owned ? c.cyan : c.gold); }
    for (auto& e:b.enemies)
    {
        if (e.hp>0) { DrawCircleV(map(e.pos),c.shipMarker,c.red); }
    }
    const Ship* target=b.lockedEnemy>=0 ? &b.enemies[b.lockedEnemy] : nullptr;
    bool outOfRange=target && glm::distance(target->pos,gunCenter)>c.playerRange;
    if (target)
    {
        DrawRing(map(target->pos),c.shipMarker+2,c.shipMarker+4,0,360,32,c.gold);
    }
    glm::vec2 r(-f.y,f.x);
    DrawTriangle(map(p.pos+c.mapBow*f),map(p.pos-c.mapStern*f-c.mapBeam*r),map(p.pos-c.mapStern*f+c.mapBeam*r),c.ivory);
    if (b.waves>0)
    {
        label({x,25},TextFormat("波次 %d/%d    击沉 %d/%d    船体 %d/%d",b.wave,b.waves,b.sunk,c.enemyCount,p.hp,c.playerHP),c.gold);
        if (b.wave>0 && b.sunk==b.waveEnd)
        {
            label({x,62},TextFormat("第 %d 波    %.1f 秒后出击",b.wave+1,b.spawnTimer),c.cyan);
        }
    }
    else
    {
        label({x,25},TextFormat("占领   %d / %d      船体   %d / %d",b.captured,b.goal,p.hp,c.playerHP),c.gold);
    }
    if (b.nearby>=0) { label({x,h-129},c.captureHint,c.gold); }
    else if (glm::length(p.pos)>c.boundary-c.warningDistance) { label({x,h-129},"接近海域边界，请调头",c.gold); }
    const char* status=outOfRange ? "目标过远" : (p.ammo==0 ? "火炮装填中" : (p.reload>0 ? "射击间隔" : "火炮就绪"));
    label({x,h-86},TextFormat("%s    %d / %d",status,p.ammo,c.playerMagazine),p.reload>0 ? c.ivory : c.cyan);
    float duration=p.ammo==0 ? c.playerReload : c.playerInterval;
    DrawRectangleRec({x-55,h-62,110,4},c.navy);
    DrawRectangleRec({x-55,h-62,110*(1-p.reload/duration),4},c.cyan);
    label({x,h-38},c.footer,c.ivory);

    // 无目标时不再显示沿船头的手动准星。
    // Vector2 aim=project(p.pos+c.aimDistance*f,p.height+c.aimHeight);
    if (!target) { return; }
    Vector2 aim=project(target->pos,target->height+c.aimHeight);
    float radius=c.reticleRadius;
    // 超出视野时沿屏幕中心到目标的方向显示边缘准星。
    const float y=h*.5f;
    Vector2 offset=aim-Vector2{x,y};
    float scale=std::max({1.f,fabsf(offset.x)/(x-2*radius),fabsf(offset.y)/(y-2*radius)});
    aim=Vector2{x,y}+offset*(1.f/scale);
    Color tint=outOfRange ? c.gold : c.red;
    DrawRing(aim,radius-3,radius+3,0,360,48,c.navy);
    DrawRing(aim,radius-1,radius+1,0,360,48,tint);
    for (Vector2 axis : {Vector2{1,0},Vector2{-1,0},Vector2{0,1},Vector2{0,-1}})
    {
        Vector2 from=aim+axis*(radius*.55f), to=aim+axis*(radius*1.35f);
        DrawLineEx(from,to,5,c.navy);
        DrawLineEx(from,to,3,tint);
    }
    DrawCircleV(aim,3,p.reload>0 ? c.navy : c.ivory);
}

int main()
{
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | (rules.vsync ? FLAG_VSYNC_HINT : 0));
    InitWindow(rules.width,rules.height,"Pirate Battle");
    SetWindowMinSize(rules.minWidth,rules.minHeight);
    SetTargetFPS(rules.fps);
    InitUi();
    ChangeDirectory(GetApplicationDirectory());
    Sea sea;
    sea.config=rules.sea;
    Battle b;
    b.Reset();
    bool loaded=sea.Load();
    while (!WindowShouldClose())
    {
        BeginDrawing();
        ClearBackground({9,27,40,255});
        if (!loaded)
        {
            TextAt(40,40,"资源加载失败，请检查 Sea 目录及控制台日志。");
            EndDrawing();
            continue;
        }
        BeginSceneStats(rules.statsKey);
        double start=GetTime();
        // b.pointerOnUi=OverStats(); // 自动开炮与鼠标位置无关
        b.Update(GetFrameTime());
        double updated=GetTime();
        auto& p=b.player;
        Vector3 center{p.pos.x,0,p.pos.y};
        Camera3D camera{center+rules.cameraOffset,center,{0,1,0},rules.fov,CAMERA_PERSPECTIVE};
        sea.Begin(camera,b.time);
        for (auto& a:b.bases) { sea.IslandAt({a.pos.x,0,a.pos.y},a.owned); }
        auto draw=[&](const Ship& s,bool enemy)
        {
            if (s.hp<=0) { return; }
            // 只有敌船保留固定船头炮，玩家炮座跟随甲板，炮管独立旋转。
            sea.ShipAt({s.pos.x,s.height,s.pos.y},s.yaw,s.pitch,s.roll,enemy,enemy);
            if (!enemy)
            {
                Model cannon=sea.models[Sea::Cannon];
                cannon.transform=MatrixRotateY(PI-b.gunYaw);
                sea.DrawPart(cannon,b.GunPosition(),rules.gunScale);
            }
        };
        draw(p,false);
        for (auto& e:b.enemies) { draw(e,true); }
        for (auto& s:b.shots)
        {
            sea.DrawPart(sea.models[Sea::Ball],{s.pos.x,ShotHeight(s),s.pos.y},sea.config.ballScale);
        }
        auto f=p.Forward();
        double models=GetTime();
        sea.End(b.time,{p.pos.x,p.pos.y,f.x,f.y},glm::dot(p.velocity,f));
        EndSceneStats();
        double water=GetTime();
        Hud(b,camera);
        Stats(TextFormat("逻辑 %.2f ms   模型 %.2f ms\n水面 %.2f ms   HUD %.2f ms\n绘制 %u 次    三角形 %u\n顶点%u 索引%u 船速%.2f m/s",
            (updated-start)*1000,(models-updated)*1000,(water-models)*1000,(GetTime()-water)*1000,
            sea.calls,sea.triangles,sea.vertices,sea.indices,glm::dot(p.velocity,f)));
        EndDrawing();
    }
    sea.Unload();
    UnloadUi();
    CloseWindow();
}
