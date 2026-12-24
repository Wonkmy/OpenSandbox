#include "raylib.h"
#include "Ui.h"
#include <string.h>

int main(void)
{
    InitWindow(480, 640, "raylib " RAYLIB_VERSION);
    SetTargetFPS(60);
    InitUiWithText("实时预览旋转速度半径边数显示轮廓暂停继续恢复默认图形列表名称一二三四五六七八九十角形");
    float speed=45, radius=82, sides=6, angle=0;
    bool outline=true, paused=false;
    // 右侧留给图形列表和输入框，预览从窗口中间移到左侧。
    // const Vector2 center={240,194};
    const Vector2 center={135,178};
    const Color mint={95,241,220,255};
    const char* shapes="三角形;四边形;五边形;六边形;七边形;八边形;九边形;十边形;十一边形;十二边形";
    int scroll=0, selected=3;
    char name[48]="Polygon";
    bool editing=false;

    while (!WindowShouldClose())
    {
        BeginDrawing();
        ClearBackground(BLACK);
        DrawRectangleGradientV(0,0,480,640,(Color){13,42,58,255},(Color){5,14,26,255});
        // 原版本标题移到预览区上方，统一使用共享字体。
        // DrawText("raylib " RAYLIB_VERSION, 40, 40, 32, RAYWHITE);
        TextAt(28,24,"raylib " RAYLIB_VERSION,RAYWHITE,28);
        TextAt(352,30,"RayUi / C",mint,20);

        TextAt(268,65,"图形列表",mint,18);
        if (UiListView((Rectangle){268,91,192,154},shapes,&scroll,&selected) && selected>=0)
        {
            sides=(float)(selected+3);
        }
        TextAt(268,256,"名称",mint,18);
        UiTextBox((Rectangle){268,280,192,36},name,sizeof(name),&editing);
        // 限制长名称的绘制范围，避免覆盖右侧输入框。
        BeginScissorMode(20,296,230,28);
        float width=MeasureTextEx(uiFont,name,18,1).x;
        TextAt(width>230 ? 20 : center.x-width*.5f,298,name,RAYWHITE,18);
        EndScissorMode();

        // 滑条直接修改绘制参数，角度只在运行时累加。
        if (!paused) { angle+=speed*GetFrameTime(); }
        DrawCircleLinesV(center,116,Fade(mint,.18f));
        DrawCircleLinesV(center,66,Fade(mint,.12f));
        DrawPoly(center,(int)sides,radius,angle,(Color){20,123,125,255});
        DrawPoly(center,(int)sides,radius*.56f,-angle,(Color){9,27,40,255});
        if (outline)
        {
            DrawPolyLinesEx(center,(int)sides,radius,angle,3,mint);
            DrawPolyLinesEx(center,(int)sides,radius*.56f,-angle,2,GOLD);
        }

        Panel((Rectangle){20,330,440,290});
        TextAt(40,350,"实时预览",mint,21);
        TextAt(355,352,TextFormat("%d FPS",GetFPS()),RAYWHITE,18);
        UiSlider((Rectangle){142,400,224,18},"旋转速度",&speed,-180,180,false);
        UiSlider((Rectangle){142,441,224,18},"半径",&radius,24,110,true);
        // 拖动边数时，让对应的列表项保持可见，手动滚动列表时不抢回位置。
        float previousSides=sides;
        UiSlider((Rectangle){142,482,224,18},"边数",&sides,3,12,true);
        selected=(int)sides-3;
        if (previousSides!=sides)
        {
            if (selected<scroll) { scroll=selected; }
            if (selected>=scroll+5) { scroll=selected-4; }
        }
        GuiCheckBox((Rectangle){40,517,18,18},"显示轮廓",&outline);
        if (GuiButton((Rectangle){40,556,192,42},paused ? "继续" : "暂停")) { paused=!paused; }
        if (GuiButton((Rectangle){248,556,192,42},"恢复默认"))
        {
            speed=45; radius=82; sides=6; angle=0;
            outline=true; paused=false;
            scroll=0; selected=3; editing=false;
            memcpy(name,"Polygon",sizeof("Polygon"));
        }
        EndDrawing();
    }

    UnloadUi();
    CloseWindow();
    return 0;
}
