#include "raylib.h"

int main(void)
{
    InitWindow(480, 640, "raylib " RAYLIB_VERSION);
    SetTargetFPS(60);

    while (!WindowShouldClose())
    {
        BeginDrawing();
        ClearBackground(BLACK);
        DrawText("raylib " RAYLIB_VERSION, 40, 40, 32, RAYWHITE);
        EndDrawing();
        
    }

    CloseWindow();
    return 0;
}
