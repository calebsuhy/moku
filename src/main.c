#include "engine.h"
#include "grid.h"
#include "render.h"
#include "sgf.h"
#include "tree.h"
#include <raylib.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

// true on the press and again on each repeat while the key is held
static bool key_step(int key) {
    return IsKeyPressed(key) || IsKeyPressedRepeat(key);
}

// true on the press of key while ctrl, or cmd on a mac, is held
static bool shortcut(int key) {
    bool held = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL)
        || IsKeyDown(KEY_LEFT_SUPER) || IsKeyDown(KEY_RIGHT_SUPER);

    return held && IsKeyPressed(key);
}

// replaces t with the game at path, or keeps t when the file can't be read; returns whether t is all of the file
static bool open_game(moku_tree* t, const char* path) {
    moku_tree loaded;
    moku_sgf_error error;
    if (!moku_sgf_load(&loaded, path, &error)) {
        TraceLog(LOG_WARNING, "MOKU: %s:%d: %s", path, error.line, error.message);
        return false;
    }

    moku_tree_free(t);
    *t = loaded;
    TraceLog(LOG_INFO, "MOKU: opened %s", path);
    if (error.message != NULL) {
        TraceLog(LOG_WARNING, "MOKU: %s:%d: %s", path, error.line, error.message);
    }

    return error.message == NULL;
}

// saves t to path; own is whether path holds this game and nothing else, so other games are never lost
static bool save_game(const moku_tree* t, const char* path, bool own) {
    if (!own && FileExists(path)) {
        TraceLog(LOG_WARNING, "MOKU: not saved, it would erase a game in %s", path);
        return false;
    }

    bool ok = moku_sgf_save(t, path);
    TraceLog(ok ? LOG_INFO : LOG_WARNING, "MOKU: %s %s", ok ? "saved" : "could not save", path);

    return ok || own;
}

int main(int argc, char** argv) {
    const char* file = NULL; // the game given on the command line
    moku_engine_paths paths = { 0 };
    for (int i = 1; i < argc; i++) {
        bool more = i + 1 < argc;
        if (more && strcmp(argv[i], "--katago") == 0) paths.katago = argv[++i];
        else if (more && strcmp(argv[i], "--model") == 0) paths.model = argv[++i];
        else if (more && strcmp(argv[i], "--config") == 0) paths.config = argv[++i];
        else if (strncmp(argv[i], "--", 2) != 0) file = argv[i];
        else {
            fprintf(stderr, "usage: moku [--katago path] [--model path] [--config path] [game.sgf]\n");
            return 1;
        }
    }
    const char* path = (file != NULL) ? file : "game.sgf"; // what ctrl+o opens and ctrl+s saves
    int sizes[3] = { 19, 9, 13 };
    int size_i = 0;

    moku_tree t;
    if (!moku_tree_init(&t, sizes[size_i])) {
        return 1; // nothing else is open yet
    }
    bool own = (file != NULL) && open_game(&t, path); // whether path holds only the game on screen

    unsigned int flags = FLAG_WINDOW_RESIZABLE | FLAG_MSAA_4X_HINT;
// retina screens need the high-dpi flag
#ifdef __APPLE__
    flags |= FLAG_WINDOW_HIGHDPI;
#endif
    SetConfigFlags(flags);
    InitWindow(900, 900, "moku");
    SetTargetFPS(60);
    moku_render_init();

    const char* states[] = { "stopped", "not found", "starting", "ready" }; // in the order of moku_engine_state
    moku_engine engine = { 0 };
    moku_engine_start(&engine, &paths);

    while (!WindowShouldClose()) {
        // katago
        if (IsKeyPressed(KEY_K)) moku_engine_start(&engine, &paths);
        moku_engine_poll(&engine);
        while (moku_engine_line(&engine) != NULL) {} // nothing is asked yet, so there are no answers to use

        // files and board size
        if (shortcut(KEY_O)) {
            own = open_game(&t, path);
        }
        else if (shortcut(KEY_S)) {
            own = save_game(&t, path, own);
        }
        else if (IsKeyPressed(KEY_S)) {
            size_i = (size_i + 1) % 3;
            own = false;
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
        moku_render_status(b, moku_tree_depth(&t), moku_tree_passes(&t) >= 2, states[engine.state]);

        EndDrawing();
    }

    moku_engine_stop(&engine);
    moku_tree_free(&t);
    moku_render_shutdown();
    CloseWindow();
    return 0;
}
