#include "analysis.h"
#include "engine.h"
#include "files.h"
#include "grid.h"
#include "menu.h"
#include "panel.h"
#include "render.h"
#include "settings.h"
#include "setup.h"
#include "tree.h"
#include "ui.h"
#include <raylib.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

// true on the press and again on each repeat while the key is held
static bool key_step(int key) {
    return IsKeyPressed(key) || IsKeyPressedRepeat(key);
}

// what katago is doing; brief leaves out what the panel shows elsewhere
static const char* katago_status(const moku_engine* e, const moku_analyst* a, const moku_node* node, bool brief) {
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
    if (brief) {
        return TextFormat("%d visits%s", n->visits, n->done ? "" : ", thinking");
    }
    bool pass = n->n_moves > 0 && n->moves[0].point == MOKU_NO_POINT;
    return TextFormat("B %.1f%%, %c+%.1f, %d visits%s", n->winrate * 100.0f, (n->lead >= 0.0f) ? 'B' : 'W',
        fabsf(n->lead), n->visits, pass ? ", pass is best" : "");
}

// where katago is: from the command line if given there, or else from the settings
static moku_engine_paths find_paths(const moku_engine_paths* given, const moku_settings* s) {
    moku_engine_paths paths = *given; // NULL makes the engine look for the file itself
    if (paths.katago == NULL && s->katago[0] != '\0') paths.katago = s->katago;
    if (paths.model == NULL && s->model[0] != '\0') paths.model = s->model;
    if (paths.config == NULL && s->config[0] != '\0') paths.config = s->config;

    return paths;
}

int main(int argc, char** argv) {
    const char* file = NULL; // the game given on the command line
    moku_engine_paths given = { 0 };
    for (int i = 1; i < argc; i++) {
        bool more = i + 1 < argc;
        if (more && strcmp(argv[i], "--katago") == 0) given.katago = argv[++i];
        else if (more && strcmp(argv[i], "--model") == 0) given.model = argv[++i];
        else if (more && strcmp(argv[i], "--config") == 0) given.config = argv[++i];
        else if (strncmp(argv[i], "--", 2) != 0) file = argv[i];
        else {
            fprintf(stderr, "usage: moku [--katago path] [--model path] [--config path] [game.sgf]\n");
            return 1;
        }
    }

    // static since they are large
    static moku_settings settings;
    static moku_settings saved; // as they were when they were last written
    static moku_files files;
    static moku_settings_window window;
    static moku_info_window info;
    static moku_panel panel;
    static char settings_path[MOKU_PATH_MAX];
    bool remember = moku_settings_path(settings_path);
    settings = moku_settings_default();
    if (remember && !moku_settings_load(&settings, settings_path)) {
        TraceLog(LOG_WARNING, "MOKU: %s is damaged, so the settings are back to their defaults", settings_path);
    }
    saved = settings;

    moku_tree t;
    if (!moku_settings_new_game(&settings, &t)) {
        return 1; // nothing else is open yet
    }
    if (file != NULL) moku_files_open(&files, &t, file);

    unsigned int flags = FLAG_WINDOW_RESIZABLE | FLAG_MSAA_4X_HINT;
// retina screens need the high-dpi flag
#ifdef __APPLE__
    flags |= FLAG_WINDOW_HIGHDPI;
#endif
    SetConfigFlags(flags);
    InitWindow(1280, 800, "moku");
    SetWindowMinSize(480, 480);
    SetExitKey(KEY_NULL); // escape is for leaving things inside the window
    SetTargetFPS(60);
    moku_render_init();
    moku_ui_init();
    moku_panel_init(&panel);

    moku_engine engine = { 0 };
    moku_engine_paths paths = find_paths(&given, &settings);
    moku_engine_start(&engine, &paths);
    moku_analyst analyst = { .on = true };
    int seen_messages = 0;
    double message_until = 0.0; // when the last message goes away

    while (true) {
        // files: a new game replaces the one on screen here and nowhere else
        moku_tree loaded;
        moku_action action = moku_files_update(&files, &t, &settings, &loaded);
        if (action == MOKU_QUIT) {
            break;
        }
        if (action != MOKU_NOTHING) {
            moku_analyst_drop(&analyst, &engine);
            moku_panel_reset(&panel);
            moku_tree_free(&t);
            t = loaded;
        }
        moku_menu_update(&window);
        bool blocked = window.open || info.open || moku_files_busy(&files);

        // keys, which are letters while a comment is being typed
        bool typing = panel.typing;
        moku_menu_item item = MOKU_MENU_NONE;
        if (!blocked && moku_ui_command_held()) {
            bool shift = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
            if (IsKeyPressed(KEY_N)) item = MOKU_MENU_NEW;
            if (IsKeyPressed(KEY_O)) item = MOKU_MENU_OPEN;
            if (IsKeyPressed(KEY_S)) item = shift ? MOKU_MENU_SAVE_AS : MOKU_MENU_SAVE;
            if (IsKeyPressed(KEY_COMMA)) item = MOKU_MENU_SETTINGS;
            if (!typing && IsKeyPressed(KEY_Z)) {
                moku_panel_commit(&panel, &t);
                if (shift) moku_tree_redo(&t);
                else moku_tree_undo(&t);
            }
        }
        else if (!blocked && !typing) {
            if (IsKeyPressed(KEY_K)) moku_engine_start(&engine, &paths);
            if (IsKeyPressed(KEY_SPACE)) analyst.on = !analyst.on;
            if (IsKeyPressed(KEY_T)) settings.view.territory = !settings.view.territory;
            if (IsKeyPressed(KEY_S)) {
                int n = t.root->board.n;
                settings.size = (n == 19) ? 9 : (n == 9) ? 13 : 19;
                item = MOKU_MENU_NEW;
            }
            if (key_step(KEY_LEFT)) moku_tree_back(&t);
            if (key_step(KEY_RIGHT)) moku_tree_forward(&t);
            if (key_step(KEY_UP)) moku_tree_prev(&t);
            if (key_step(KEY_DOWN)) moku_tree_next(&t);
            if (IsKeyPressed(KEY_HOME)) moku_tree_start(&t);
            if (IsKeyPressed(KEY_END)) moku_tree_end(&t);
            if (panel.editing && (IsKeyPressed(KEY_BACKSPACE) || IsKeyPressed(KEY_DELETE))) {
                moku_panel_commit(&panel, &t);
                moku_tree_delete(&t);
            }
        }

        // katago
        analyst.visits = settings.visits;
        moku_engine_poll(&engine);
        moku_analyst_update(&analyst, &engine, &t, GetTime());

        // layout: the bar on top, and the panel on the right, or a status strip when there is no room for it
        int screen_w = GetScreenWidth();
        int screen_h = GetScreenHeight();
        int panel_w = moku_panel_width(screen_w, screen_h - MOKU_MENU_HEIGHT);
        int bar = MOKU_MENU_HEIGHT + ((panel_w > 0) ? 0 : (int)ceilf(moku_render_status_height()));
        int w = screen_w - panel_w;
        int h = screen_h - bar;
        int side = (w < h) ? w : h;
        float margin = fmaxf(side * 0.08f, 36.0f);
        moku_grid g = moku_grid_make(w, h, t.cursor->board.n, margin);
        g.y0 += bar; // move the board down past the strip

        // hover; a tool other than playing works on every point
        if (panel_w == 0) panel.editing = false; // there is nowhere to see the tools
        bool tool = panel.editing && panel.tool != MOKU_TOOL_MOVE;
        Vector2 mouse = GetMousePosition();
        int col = 0;
        int row = 0;
        int p = MOKU_NO_POINT;
        bool can_play = false; // whether a click here would play a stone
        bool over = moku_tree_passes(&t) >= 2;
        int to_move = t.cursor->board.to_move;
        if ((!over || tool) && !blocked && moku_grid_hit(&g, mouse.x, mouse.y, &col, &row)) {
            p = moku_board_point(&t.cursor->board, col, row);
            can_play = !tool && moku_tree_can_play(&t, to_move, p);
        }

        // moves
        if (tool && p != MOKU_NO_POINT && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            moku_panel_commit(&panel, &t);
            moku_panel_use_tool(&panel, &t, p);
        }
        else if (can_play && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            moku_tree_play(&t, to_move, p);
            can_play = false; // the point is taken now, so no ghost this frame
        }
        else if (!typing && !blocked && !over && !moku_ui_command_held() && IsKeyPressed(KEY_P)) {
            moku_tree_pass(&t);
            can_play = false; // the turn changed, so the hover check is out of date
        }

        BeginDrawing();
        ClearBackground(MOKU_BACKGROUND);
        moku_ui_lock(blocked);

        const moku_board* b = &t.cursor->board; // read after the moves, since they move the cursor
        over = moku_tree_passes(&t) >= 2;
        const moku_analysis* a = analyst.on ? t.cursor->analysis : NULL;
        const moku_analysis* hints = (over || panel.editing) ? NULL : a;
        const moku_suggestion* hovered = NULL;
        if (hints != NULL && panel.hovered >= 0 && panel.hovered < hints->n_moves) {
            hovered = &hints->moves[panel.hovered]; // from the last frame
        }
        for (int i = 0; can_play && hints != NULL && i < hints->n_moves; i++) {
            if (hints->moves[i].point == p) hovered = &hints->moves[i];
        }

        moku_render_board(&g, settings.view.coordinates);
        if (a != NULL && settings.view.territory) moku_render_territory(&g, b, a);
        moku_marks marks;
        moku_marks_read(&marks, t.cursor);
        int last = t.cursor->point; // its ring gives way to a mark on the same stone
        if (last != MOKU_NO_POINT && (marks.shape[last] != MOKU_NO_MARK || marks.label[last] != NULL)) last = MOKU_NO_POINT;
        moku_render_stones(&g, b, last);
        if (a != NULL && settings.view.territory) moku_render_dead(&g, b, a);
        if (hovered != NULL && settings.view.lines) {
            moku_render_line(&g, hovered, b->to_move);
        }
        else {
            if (hints != NULL && settings.view.suggestions) moku_render_suggestions(&g, hints);
            moku_render_variations(&g, t.cursor, settings.view.suggestions ? hints : NULL);
            moku_render_marks(&g, b, &marks);
            if (can_play) moku_render_ghost(&g, col, row, b->to_move);
            else if (tool && p != MOKU_NO_POINT && panel.tool <= MOKU_TOOL_WHITE && b->cells[p] == MOKU_EMPTY) {
                moku_render_ghost(&g, col, row, (panel.tool == MOKU_TOOL_BLACK) ? MOKU_BLACK : MOKU_WHITE);
            }
        }
        char status[96]; // a copy, since raylib reuses the text it formats
        snprintf(status, sizeof(status), "%s", katago_status(&engine, &analyst, t.cursor, panel_w > 0));
        if (panel_w > 0) {
            Rectangle area = { (float)w, MOKU_MENU_HEIGHT, (float)panel_w, (float)(screen_h - MOKU_MENU_HEIGHT) };
            panel.waiting = analyst.on && engine.state == MOKU_ENGINE_READY && !analyst.refused;
            panel.blocked = blocked;
            moku_panel_draw(&panel, area, &t, a, &settings.view, status, can_play ? p : MOKU_NO_POINT);
        }
        else {
            panel.hovered = -1;
            moku_render_status(b, moku_tree_depth(&t), over, status, MOKU_MENU_HEIGHT);
        }

        // the bar, and the windows in front of everything
        if (action != MOKU_NOTHING || files.n_messages != seen_messages) {
            SetWindowTitle(TextFormat("%s - moku", moku_files_name(&files))); // opening and saving can change it
        }
        if (files.n_messages != seen_messages) {
            seen_messages = files.n_messages;
            message_until = GetTime() + 6.0;
        }
        const char* message = (GetTime() < message_until) ? files.message : "";
        moku_menu_item clicked = moku_menu_draw((float)screen_w, moku_files_name(&files), t.changed || panel.edit.changed, message);
        if (clicked != MOKU_MENU_NONE) item = clicked;
        moku_ui_lock(false);
        moku_answer answer;
        bool answered = files.asking && moku_menu_ask(moku_files_name(&files), &answer);
        bool closed = window.open && !files.asking && moku_menu_settings(&window, &settings);
        if (info.open && !files.asking) moku_menu_info(&info, &t);

        EndDrawing();

        // what was asked for, after drawing since a dialog on a mac doesn't return until it is closed
        if (item != MOKU_MENU_NONE || WindowShouldClose()) moku_panel_commit(&panel, &t);
        if (item == MOKU_MENU_NEW) moku_files_new(&files, &t);
        if (item == MOKU_MENU_OPEN) moku_files_open(&files, &t, NULL);
        if (item == MOKU_MENU_SAVE) moku_files_save(&files, &t, false);
        if (item == MOKU_MENU_SAVE_AS) moku_files_save(&files, &t, true);
        if (item == MOKU_MENU_SETTINGS) window.open = true;
        if (panel.info) moku_menu_open_info(&info, &t);
        panel.info = false;
        if (answered) moku_files_answer(&files, &t, answer);
        if (WindowShouldClose()) moku_files_quit(&files, &t);
        if (IsFileDropped()) {
            FilePathList dropped = LoadDroppedFiles();
            if (!blocked) {
                moku_panel_commit(&panel, &t);
                moku_files_open(&files, &t, dropped.paths[0]);
            }
            UnloadDroppedFiles(dropped);
        }

        // settings are written when their window closes, or when something outside of it changes them
        if (closed || (!window.open && (memcmp(&settings.view, &saved.view, sizeof(saved.view)) != 0 || settings.size != saved.size))) {
            bool moved = strcmp(settings.katago, saved.katago) != 0 || strcmp(settings.model, saved.model) != 0
                || strcmp(settings.config, saved.config) != 0;
            if (remember && !moku_settings_save(&settings, settings_path)) {
                TraceLog(LOG_WARNING, "MOKU: could not save the settings to %s", settings_path);
            }
            saved = settings;
            if (moved) {
                paths = find_paths(&given, &settings);
                moku_engine_start(&engine, &paths);
            }
        }
    }

    if (remember && window.open) moku_settings_save(&settings, settings_path);
    moku_dialog_stop(&files.dialog);
    moku_dialog_stop(&window.dialog);
    moku_engine_stop(&engine);
    moku_panel_reset(&panel);
    moku_tree_free(&t);
    moku_render_shutdown();
    CloseWindow();
    return 0;
}
