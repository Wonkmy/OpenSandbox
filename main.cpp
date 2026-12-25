#include "UiLayout.h"

int main()
{
    SetConfigFlags(FLAG_WINDOW_RESIZABLE);
    InitWindow(480,640,"RaylibDemo");
    SetTargetFPS(60);
    if (!FileExists("demo.json")) { ChangeDirectory(TextFormat("%s../../../",GetApplicationDirectory())); }
    UiLayout demoLayout;
    if (!demoLayout.load("demo.json"))
    {
        TraceLog(LOG_ERROR,"%s",demoLayout.lastError.c_str());
        CloseWindow();
        return 1;
    }

    int count=0;
    while (!WindowShouldClose())
    {
        BeginDrawing();
        ClearBackground({10,26,40,255});
        demoLayout.draw();
        // ID 只在所属布局内查找，热更新后重新获取组件。
        auto button=demoLayout.getComponent("start");
        auto title=demoLayout.getComponent("title");
        if (button && title && button->clicked)
        {
            title->text=TextFormat("点击 %d 次",++count);
        }
        EndDrawing();
    }
    demoLayout.release();
    UnloadUi();
    CloseWindow();
}
