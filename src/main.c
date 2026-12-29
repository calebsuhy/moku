#include "analysis.h"
#include "art.h"
#include "engine.h"
#include "files.h"
#include "font.h"
#include "grid.h"
#include "menu.h"
#include "author.h"
#include "maker.h"
#include "panel.h"
#include "play.h"
#include "render.h"
#include "review.h"
#include "score.h"
#include "settings.h"
#include "setup.h"
#include "sgf.h"
#include "sound.h"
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
    moku_maker maker;
    const moku_tree* thinking; // the one katago is asked about
    moku_settings_window window;
    moku_info_window info;

    moku_engine_paths given; // from the command line
    moku_engine engine;
    moku_analyst analyst;
    moku_review review;
    moku_play play;
    bool counted;            // whether the count at the end of that game was opened
    bool starting;           // whether the next new game is to be played against katago
    char human[MOKU_PATH_MAX]; // the network for playing at a rank, or "" when there is none
    moku_score score;        // counts while its node is not NULL

    moku_settings settings;
    moku_settings saved;     // as they were when they were last written
    char settings_path[MOKU_PATH_MAX];
    bool remember;           // whether settings_path could be found

    bool looked;             // whether the sets of puzzles were looked for
    moku_dialog adding;      // for choosing another one

    int seen_messages;
    double message_until;    // when the last message goes away

    const moku_node* shown;   // the position on screen in the last frame
    double reached;           // when it got there
    bool moving;              // whether it got there by one move from the position before, which is shown for a moment
    double lands;             // when the stone that was just played is heard, or 0
    const moku_node* resumed; // two passes that didn't end the game after all

    // this frame
    bool blocked;            // whether a window is in front
    moku_menu_item item;     // what was asked for
    int panel_w;             // 0 when there is no room for the panel
    moku_grid grid;
    int p;                   // the point under the mouse, or MOKU_NO_POINT
    bool tool;               // whether a click there uses a tool
    bool can_play;           // or plays a stone
} app;

// what the network for playing at a rank is called where katago's author offers it
static const char* const human_network = "b18c384nbt-humanv0.bin.gz";

// starts katago with the files from the command line, or else the settings, or else where the engine looks itself
static void start_engine(app* m) {
    moku_engine_paths paths = m->given;
    if (paths.katago == NULL && m->settings.katago[0] != '\0') paths.katago = m->settings.katago;
    if (paths.model == NULL && m->settings.model[0] != '\0') paths.model = m->settings.model;
    if (paths.config == NULL && m->settings.config[0] != '\0') paths.config = m->settings.config;

    // next to the settings unless told otherwise; a wrong path would keep katago from starting at all
    const char* human = TextFormat("%s/%s", GetDirectoryPath(m->settings_path), human_network);
    if (m->settings.human[0] != '\0') human = m->settings.human;
    if (paths.human != NULL) human = paths.human;
    snprintf(m->human, sizeof(m->human), "%s", FileExists(human) ? human : "");
    paths.human = (m->human[0] != '\0') ? m->human : NULL;
    moku_engine_start(&m->engine, &paths);
}

// the puzzle on the board, or NULL while that has the game
static const moku_puzzle* on_board(const app* m) {
    const moku_shelf* s = &m->panel.shelf;
    return (m->panel.tab == MOKU_TAB_PUZZLES && s->playing && s->puzzle.start != NULL) ? &s->puzzle : NULL;
}

// whether what katago thinks has to stay a secret for now
static bool hidden(const app* m) {
    return m->play.on && !m->play.show && m->play.look == MOKU_LOOK_NONE;
}

// whether katago is there and working
static const char* engine_status(const app* m) {
    static const char* const states[] = { "stopped", "not found", "starting", "ready" }; // in the order of moku_engine_state
    if (m->engine.state != MOKU_ENGINE_READY) return states[m->engine.state];
    if (!m->analyst.on) return "paused";

    return m->analyst.running ? "thinking" : "ready";
}

// what katago thinks of the position; brief leaves out what the panel shows elsewhere
static const char* katago_status(const app* m, bool brief) {
    const moku_analysis* n = m->tree.cursor->analysis;
    if (m->engine.state != MOKU_ENGINE_READY || !m->analyst.on) return engine_status(m);
    if (hidden(m)) return "hidden, Space shows it";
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
        else if (more && strcmp(argv[i], "--human") == 0) m->given.human = argv[++i];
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
    moku_font_init();
    moku_art_init();
    moku_ui_init();
}

// starts a game against katago in the position on screen; new is whether that is an empty board
static void start_game(app* m, bool new) {
    const moku_play_options* o = &m->settings.play;
    if (new && o->handicap > 0) moku_play_handicap(&m->tree, o->handicap);
    moku_play_start(&m->play, &m->tree, o, new, GetTime(), (unsigned)GetRandomValue(0, 1 << 30));
    if (new) {
        char name[32];
        snprintf(name, sizeof(name), "KataGo, %s", moku_play_rank(o->rank));
        moku_sgf_set_text(&m->tree, m->tree.root, (m->play.color == MOKU_BLACK) ? "PW" : "PB", name);
    }
    m->analyst.on = true;
    m->review.running = false;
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
        moku_maker_stop(&m->maker, "");
        moku_tree_free(&m->tree);
        m->tree = loaded;
        moku_review_restore(&m->review, &m->tree);
        moku_font_need_all(&m->tree);
        m->shown = NULL; // it is gone
        m->resumed = NULL;
        m->play = (moku_play){ 0 };
        if (m->panel.tab == MOKU_TAB_PUZZLES) m->panel.tab = MOKU_TAB_ANALYZE; // where the game can be seen
        if (action == MOKU_NEW && m->starting) start_game(m, true);
    }
    if (m->files.pending == MOKU_NOTHING) m->starting = false; // it was canceled, or it is done
    if (action != MOKU_NOTHING || m->files.n_messages != m->seen_messages) {
        SetWindowTitle(TextFormat("%s - moku", moku_files_name(&m->files))); // saving can change it too
    }
    if (m->files.n_messages != m->seen_messages) {
        m->seen_messages = m->files.n_messages;
        m->message_until = GetTime() + 6.0;
    }

    return action != MOKU_QUIT;
}

// seconds since the last move was made, or a long time when it isn't to be seen moving
static float time_moving(app* m) {
    const moku_node* node = (on_board(m) != NULL) ? on_board(m)->tree.cursor : m->tree.cursor;
    double now = GetTime();
    if (node != m->shown) {
        bool held = now - m->reached < 0.15; // an arrow key, which goes through many moves quickly
        m->moving = m->settings.animate && !held && node->parent != NULL && node->parent == m->shown;
        m->shown = node;
        m->reached = now;
    }

    return m->moving ? (float)(now - m->reached) : 1e9f;
}

// whether both players have passed
static bool game_over(const app* m) {
    return moku_tree_passes(&m->tree) >= 2 && m->resumed != m->tree.cursor;
}

// whether the game against katago ended here, and its count wasn't accepted yet
static bool can_go_on(const app* m) {
    return m->play.over && !m->play.settled && m->tree.cursor == m->play.at && moku_tree_passes(&m->tree) >= 2;
}

// whether the position on screen belongs to the game that the result on record is about
static bool in_game(const app* m) {
    if (m->play.over) return m->tree.cursor == m->play.at;
    if (moku_tree_prop(m->tree.root, "RE") == NULL) return true;
    const moku_node* node = m->tree.cursor;
    while (node->parent != NULL && node->parent->first_child == node) node = node->parent;

    return node->parent == NULL;
}

static void start_count(app* m) {
    if (m->panel.tab == MOKU_TAB_PUZZLES) m->panel.tab = MOKU_TAB_ANALYZE;
    if (m->score.node != m->tree.cursor) moku_score_start(&m->score, &m->tree);
    m->resumed = NULL;
}

// keys with ctrl or cmd
static void read_shortcuts(app* m) {
    bool shift = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
    if (IsKeyPressed(KEY_N)) m->item = MOKU_MENU_NEW;
    if (IsKeyPressed(KEY_O)) m->item = MOKU_MENU_OPEN;
    if (IsKeyPressed(KEY_S)) m->item = shift ? MOKU_MENU_SAVE_AS : MOKU_MENU_SAVE;
    if (IsKeyPressed(KEY_COMMA)) m->item = MOKU_MENU_SETTINGS;
    if (IsKeyPressed(KEY_Z) && !m->panel.typing && !m->panel.naming && on_board(m) == NULL) {
        moku_panel_commit(&m->panel, &m->tree);
        if (m->play.on) moku_play_take_back(&m->play, &m->tree);
        else if (shift) moku_tree_redo(&m->tree);
        else moku_tree_undo(&m->tree);
    }
}

static void pass(app* m) {
    moku_tree* t = &m->tree;
    if (!moku_play_can_move(&m->play, t)) {
        return;
    }
    if (m->play.on || moku_tree_passes(t) < 2) moku_tree_pass(t);
    moku_play_moved(&m->play, t, GetTime());
    if (moku_tree_passes(t) >= 2 && !can_go_on(m)) start_count(m); // the end of a game is counted anyway
}

// the other keys
static void read_keys(app* m) {
    moku_tree* t = &m->tree;
    moku_shelf* s = &m->panel.shelf;
    if (on_board(m) != NULL) {
        bool over = s->puzzle.state == MOKU_PUZZLE_SOLVED || s->puzzle.state == MOKU_PUZZLE_SHOWN;
        bool enter = IsKeyPressed(KEY_ENTER);
        if (enter && over && s->at + 1 < moku_shelf_count(s)) moku_shelf_go(s, s->at + 1);
        else if (enter && s->puzzle.state == MOKU_PUZZLE_WRONG) moku_puzzle_retry(&s->puzzle);
        return; // the others are for the game
    }
    if (IsKeyPressed(KEY_K)) start_engine(m);
    if (IsKeyPressed(KEY_SPACE)) {
        if (m->play.on) m->play.show = !m->play.show;
        else m->analyst.on = !m->analyst.on;
    }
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
    if (IsKeyPressed(KEY_P)) pass(m);
    if (m->score.node != NULL && m->score.final && in_game(m) && IsKeyPressed(KEY_ENTER)) m->panel.accept = true;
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
    m->grid = moku_render_grid(w, h, (on_board(m) != NULL) ? on_board(m)->start->board.n : m->tree.root->board.n);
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
    moku_shelf* s = &m->panel.shelf;
    if (m->panel.tab == MOKU_TAB_PUZZLES && s->playing) {
        if (s->puzzle.start == NULL) return; // the game is on the board, but it isn't its turn
        m->p = moku_board_point(&s->puzzle.start->board, col, row);
        m->can_play = moku_puzzle_can_play(&s->puzzle, m->p);
        if (m->can_play && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && moku_puzzle_play(&s->puzzle, m->p, GetTime())) {
            m->lands = GetTime() + (m->settings.animate ? MOKU_DROP : 0.0);
            m->can_play = false;
        }
        return;
    }
    m->p = moku_board_point(&t->cursor->board, col, row);
    if (m->score.node != NULL) {
        if (!IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) return;
        if (game_over(m) && time_moving(m) < MOKU_END) m->moving = false; // the count isn't on the board yet, so show it now
        else moku_score_switch(&m->score, m->p);
        return;
    }
    int to_move = t->cursor->board.to_move;
    m->can_play = !m->tool && moku_play_can_move(&m->play, t) && moku_tree_can_play(t, to_move, m->p);
    if (!IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        return;
    }
    if (m->tool) {
        moku_panel_commit(&m->panel, t);
        moku_panel_use_tool(&m->panel, t, m->p);
    }
    else if (m->can_play) {
        if (moku_tree_play(t, to_move, m->p)) m->lands = GetTime() + (m->settings.animate ? MOKU_DROP : 0.0);
        moku_play_moved(&m->play, t, GetTime());
        m->can_play = false; // the point is taken now, so no ghost this frame
    }
}

// the board and everything on it; a may be NULL
static void draw_board(const app* m, const moku_analysis* a, float since) {
    const moku_puzzle* puzzle = on_board(m);
    const moku_node* node = (puzzle != NULL) ? puzzle->tree.cursor : m->tree.cursor;
    const moku_board* b = &node->board;
    const moku_view* view = &m->settings.view;
    const moku_analysis* hints = (moku_tree_passes(&m->tree) >= 2 || m->panel.tab == MOKU_TAB_EDIT) ? NULL : a;
    const moku_suggestion* hovered = NULL; // on the board, or in the panel's table in the last frame
    for (int i = 0; hints != NULL && i < hints->n_moves; i++) {
        if (i == m->panel.hovered || (m->can_play && hints->moves[i].point == m->p)) hovered = &hints->moves[i];
    }

    moku_render_board(&m->grid, view->coordinates);
    bool ending = puzzle == NULL && game_over(m) && since < MOKU_END; // which says so before it shows the count
    if (m->score.node != NULL && !ending) {
        moku_render_score(&m->grid, &m->score);
        return;
    }
    if (a != NULL && view->territory && !ending) moku_render_territory(&m->grid, b, a);
    moku_marks marks;
    moku_marks_read(&marks, node);
    int last = node->point; // its ring gives way to a mark on the same stone
    if (last != MOKU_NO_POINT && (marks.shape[last] != MOKU_NO_MARK || marks.label[last] != NULL)) last = MOKU_NO_POINT;
    bool bad = moku_tree_prop(node, "BM") != NULL;
    moku_render_stones(&m->grid, b, (since < MOKU_DROP + MOKU_LIFT) ? &node->parent->board : NULL, since, last, bad);
    if (ending) return;
    if (a != NULL && view->territory) moku_render_dead(&m->grid, b, a);
    if (hints != NULL && hints->n_moves > 0 && m->play.look != MOKU_LOOK_NONE) {
        moku_render_line(&m->grid, &hints->moves[0], b->to_move);
        return;
    }
    if (hovered != NULL && view->lines) {
        moku_render_line(&m->grid, hovered, b->to_move);
        return;
    }

    if (!view->suggestions) hints = NULL;
    if (hints != NULL) moku_render_suggestions(&m->grid, hints);
    if (puzzle == NULL) moku_render_variations(&m->grid, node, hints); // which would give it away
    moku_render_marks(&m->grid, b, &marks);
    int ghost = !m->can_play ? MOKU_EMPTY : (puzzle != NULL) ? puzzle->color : b->to_move;
    if (m->tool && m->p != MOKU_NO_POINT && b->cells[m->p] == MOKU_EMPTY) {
        ghost = (m->panel.tool == MOKU_TOOL_BLACK) ? MOKU_BLACK : (m->panel.tool == MOKU_TOOL_WHITE) ? MOKU_WHITE : MOKU_EMPTY;
    }
    if (ghost == MOKU_EMPTY) return;
    if (m->settings.animate && !m->tool) moku_render_held(&m->grid, m->p, ghost);
    else moku_render_ghost(&m->grid, m->p, ghost);
}

// a pass, over everything else on the board since it starts out large
static void draw_pass(const app* m, float since) {
    const moku_node* node = (on_board(m) != NULL) ? on_board(m)->tree.cursor : m->tree.cursor;
    bool over = on_board(m) == NULL && game_over(m);
    if ((m->score.node == NULL || over) && node->color != MOKU_EMPTY && node->point == MOKU_NO_POINT) {
        moku_render_pass(&m->grid, node->color, over, moku_tree_prop(node, "BM") != NULL, since);
    }
}

// the panel and the bar
static void draw_controls(app* m, const moku_analysis* a) {
    float w = (float)GetScreenWidth();
    char status[96]; // a copy, since raylib reuses the text it formats
    snprintf(status, sizeof(status), "%s", katago_status(m, m->panel_w > 0));
    if (m->panel_w > 0) {
        Rectangle area = { w - (float)m->panel_w, MOKU_MENU_HEIGHT, (float)m->panel_w, (float)(GetScreenHeight() - MOKU_MENU_HEIGHT) };
        m->panel.waiting = m->analyst.on && !hidden(m) && m->engine.state == MOKU_ENGINE_READY && !m->tree.cursor->refused;
        m->panel.blocked = m->blocked;
        m->panel.review = &m->review;
        m->panel.report.books = &m->panel.shelf.books;
        m->panel.report.making = m->maker.running;
        m->panel.report.note = m->maker.message;
        m->panel.play = &m->play;
        m->panel.match.katago = (m->engine.state == MOKU_ENGINE_READY) ? NULL : (m->engine.state == MOKU_ENGINE_STARTING) ? "KataGo is starting" : "KataGo isn't running";
        m->panel.match.human = m->human[0] != '\0';
        m->panel.report.ready = m->engine.state == MOKU_ENGINE_READY;
        m->panel.report.paused = !m->analyst.on;
        m->panel.report.speed = m->analyst.speed;
        m->panel.score = (m->score.node != NULL) ? &m->score : NULL;
        m->panel.can_accept = in_game(m);
        m->panel.can_resume = can_go_on(m) || (!m->play.over && moku_tree_passes(&m->tree) >= 2);
        moku_panel_draw(&m->panel, area, &m->tree, a, &m->settings, status, m->can_play ? m->p : MOKU_NO_POINT);
    }
    else {
        m->panel.hovered = -1;
        moku_render_status(&m->tree.cursor->board, moku_tree_depth(&m->tree), moku_tree_passes(&m->tree) >= 2, status, MOKU_MENU_HEIGHT);
    }

    const char* message = (GetTime() < m->message_until) ? m->files.message : "";
    if (m->score.node != NULL && m->panel_w == 0) {
        message = TextFormat(!m->score.final ? "Estimate %s, C for final, Escape closes" : in_game(m) ? "%s, Enter saves it, Escape closes" : "%s, Escape closes", moku_score_result(&m->score));
    }
    bool changed = m->tree.changed || m->panel.edit.changed;
    char katago[96] = "";
    bool ready = m->engine.state == MOKU_ENGINE_READY;
    Color light = (ready && m->analyst.on) ? (Color){ 76, 195, 138, 255 } : (ready || m->engine.state == MOKU_ENGINE_STARTING) ? MOKU_ACCENT : MOKU_BAD;
    if (m->panel_w > 0) {
        // with how often it looked at this position, and how many it looks at in a second
        const moku_analysis* n = (ready && m->analyst.on && !hidden(m) && on_board(m) == NULL) ? m->tree.cursor->analysis : NULL;
        double speed = (ready && m->analyst.on) ? m->analyst.speed : 0.0;
        char visits[32] = "";
        if (n != NULL) snprintf(visits, sizeof(visits), ", %d visits", n->visits);
        snprintf(katago, sizeof(katago), "KataGo %s%s%s", engine_status(m), visits,
            (speed <= 0.0) ? "" : (speed < 1000.0) ? TextFormat(", %.0f/s", speed) : TextFormat(", %.1fk/s", speed / 1000.0));
    }
    moku_menu_item clicked = moku_menu_draw(w, moku_files_name(&m->files), changed, message, katago, light);
    if (clicked != MOKU_MENU_NONE) m->item = clicked;
}

// what was clicked in the play tab
static void follow_match(app* m) {
    moku_play* p = &m->play;
    moku_tree* t = &m->tree;
    switch (m->panel.action) {
        case MOKU_MATCH_NOTHING: break;
        case MOKU_MATCH_NEW:
            moku_panel_commit(&m->panel, t);
            m->starting = true;
            moku_files_new(&m->files, t);
            break;
        case MOKU_MATCH_HERE: start_game(m, false); break;
        case MOKU_MATCH_PASS: pass(m); break;
        case MOKU_MATCH_TAKE_BACK: moku_play_take_back(p, t); break;
        case MOKU_MATCH_RESIGN: moku_play_resign(p, t); break;
        case MOKU_MATCH_RETURN: t->cursor = p->at; break;
        case MOKU_MATCH_WHY: moku_play_look(p, t, MOKU_LOOK_WHY); break;
        case MOKU_MATCH_BETTER: moku_play_look(p, t, MOKU_LOOK_BETTER); break;
        case MOKU_MATCH_KEEP: moku_play_keep(p, t); break;
        case MOKU_MATCH_REVIEW:
            m->panel.tab = MOKU_TAB_REVIEW;
            moku_review_reset(&m->review);
            moku_review_start(&m->review, t);
            m->review.running = false; // only to have the game ready there, so the options can be changed first
            break;
    }
    m->panel.action = MOKU_MATCH_NOTHING;
}

// adds the puzzles at path to the sets
static void add_set(app* m, const char* path) {
    moku_shelf_close(&m->panel.shelf); // to see it in the list
    if (moku_books_add(&m->panel.shelf.books, path)) moku_shelf_find(&m->panel.shelf, m->settings_path);
}

// finds the sets the first time they are needed
static void find_sets(app* m) {
    if (!m->looked) moku_shelf_find(&m->panel.shelf, m->remember ? m->settings_path : "");
    m->looked = true;
}

// starts making puzzles from the mistakes in the list, or stops it
static void make_puzzles(app* m) {
    moku_shelf* s = &m->panel.shelf;
    if (m->maker.running) {
        moku_analyst_drop(&m->analyst, &m->engine);
        moku_maker_stop(&m->maker, "");
        return;
    }
    const moku_review_options* o = &m->settings.review;
    moku_node* one = m->panel.report.one;
    m->analyst.on = true;
    if (one != NULL) {
        moku_study_return(&s->study, moku_puzzle_key_of(&one->parent->board, one->color)); // if it was taken out before
        moku_maker_start_one(&m->maker, one, &m->tree);
        return;
    }
    moku_node* mistakes[MOKU_MISTAKES_MAX];
    int n = moku_review_mistakes(&m->review, o, m->panel.report.player, mistakes);
    moku_maker_start(&m->maker, mistakes, n, (float)o->least, moku_maker_room(&m->review, o, &s->books), &m->tree, &s->books, &s->study);
}

// has katago look at the moves in those puzzles, and adds them when it is done; returns whether it is still at it
static bool update_maker(app* m) {
    moku_maker* maker = &m->maker;
    moku_shelf* s = &m->panel.shelf;
    if (!maker->running) {
        return false;
    }
    m->analyst.next = moku_maker_next(maker);
    m->analyst.next_visits = MOKU_REVIEW_CHECK;
    if (m->engine.state != MOKU_ENGINE_READY || m->play.on) {
        moku_analyst_drop(&m->analyst, &m->engine);
        moku_maker_stop(maker, m->play.on ? "" : "KataGo stopped");
    }
    else if (m->analyst.next == NULL && !s->playing) { // the sets can't change while one is played
        moku_analyst_drop(&m->analyst, &m->engine);
        if (moku_maker_finish(maker, &s->books)) moku_shelf_find(s, m->settings_path);
    }

    if (maker->running) snprintf(maker->message, sizeof(maker->message), "Double-checking mistake %d of %d", (maker->at < maker->n) ? maker->at + 1 : maker->n, maker->n);

    return maker->running;
}

// makes a puzzle from the position on screen
static void add_puzzle(app* m) {
    moku_panel* p = &m->panel;
    moku_books* b = &p->shelf.books;
    moku_panel_commit(p, &m->tree);
    const moku_node* start = moku_author_start(m->tree.cursor);
    int set = moku_books_named(b, p->set);
    uint64_t key = moku_puzzle_key_of(&start->board, start->first_child->color);
    p->noted = m->tree.cursor;
    for (size_t i = 0; set >= 0 && i < b->list[set].n; i++) {
        if (b->list[set].keys[i] != key) continue;
        snprintf(p->note, sizeof(p->note), "Puzzle %d there has this position", (int)i + 1);
        return;
    }
    char* text = moku_author_write(start);
    bool ok = text != NULL && moku_books_append(b, p->set, text);
    free(text);
    snprintf(p->note, sizeof(p->note), "Can't add it to a set with that name");
    if (!ok) {
        return;
    }
    moku_shelf_close(&p->shelf);
    moku_shelf_find(&p->shelf, m->settings_path);
    set = moku_books_named(b, p->set);
    snprintf(p->note, sizeof(p->note), "Added as puzzle %d", (set >= 0) ? (int)b->list[set].n : 1);
}

// finds the sets when their tab is opened, takes a chosen file, and moves the puzzle along
static void update_puzzles(app* m) {
    moku_shelf* s = &m->panel.shelf;
    bool making = m->panel.tab == MOKU_TAB_EDIT && m->panel.making;
    if (m->panel.tab == MOKU_TAB_PUZZLES || m->panel.tab == MOKU_TAB_REVIEW || making || m->window.reset) find_sets(m);
    if (m->window.reset) moku_shelf_reset(s);
    m->window.reset = false;
    moku_dialog_poll(&m->adding);
    if (m->adding.state == MOKU_DIALOG_CHOSEN) add_set(m, m->adding.path);
    if (m->adding.state == MOKU_DIALOG_FAILED) snprintf(s->books.message, sizeof(s->books.message), "Install zenity or kdialog to choose files, or drop one here");
    if (m->adding.state != MOKU_DIALOG_OPEN) m->adding.state = MOKU_DIALOG_CLOSED;
    if (on_board(m) != NULL && moku_puzzle_update(&s->puzzle, GetTime())) m->lands = GetTime() + (m->settings.animate ? MOKU_DROP : 0.0);
    moku_shelf_update(s, &m->settings.study);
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
        if (m->maker.running) make_puzzles(m); // which stops it
        m->analyst.on = true;
        moku_review_start(&m->review, &m->tree);
    }
    m->panel.report.start = false;
    if (m->panel.report.add) make_puzzles(m);
    m->panel.report.add = false;
    m->panel.report.one = NULL;
    if (m->panel.accept && m->score.node != NULL) {
        moku_sgf_set_text(&m->tree, m->tree.root, "RE", moku_score_result(&m->score));
        m->play.settled = true;
    }
    if (m->panel.resume && (can_go_on(m) || !m->play.over)) m->resumed = m->tree.cursor;
    if (m->panel.resume && can_go_on(m)) moku_play_resume(&m->play, &m->tree);
    if (m->panel.accept || m->panel.resume) m->score.node = NULL;
    m->panel.accept = false;
    m->panel.resume = false;
    follow_match(m);
    if (m->panel.info) moku_menu_open_info(&m->info, &m->tree);
    m->panel.info = false;
    if (m->panel.add) add_puzzle(m);
    m->panel.add = false;
    if (m->panel.shelf.add) moku_dialog_open(&m->adding);
    m->panel.shelf.add = false;
    if (WindowShouldClose()) moku_files_quit(&m->files, &m->tree);
    if (IsFileDropped()) {
        FilePathList dropped = LoadDroppedFiles();
        if (!m->blocked && m->panel.tab == MOKU_TAB_PUZZLES) {
            for (unsigned int i = 0; i < dropped.count; i++) add_set(m, dropped.paths[i]);
        }
        else if (!m->blocked) moku_files_open(&m->files, &m->tree, dropped.paths[0]);
        UnloadDroppedFiles(dropped);
    }
}

// has katago think about the position on screen, or about the next one of a game or a review
static void analyze(app* m) {
    if (!moku_review_update(&m->review, &m->tree)) m->review.running = false; // there is no memory for it
    moku_engine_poll(&m->engine);
    bool making = update_maker(m);
    moku_tree* t = making ? &m->maker.tree : &m->tree;
    if (t != m->thinking) moku_analyst_drop(&m->analyst, &m->engine);
    m->thinking = t;
    if (making) {
        m->analyst.visits = 0;
        m->analyst.profile = NULL;
        moku_analyst_update(&m->analyst, &m->engine, t, GetTime());
        return;
    }
    m->analyst.visits = m->settings.visits;
    m->analyst.next = moku_review_next(&m->review, &m->tree, &m->settings.review, &m->analyst.next_visits);
    moku_play_options o = m->settings.play;
    o.teach = o.teach && m->panel_w > 0; // the choice after a bad move is made in the panel
    if (m->panel_w == 0 && m->play.bad) moku_play_keep(&m->play, &m->tree);
    if (m->play.on) m->analyst.next = moku_play_next(&m->play, &m->tree, &o, m->settings.visits, &m->analyst.next_visits);
    bool guess = m->play.on && m->analyst.next == m->play.at && m->play.at->board.to_move != m->play.color;
    m->analyst.profile = guess ? moku_play_profile(m->play.rank) : NULL;
    moku_analyst_update(&m->analyst, &m->engine, &m->tree, GetTime());
    const moku_node* before = m->tree.cursor;
    moku_play_update(&m->play, &m->tree, &m->analyst, &o, GetTime());
    if (m->tree.cursor != before && m->tree.cursor->point != MOKU_NO_POINT) m->lands = GetTime() + (m->settings.animate ? MOKU_DROP : 0.0); // its move
    if (m->play.bad) m->panel.tab = MOKU_TAB_PLAY;
    if (m->play.over && m->tree.cursor == m->play.at && moku_tree_passes(&m->tree) >= 2 && !m->counted) {
        m->panel.tab = MOKU_TAB_PLAY; // which is there again after the count
        start_count(m);
    }
    m->counted = m->play.over;
    int speed = (int)fmin(m->analyst.speed * 60.0, 1e9);
    if (abs(speed - m->settings.speed) > m->settings.speed / 5) m->settings.speed = speed; // it changes a little all the time
}

// writes the settings when something changed them, except while their window is open
static void keep_settings(app* m) {
    moku_settings* s = &m->settings;
    if (m->window.open || memcmp(s, &m->saved, sizeof(*s)) == 0) {
        return;
    }
    bool moved = strcmp(s->katago, m->saved.katago) != 0 || strcmp(s->model, m->saved.model) != 0 || strcmp(s->config, m->saved.config) != 0
        || strcmp(s->human, m->saved.human) != 0;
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
        fprintf(stderr, "usage: moku [--katago path] [--model path] [--config path] [--human path] [game.sgf]\n");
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
    if (m.settings.sound) moku_sound_init();
    start_engine(&m);

    while (update_files(&m)) {
        moku_menu_update(&m.window);
        m.blocked = m.window.open || m.info.open || moku_files_busy(&m.files);
        m.item = MOKU_MENU_NONE;
        if (!m.blocked && moku_ui_command_held()) read_shortcuts(&m);
        else if (!m.blocked && !m.panel.typing && !m.panel.naming && m.panel.report.typing.box == 0) read_keys(&m); // unless something is being typed

        analyze(&m);
        update_puzzles(&m);

        lay_out(&m);
        read_mouse(&m);
        moku_score_update(&m.score, &m.tree);

        moku_ui_update();
        BeginDrawing();
        ClearBackground(MOKU_BACKGROUND);
        const moku_analysis* a = (m.analyst.on && !hidden(&m) && on_board(&m) == NULL) ? m.tree.cursor->analysis : NULL; // after the moves, which change the cursor
        float since = time_moving(&m);
        if (m.lands > 0.0 && GetTime() >= m.lands) {
            if (m.settings.sound) moku_sound_play();
            m.lands = 0.0;
        }
        draw_board(&m, a, since);
        draw_pass(&m, since);
        moku_ui_lock(m.blocked);
        draw_controls(&m, a);
        moku_ui_lock(false);
        moku_answer answer;
        bool answered = m.files.asking && moku_menu_ask(moku_files_name(&m.files), &answer);
        m.window.human = m.human[0] != '\0';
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
    moku_dialog_stop(&m.adding);
    moku_engine_stop(&m.engine);
    moku_panel_reset(&m.panel);
    moku_shelf_free(&m.panel.shelf);
    moku_review_reset(&m.review);
    moku_maker_stop(&m.maker, "");
    moku_tree_free(&m.tree);
    moku_sound_shutdown();
    moku_art_shutdown();
    moku_font_shutdown();
    CloseWindow();
    return 0;
}
