#include "grid.h"
#include "render.h"
#include "tree.h"
#include <raylib.h>
#include <math.h>

// true on the press and again on each repeat while the key is held
static bool key_step(int key) {
    return IsKeyPressed(key) || IsKeyPressedRepeat(key);
}

int main(void) {
    int sizes[3] = { 19, 9, 13 };
    int size_i = 0;

    moku_tree t;
    if (!moku_tree_init(&t, sizes[size_i])) {
        return 1; // nothing else is open yet
    }

    unsigned int flags = FLAG_WINDOW_RESIZABLE | FLAG_MSAA_4X_HINT;
// retina screens need the high-dpi flag
#ifdef __APPLE__
    flags |= FLAG_WINDOW_HIGHDPI;
#endif
    SetConfigFlags(flags);
    InitWindow(900, 900, "moku");
    SetTargetFPS(60);
    moku_render_init();

    while (!WindowShouldClose()) {
        // board size input
        if (IsKeyPressed(KEY_S)) {
            size_i = (size_i + 1) % 3;
            moku_tree_free(&t);
            if (!moku_tree_init(&t, sizes[size_i])) {
                break;
            }
        }

        // navigation
        if (key_step(KEY_LEFT)) moku_tree_back(&t);
        if (key_step(KEY_RIGHT)) moku_tree_forward(&t);
        if (key_step(KEY_UP)) moku_tree_prev(&t);
        if (key_step(KEY_DOWN)) moku_tree_next(&t);
        if (IsKeyPressed(KEY_HOME)) moku_tree_start(&t);
        if (IsKeyPressed(KEY_END)) moku_tree_end(&t);

        // layout: the status strip on top, the board centered below it
        int bar = (int)ceilf(moku_render_status_height());
        int w = GetScreenWidth();
        int h = GetScreenHeight() - bar;
        int side = (w < h) ? w : h;
        float margin = fmaxf(side * 0.08f, 36.0f);
        moku_grid g = moku_grid_make(w, h, t.cursor->board.n, margin);
        g.y0 += bar; // move the board down past the strip

        // hover
        Vector2 mouse = GetMousePosition();
        int col = 0;
        int row = 0;
        int p = MOKU_NO_POINT;
        bool can_play = false; // whether a click here would play a stone
        bool over = moku_tree_passes(&t) >= 2;
        int to_move = t.cursor->board.to_move;
        if (!over && moku_grid_hit(&g, mouse.x, mouse.y, &col, &row)) {
            p = moku_board_point(&t.cursor->board, col, row);
            can_play = moku_tree_can_play(&t, to_move, p);
        }

        // moves
        if (can_play && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            moku_tree_play(&t, to_move, p);
            can_play = false; // the point is taken now, so no ghost this frame
        }
        else if (!over && IsKeyPressed(KEY_P)) {
            moku_tree_pass(&t);
            can_play = false; // the turn changed, so the hover check is out of date
        }

        BeginDrawing();
        ClearBackground(DARKGRAY);

        const moku_board* b = &t.cursor->board; // read after the moves, since they move the cursor
        moku_render_board(&g);
        moku_render_stones(&g, b, t.cursor->point);
        moku_render_variations(&g, t.cursor);
        if (can_play) {
            moku_render_ghost(&g, col, row, b->to_move);
        }
        moku_render_status(b, moku_tree_depth(&t), moku_tree_passes(&t) >= 2);

        EndDrawing();
    }

    moku_tree_free(&t);
    moku_render_shutdown();
    CloseWindow();
    return 0;
}
