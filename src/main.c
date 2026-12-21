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

    moku_board b;
    moku_board_init(&b, sizes[size_i]);
    int last = MOKU_NO_POINT;
    int passes = 0;

    while (!WindowShouldClose()) {
        // board size input
        if (IsKeyPressed(KEY_S)) {
            size_i = (size_i + 1) % 3;
            moku_board_init(&b, sizes[size_i]);
            last = MOKU_NO_POINT;
            passes = 0;
        }

        // layout: the status strip on top, the board centered below it
        int bar = (int)ceilf(moku_render_status_height());
        int w = GetScreenWidth();
        int h = GetScreenHeight() - bar;
        int side = (w < h) ? w : h;
        float margin = fmaxf(side * 0.08f, 36.0f);
        moku_grid g = moku_grid_make(w, h, b.n, margin);
        g.y0 += bar; // move the board down past the strip

        // hover
        Vector2 mouse = GetMousePosition();
        int col = 0;
        int row = 0;
        int p = MOKU_NO_POINT;
        bool can_play = false; // whether a click here would play a stone
        if (passes < 2 && moku_grid_hit(&g, mouse.x, mouse.y, &col, &row)) {
            p = moku_board_point(&b, col, row);
            can_play = moku_board_legal(&b, b.to_move, p);
        }
        
        // moves
        if (can_play && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            moku_board_play(&b, b.to_move, p);
            last = p;
            passes = 0;
            can_play = false; // the point is taken now, so no ghost this frame
        }
        else if (passes < 2 && IsKeyPressed(KEY_P)) {
            moku_board_pass(&b);
            last = MOKU_NO_POINT;
            passes++;
            can_play = false; // checked for the other color, so no ghost this frame
        }

        BeginDrawing();
        ClearBackground(DARKGRAY);

        moku_render_board(&g);
        moku_render_stones(&g, &b, last);
        if (can_play) {
            moku_render_ghost(&g, col, row, b.to_move);
        }
        moku_render_status(&b, passes >= 2);

        EndDrawing();
    }

    moku_render_shutdown();
    CloseWindow();
    return 0;
}
