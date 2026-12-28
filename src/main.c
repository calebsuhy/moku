#include "analysis.h"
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

// what the status line says about katago
static const char* katago_status(const moku_engine* e, const moku_analyst* a, const moku_node* node) {
    static const char* const states[] = { "stopped", "not found", "starting", "ready" }; // in the order of moku_engine_state
    if (e->state != MOKU_ENGINE_READY) {
        return states[e->state];
    }
    if (!a->on) {
        return "paused";
    }
    if (a->refused && a->node == node) {
        return "can't analyze this position";
    }
    if (node->analysis == NULL) {
        return "thinking";
    }

    const moku_analysis* n = node->analysis;
    bool pass = n->n_moves > 0 && n->moves[0].point == MOKU_NO_POINT;
    return TextFormat("B %.1f%%, %c+%.1f, %d visits%s", n->winrate * 100.0f, (n->lead >= 0.0f) ? 'B' : 'W',
        fabsf(n->lead), n->visits, pass ? ", pass is best" : "");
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

    moku_engine engine = { 0 };
    moku_engine_start(&engine, &paths);
    moku_analyst analyst = { .on = true };
    bool territory = false; // whether to shade who is likely to get each point

    while (!WindowShouldClose()) {
        // katago
        if (IsKeyPressed(KEY_K)) moku_engine_start(&engine, &paths);
        if (IsKeyPressed(KEY_SPACE)) analyst.on = !analyst.on;
        if (IsKeyPressed(KEY_T)) territory = !territory;
        moku_engine_poll(&engine);
        moku_analyst_update(&analyst, &engine, &t, GetTime());

        // files and board size
        if (shortcut(KEY_O)) {
            moku_analyst_drop(&analyst, &engine);
            own = open_game(&t, path);
        }
        else if (shortcut(KEY_S)) {
            own = save_game(&t, path, own);
        }
        else if (IsKeyPressed(KEY_S)) {
            size_i = (size_i + 1) % 3;
            own = false;
            moku_analyst_drop(&analyst, &engine);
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
        over = moku_tree_passes(&t) >= 2;
        const moku_analysis* a = analyst.on ? t.cursor->analysis : NULL;
        const moku_analysis* hints = over ? NULL : a;
        const moku_suggestion* hovered = NULL;
        for (int i = 0; can_play && hints != NULL && i < hints->n_moves; i++) {
            if (hints->moves[i].point == p) hovered = &hints->moves[i];
        }

        moku_render_board(&g);
        if (a != NULL && territory) moku_render_territory(&g, b, a);
        moku_render_stones(&g, b, t.cursor->point);
        if (a != NULL && territory) moku_render_dead(&g, b, a);
        if (hovered != NULL) {
            moku_render_line(&g, hovered, b->to_move);
        }
        else {
            if (hints != NULL) moku_render_suggestions(&g, hints);
            moku_render_variations(&g, t.cursor, hints);
            if (can_play) moku_render_ghost(&g, col, row, b->to_move);
        }
        moku_render_status(b, moku_tree_depth(&t), over, katago_status(&engine, &analyst, t.cursor));

        EndDrawing();
    }

    moku_engine_stop(&engine);
    moku_tree_free(&t);
    moku_render_shutdown();
    CloseWindow();
    return 0;
}
