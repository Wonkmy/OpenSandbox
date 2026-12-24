#include "UiLayout.h"

int main()
{
    SetConfigFlags(FLAG_WINDOW_RESIZABLE);
    InitWindow(480,640,"RaylibDemo");
    SetTargetFPS(60);
    if (!FileExists("demo.json")) { ChangeDirectory(TextFormat("%s../../../",GetApplicationDirectory())); }
    if (!UiLoad("demo.json"))
    {
        TraceLog(LOG_ERROR,"%s",uiError.c_str());
        CloseWindow();
        return 1;
    }

    int count=0;
    while (!WindowShouldClose())
    {
        BeginDrawing();
        ClearBackground({10,26,40,255});
        UiDraw();
        // 通过编辑器中的组件 ID 获取控件，布局变化不影响按钮逻辑。
        auto button=getCom("start");
        auto title=getCom("title");
        if (button && title && button->clicked)
        {
            title->text=TextFormat("点击 %d 次",++count);
        }
        EndDrawing();
    }
    UiReleaseLayout();
    UnloadUi();
    CloseWindow();
}
