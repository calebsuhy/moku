#include "analysis.h"
#include "engine.h"
#include "files.h"
#include "grid.h"
#include "menu.h"
#include "panel.h"
#include "render.h"
#include "review.h"
#include "score.h"
#include "settings.h"
#include "setup.h"
#include "sgf.h"
#include "tree.h"
#include "ui.h"
#include <raylib.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// everything the program holds on to
typedef struct app {
    moku_tree tree;
    moku_files files;
    moku_panel panel;
    moku_settings_window window;
    moku_info_window info;

    moku_engine_paths given; // from the command line
    moku_engine engine;
    moku_analyst analyst;
    moku_review review;
    moku_score score;        // counts while its node is not NULL

    moku_settings settings;
    moku_settings saved;     // as they were when they were last written
    char settings_path[MOKU_PATH_MAX];
    bool remember;           // whether settings_path could be found

    int seen_messages;
    double message_until;    // when the last message goes away

    // this frame
    bool blocked;            // whether a window is in front
    moku_menu_item item;     // what was asked for
    int panel_w;             // 0 when there is no room for the panel
    moku_grid grid;
    int p;                   // the point under the mouse, or MOKU_NO_POINT
    bool tool;               // whether a click there uses a tool
    bool can_play;           // or plays a stone
} app;

// starts katago with the files from the command line, or else the settings, or else where the engine looks itself
static void start_engine(app* m) {
    moku_engine_paths paths = m->given;
    if (paths.katago == NULL && m->settings.katago[0] != '\0') paths.katago = m->settings.katago;
    if (paths.model == NULL && m->settings.model[0] != '\0') paths.model = m->settings.model;
    if (paths.config == NULL && m->settings.config[0] != '\0') paths.config = m->settings.config;
    moku_engine_start(&m->engine, &paths);
}

// what katago is doing; brief leaves out what the panel shows elsewhere
static const char* katago_status(const app* m, bool brief) {
    static const char* const states[] = { "stopped", "not found", "starting", "ready" }; // in the order of moku_engine_state
    const moku_analysis* n = m->tree.cursor->analysis;
    if (m->engine.state != MOKU_ENGINE_READY) return states[m->engine.state];
    if (!m->analyst.on) return "paused";
    if (m->tree.cursor->refused) return "can't analyze this position";
    if (n == NULL) return "thinking";
    if (brief) return TextFormat("%d visits%s", n->visits, n->done ? "" : ", thinking");

    bool pass = n->n_moves > 0 && n->moves[0].point == MOKU_NO_POINT;
    return TextFormat("B %.1f%%, %c+%.1f, %d visits%s", n->winrate * 100.0f, (n->lead >= 0.0f) ? 'B' : 'W',
        fabsf(n->lead), n->visits, pass ? ", pass is best" : "");
}

// reads the command line; false when it makes no sense
static bool read_arguments(app* m, int argc, char** argv, const char** file) {
    for (int i = 1; i < argc; i++) {
        bool more = i + 1 < argc;
        if (more && strcmp(argv[i], "--katago") == 0) m->given.katago = argv[++i];
        else if (more && strcmp(argv[i], "--model") == 0) m->given.model = argv[++i];
        else if (more && strcmp(argv[i], "--config") == 0) m->given.config = argv[++i];
        else if (strncmp(argv[i], "--", 2) != 0) *file = argv[i];
        else return false;
    }

    return true;
}

static void open_window(void) {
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
}

// opening and saving; returns false when it is time to quit
static bool update_files(app* m) {
    moku_tree loaded;
    moku_action action = moku_files_update(&m->files, &m->tree, &m->settings, &loaded);
    if (action == MOKU_OPEN || action == MOKU_NEW) {
        // a new game replaces the one on screen here and nowhere else
        moku_analyst_drop(&m->analyst, &m->engine);
        moku_panel_reset(&m->panel);
        m->score.node = NULL;
        moku_review_reset(&m->review);
        moku_tree_free(&m->tree);
        m->tree = loaded;
    }
    if (action != MOKU_NOTHING || m->files.n_messages != m->seen_messages) {
        SetWindowTitle(TextFormat("%s - moku", moku_files_name(&m->files))); // saving can change it too
    }
    if (m->files.n_messages != m->seen_messages) {
        m->seen_messages = m->files.n_messages;
        m->message_until = GetTime() + 6.0;
    }

    return action != MOKU_QUIT;
}

static void start_count(app* m) {
    if (m->score.node != m->tree.cursor) moku_score_start(&m->score, &m->tree);
    m->panel.tab = MOKU_TAB_ANALYZE; // the count takes its place
}

// keys with ctrl or cmd
static void read_shortcuts(app* m) {
    bool shift = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
    if (IsKeyPressed(KEY_N)) m->item = MOKU_MENU_NEW;
    if (IsKeyPressed(KEY_O)) m->item = MOKU_MENU_OPEN;
    if (IsKeyPressed(KEY_S)) m->item = shift ? MOKU_MENU_SAVE_AS : MOKU_MENU_SAVE;
    if (IsKeyPressed(KEY_COMMA)) m->item = MOKU_MENU_SETTINGS;
    if (IsKeyPressed(KEY_Z) && !m->panel.typing) {
        moku_panel_commit(&m->panel, &m->tree);
        if (shift) moku_tree_redo(&m->tree);
        else moku_tree_undo(&m->tree);
    }
}

// the other keys
static void read_keys(app* m) {
    moku_tree* t = &m->tree;
    if (IsKeyPressed(KEY_K)) start_engine(m);
    if (IsKeyPressed(KEY_SPACE)) m->analyst.on = !m->analyst.on;
    if (IsKeyPressed(KEY_T)) m->settings.view.territory = !m->settings.view.territory;
    if (IsKeyPressed(KEY_S)) {
        int n = t->root->board.n;
        m->settings.size = (n == 19) ? 9 : (n == 9) ? 13 : 19;
        m->item = MOKU_MENU_NEW;
    }
    if (moku_ui_key(KEY_LEFT)) moku_tree_back(t);
    if (moku_ui_key(KEY_RIGHT)) moku_tree_forward(t);
    if (moku_ui_key(KEY_UP)) moku_tree_prev(t);
    if (moku_ui_key(KEY_DOWN)) moku_tree_next(t);
    if (IsKeyPressed(KEY_HOME)) moku_tree_start(t);
    if (IsKeyPressed(KEY_END)) moku_tree_end(t);
    if (IsKeyPressed(KEY_C)) {
        if (m->score.node == t->cursor) m->score.final = !m->score.final;
        else start_count(m);
    }
    if (IsKeyPressed(KEY_P)) {
        if (moku_tree_passes(t) < 2) moku_tree_pass(t);
        if (moku_tree_passes(t) >= 2) start_count(m);
    }
    if (m->score.node != NULL && m->score.final && IsKeyPressed(KEY_ENTER)) m->panel.accept = true;
    if (m->score.node != NULL && IsKeyPressed(KEY_ESCAPE)) m->panel.resume = true;
    if (m->panel.tab == MOKU_TAB_EDIT && (IsKeyPressed(KEY_BACKSPACE) || IsKeyPressed(KEY_DELETE))) {
        moku_panel_commit(&m->panel, t);
        moku_tree_delete(t);
    }
}

// finds where things go: the bar on top, and the panel on the right, or a status strip when there is no room for it
static void lay_out(app* m) {
    int screen_w = GetScreenWidth();
    int screen_h = GetScreenHeight();
    m->panel_w = moku_panel_width(screen_w, screen_h - MOKU_MENU_HEIGHT);
    if (m->panel_w == 0) m->panel.tab = MOKU_TAB_ANALYZE; // there is nowhere to see the tools
    int bar = MOKU_MENU_HEIGHT + ((m->panel_w > 0) ? 0 : (int)ceilf(moku_render_status_height()));
    int w = screen_w - m->panel_w;
    int h = screen_h - bar;
    float margin = fmaxf(((w < h) ? w : h) * 0.08f, 36.0f);
    m->grid = moku_grid_make(w, h, m->tree.root->board.n, margin);
    m->grid.y0 += bar; // move the board down past the bar
}

// finds the point under the mouse and does what a click there does
static void read_mouse(app* m) {
    moku_tree* t = &m->tree;
    Vector2 mouse = GetMousePosition();
    m->tool = m->panel.tab == MOKU_TAB_EDIT && m->panel.tool != MOKU_TOOL_MOVE; // which works on every point
    m->can_play = false;
    m->p = MOKU_NO_POINT;
    int col;
    int row;
    if (m->blocked || !moku_grid_hit(&m->grid, mouse.x, mouse.y, &col, &row)) {
        return;
    }
    m->p = moku_board_point(&t->cursor->board, col, row);
    if (m->score.node != NULL) {
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) moku_score_switch(&m->score, m->p);
        return;
    }
    int to_move = t->cursor->board.to_move;
    m->can_play = !m->tool && moku_tree_can_play(t, to_move, m->p);
    if (!IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        return;
    }
    if (m->tool) {
        moku_panel_commit(&m->panel, t);
        moku_panel_use_tool(&m->panel, t, m->p);
    }
    else if (m->can_play) {
        moku_tree_play(t, to_move, m->p);
        m->can_play = false; // the point is taken now, so no ghost this frame
    }
}

// the board and everything on it; a may be NULL
static void draw_board(const app* m, const moku_analysis* a) {
    const moku_node* node = m->tree.cursor;
    const moku_board* b = &node->board;
    const moku_view* view = &m->settings.view;
    const moku_analysis* hints = (moku_tree_passes(&m->tree) >= 2 || m->panel.tab == MOKU_TAB_EDIT) ? NULL : a;
    const moku_suggestion* hovered = NULL; // on the board, or in the panel's table in the last frame
    for (int i = 0; hints != NULL && i < hints->n_moves; i++) {
        if (i == m->panel.hovered || (m->can_play && hints->moves[i].point == m->p)) hovered = &hints->moves[i];
    }

    moku_render_board(&m->grid, view->coordinates);
    if (m->score.node != NULL) {
        moku_render_score(&m->grid, &m->score);
        return;
    }
    if (a != NULL && view->territory) moku_render_territory(&m->grid, b, a);
    moku_marks marks;
    moku_marks_read(&marks, node);
    int last = node->point; // its ring gives way to a mark on the same stone
    if (last != MOKU_NO_POINT && (marks.shape[last] != MOKU_NO_MARK || marks.label[last] != NULL)) last = MOKU_NO_POINT;
    moku_render_stones(&m->grid, b, last);
    if (a != NULL && view->territory) moku_render_dead(&m->grid, b, a);
    if (hovered != NULL && view->lines) {
        moku_render_line(&m->grid, hovered, b->to_move);
        return;
    }

    if (!view->suggestions) hints = NULL;
    if (hints != NULL) moku_render_suggestions(&m->grid, hints);
    moku_render_variations(&m->grid, node, hints);
    moku_render_marks(&m->grid, b, &marks);
    int ghost = m->can_play ? b->to_move : MOKU_EMPTY;
    if (m->tool && m->p != MOKU_NO_POINT && b->cells[m->p] == MOKU_EMPTY) {
        ghost = (m->panel.tool == MOKU_TOOL_BLACK) ? MOKU_BLACK : (m->panel.tool == MOKU_TOOL_WHITE) ? MOKU_WHITE : MOKU_EMPTY;
    }
    if (ghost != MOKU_EMPTY) moku_render_ghost(&m->grid, m->p, ghost);
}

// the panel and the bar
static void draw_controls(app* m, const moku_analysis* a) {
    float w = (float)GetScreenWidth();
    char status[96]; // a copy, since raylib reuses the text it formats
    snprintf(status, sizeof(status), "%s", katago_status(m, m->panel_w > 0));
    if (m->panel_w > 0) {
        Rectangle area = { w - (float)m->panel_w, MOKU_MENU_HEIGHT, (float)m->panel_w, (float)(GetScreenHeight() - MOKU_MENU_HEIGHT) };
        m->panel.waiting = m->analyst.on && m->engine.state == MOKU_ENGINE_READY && !m->tree.cursor->refused;
        m->panel.blocked = m->blocked;
        m->panel.review = &m->review;
        m->panel.report.ready = m->engine.state == MOKU_ENGINE_READY;
        m->panel.report.paused = !m->analyst.on;
        m->panel.report.speed = m->analyst.speed;
        m->panel.score = (m->score.node != NULL) ? &m->score : NULL;
        moku_panel_draw(&m->panel, area, &m->tree, a, &m->settings, status, m->can_play ? m->p : MOKU_NO_POINT);
    }
    else {
        m->panel.hovered = -1;
        moku_render_status(&m->tree.cursor->board, moku_tree_depth(&m->tree), moku_tree_passes(&m->tree) >= 2, status, MOKU_MENU_HEIGHT);
    }

    const char* message = (GetTime() < m->message_until) ? m->files.message : "";
    if (m->score.node != NULL && m->panel_w == 0) {
        message = TextFormat(m->score.final ? "%s, Enter saves it, Escape closes" : "Estimate %s, C for final, Escape closes", moku_score_result(&m->score));
    }
    bool changed = m->tree.changed || m->panel.edit.changed;
    moku_menu_item clicked = moku_menu_draw(w, moku_files_name(&m->files), changed, message);
    if (clicked != MOKU_MENU_NONE) m->item = clicked;
}

// does what was asked for; after drawing, since a dialog on a mac doesn't return until it is closed
static void follow_up(app* m) {
    if (m->item != MOKU_MENU_NONE || WindowShouldClose() || IsFileDropped()) moku_panel_commit(&m->panel, &m->tree);
    if (m->item == MOKU_MENU_NEW) moku_files_new(&m->files, &m->tree);
    if (m->item == MOKU_MENU_OPEN) moku_files_open(&m->files, &m->tree, NULL);
    if (m->item == MOKU_MENU_SAVE) moku_files_save(&m->files, &m->tree, false);
    if (m->item == MOKU_MENU_SAVE_AS) moku_files_save(&m->files, &m->tree, true);
    if (m->item == MOKU_MENU_SETTINGS) m->window.open = true;
    if (m->item == MOKU_MENU_COUNT) start_count(m);
    if (m->panel.report.start) {
        m->analyst.on = true;
        moku_review_start(&m->review, &m->tree);
    }
    m->panel.report.start = false;
    if (m->panel.accept && m->score.node != NULL) moku_sgf_set_text(&m->tree, m->tree.root, "RE", moku_score_result(&m->score));
    if (m->panel.accept || m->panel.resume) m->score.node = NULL;
    m->panel.accept = false;
    m->panel.resume = false;
    if (m->panel.info) moku_menu_open_info(&m->info, &m->tree);
    m->panel.info = false;
    if (WindowShouldClose()) moku_files_quit(&m->files, &m->tree);
    if (IsFileDropped()) {
        FilePathList dropped = LoadDroppedFiles();
        if (!m->blocked) moku_files_open(&m->files, &m->tree, dropped.paths[0]);
        UnloadDroppedFiles(dropped);
    }
}

// has katago think about the position on screen, or about the next one of the review
static void analyze(app* m) {
    if (!moku_review_update(&m->review, &m->tree)) m->review.running = false; // there is no memory for it
    m->analyst.visits = m->settings.visits;
    m->analyst.next = moku_review_next(&m->review, &m->tree, &m->settings.review, &m->analyst.next_visits);
    moku_engine_poll(&m->engine);
    moku_analyst_update(&m->analyst, &m->engine, &m->tree, GetTime());
    int speed = (int)fmin(m->analyst.speed * 60.0, 1e9);
    if (abs(speed - m->settings.speed) > m->settings.speed / 5) m->settings.speed = speed; // it changes a little all the time
}

// writes the settings when something changed them, except while their window is open
static void keep_settings(app* m) {
    moku_settings* s = &m->settings;
    if (m->window.open || memcmp(s, &m->saved, sizeof(*s)) == 0) {
        return;
    }
    bool moved = strcmp(s->katago, m->saved.katago) != 0 || strcmp(s->model, m->saved.model) != 0 || strcmp(s->config, m->saved.config) != 0;
    if (moved) {
        // another network has other opinions, and another speed
        s->speed = 0;
        m->analyst.speed = 0.0;
        moku_tree_forget_analysis(&m->tree);
        start_engine(m);
    }
    if (m->remember && !moku_settings_save(s, m->settings_path)) {
        TraceLog(LOG_WARNING, "MOKU: could not save the settings to %s", m->settings_path);
    }
    m->saved = *s;
}

int main(int argc, char** argv) {
    static app m = { .analyst = { .on = true } }; // static since it is large
    const char* file = NULL;
    if (!read_arguments(&m, argc, argv, &file)) {
        fprintf(stderr, "usage: moku [--katago path] [--model path] [--config path] [game.sgf]\n");
        return 1;
    }
    m.remember = moku_settings_path(m.settings_path);
    m.settings = moku_settings_default();
    if (m.remember && !moku_settings_load(&m.settings, m.settings_path)) {
        TraceLog(LOG_WARNING, "MOKU: %s is damaged, so the settings are back to their defaults", m.settings_path);
    }
    m.saved = m.settings;
    m.analyst.speed = m.settings.speed / 60.0;
    if (!moku_settings_new_game(&m.settings, &m.tree)) {
        return 1; // nothing else is open yet
    }
    if (file != NULL) moku_files_open(&m.files, &m.tree, file);

    open_window();
    moku_panel_init(&m.panel);
    start_engine(&m);

    while (update_files(&m)) {
        moku_menu_update(&m.window);
        m.blocked = m.window.open || m.info.open || moku_files_busy(&m.files);
        m.item = MOKU_MENU_NONE;
        if (!m.blocked && moku_ui_command_held()) read_shortcuts(&m);
        else if (!m.blocked && !m.panel.typing && m.panel.report.typing == 0) read_keys(&m); // unless something is being typed

        analyze(&m);

        lay_out(&m);
        read_mouse(&m);
        moku_score_update(&m.score, &m.tree);

        BeginDrawing();
        ClearBackground(MOKU_BACKGROUND);
        const moku_analysis* a = m.analyst.on ? m.tree.cursor->analysis : NULL; // after the moves, which change the cursor
        draw_board(&m, a);
        moku_ui_lock(m.blocked);
        draw_controls(&m, a);
        moku_ui_lock(false);
        moku_answer answer;
        bool answered = m.files.asking && moku_menu_ask(moku_files_name(&m.files), &answer);
        if (m.window.open && !m.files.asking) moku_menu_settings(&m.window, &m.settings);
        if (m.info.open && !m.files.asking) moku_menu_info(&m.info, &m.tree);
        EndDrawing();

        follow_up(&m);
        if (answered) moku_files_answer(&m.files, &m.tree, answer);
        keep_settings(&m);
    }

    if (m.remember && m.window.open) moku_settings_save(&m.settings, m.settings_path);
    moku_dialog_stop(&m.files.dialog);
    moku_dialog_stop(&m.window.dialog);
    moku_engine_stop(&m.engine);
    moku_panel_reset(&m.panel);
    moku_review_reset(&m.review);
    moku_tree_free(&m.tree);
    moku_render_shutdown();
    CloseWindow();
    return 0;
}
