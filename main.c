#include "raylib.h"

int main(void)
{
    InitWindow(960, 540, "raylib " RAYLIB_VERSION);
    SetTargetFPS(60);

    while (!WindowShouldClose())
    {
        BeginDrawing();
        ClearBackground(RAYWHITE);
        DrawText("raylib " RAYLIB_VERSION, 40, 40, 32, DARKBLUE);
        EndDrawing();
    }

    CloseWindow();
    return 0;
}
