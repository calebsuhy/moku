#include "grid.h"
#include "render.h"
#include <raylib.h>
#include <math.h>

int main(void) {
    unsigned int flags = FLAG_WINDOW_RESIZABLE | FLAG_MSAA_4X_HINT;
// retina screens need the high-dpi flag
#ifdef __APPLE__
    flags |= FLAG_WINDOW_HIGHDPI;
#endif
    SetConfigFlags(flags);
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_MSAA_4X_HINT);
    InitWindow(900, 900, "moku");
    SetTargetFPS(60);
    moku_render_init();

    int sizes[3] = { 19, 9, 13 };
    int size_i = 0;

    while (!WindowShouldClose()) {
        // input
        if (IsKeyPressed(KEY_S)) {
            size_i = (size_i + 1) % 3;
        }

        // layout
        int w = GetScreenWidth();
        int h = GetScreenHeight();
        int side = (w < h) ? w : h;
        float margin = fmaxf(side * 0.08f, 36.0f);
        moku_grid g = moku_grid_make(w, h, sizes[size_i], margin);
        
        BeginDrawing();
        ClearBackground(DARKGRAY);

        moku_render_board(&g);

        EndDrawing();
    }

    moku_render_shutdown();
    CloseWindow();
    return 0;
}
