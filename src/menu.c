#include "menu.h"
#include "font.h"
#include "rules.h"
#include "sgf.h"
#include "ui.h"
#include "../third_party/raygui.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static const float pad = 20.0f;
static const float row = 38.0f;    // between the rows of a window
static const float height = 26.0f; // of buttons and boxes

moku_menu_item moku_menu_draw(float width, const char* name, bool changed, const char* message, const char* katago, Color light) {
    static const char* const labels[] = { "New", "Open", "Save", "Save as", "Count" };
    static const float widths[] = { 50.0f, 54.0f, 50.0f, 70.0f, 60.0f };
    DrawRectangleRec((Rectangle){ 0.0f, 0.0f, width, MOKU_MENU_HEIGHT }, MOKU_CARD);
    moku_menu_item item = MOKU_MENU_NONE;
    float x = 10.0f;
    float y = (MOKU_MENU_HEIGHT - height) / 2.0f;
    for (int i = 0; i < 5; i++) {
        if (moku_ui_button((Rectangle){ x, y, widths[i], height }, labels[i], false)) item = MOKU_MENU_NEW + i;
        x += widths[i] + 6.0f;
    }
    if (moku_ui_button((Rectangle){ width - 86.0f, y, 76.0f, height }, "Settings", false)) item = MOKU_MENU_SETTINGS;
    float right = width - 96.0f;
    if (katago[0] != '\0') {
        Rectangle box = { right - 280.0f, y, 280.0f, height };
        moku_ui_text_right(katago, box.x + box.width - 6.0f, box.y + 7.0f, MOKU_SMALL, MOKU_MUTED);
        DrawCircleV((Vector2){ box.x + box.width - 18.0f - MeasureTextEx(moku_font(), katago, MOKU_SMALL, 0.0f).x, box.y + height / 2.0f }, 4.0f, light);
        right = box.x;
    }

    bool told = message[0] != '\0';
    const char* text = told ? message : changed ? TextFormat("%s, edited", name) : name;
    moku_ui_text(text, x + 10.0f, y + 6.0f, right - x - 20.0f, MOKU_BODY, told ? MOKU_ACCENT : MOKU_MUTED);

    return item;
}

// dims everything and draws a card in the middle
static Rectangle draw_window(float w, float h) {
    float screen_w = (float)GetScreenWidth();
    float screen_h = (float)GetScreenHeight();
    DrawRectangleRec((Rectangle){ 0.0f, 0.0f, screen_w, screen_h }, Fade(BLACK, 0.6f));
    Rectangle r = { (float)(int)((screen_w - w) / 2.0f), (float)(int)((screen_h - h) / 2.0f), w, h };
    moku_ui_card(r);

    return r;
}

bool moku_menu_ask(const char* name, moku_answer* answer) {
    Rectangle r = draw_window(400.0f, 136.0f);
    float width = r.width - 2.0f * pad;
    moku_ui_text(TextFormat("Save the changes to %s?", name), r.x + pad, r.y + pad, width, MOKU_BODY, MOKU_TEXT);
    moku_ui_text("They are lost if you don't.", r.x + pad, r.y + pad + 24.0f, width, MOKU_SMALL, MOKU_MUTED);

    float y = r.y + r.height - pad - height;
    float right = r.x + r.width - pad;
    bool discard = moku_ui_button((Rectangle){ r.x + pad, y, 100.0f, height }, "Don't save", false);
    bool cancel = moku_ui_button((Rectangle){ right - 170.0f, y, 80.0f, height }, "Cancel", false) || IsKeyPressed(KEY_ESCAPE);
    bool save = moku_ui_button((Rectangle){ right - 80.0f, y, 80.0f, height }, "Save", true) || IsKeyPressed(KEY_ENTER);
    *answer = cancel ? MOKU_CANCEL : save ? MOKU_SAVE : MOKU_DISCARD;

    return discard || cancel || save;
}

// one of katago's files, with buttons to change it
static void draw_path(moku_settings_window* w, const char* label, char* path, const char* unset, Rectangle r) {
    moku_ui_text(label, r.x, r.y + 6.0f, 110.0f, MOKU_BODY, MOKU_MUTED);
    bool set = path[0] != '\0';
    const char* text = set ? GetFileName(path) : unset;
    moku_ui_text(text, r.x + 120.0f, r.y + 6.0f, r.width - 290.0f, MOKU_BODY, set ? MOKU_TEXT : MOKU_MUTED);
    if (moku_ui_button((Rectangle){ r.x + r.width - 74.0f, r.y, 74.0f, height }, "Choose", false)) w->choosing = path;
    if (set && moku_ui_button((Rectangle){ r.x + r.width - 156.0f, r.y, 74.0f, height }, "Clear", false)) path[0] = '\0';
}

// a row for choosing the rules, and one for komi; the controls start this far from the label
static const float indent = 120.0f;

static void draw_rules(float x, float y, int* rules) {
    moku_ui_text("Rules", x, y + 6.0f, indent, MOKU_BODY, MOKU_MUTED);
    *rules += moku_ui_steps((Rectangle){ x + indent, y, 180.0f, height }, "<", moku_rules[*rules].name, ">");
    *rules = (*rules + MOKU_N_RULES) % MOKU_N_RULES;
}

static void draw_komi(float x, float y, double* komi) {
    moku_ui_text("Komi", x, y + 6.0f, indent, MOKU_BODY, MOKU_MUTED);
    *komi += 0.5 * moku_ui_steps((Rectangle){ x + indent, y, 110.0f, height }, "-", TextFormat("%g", *komi), "+");
    *komi = (*komi < -150.0) ? -150.0 : (*komi > 150.0) ? 150.0 : *komi;
}

// three rows: which mistakes become puzzles, when missed ones come back, and how fast the others move
static void draw_puzzles(moku_settings_window* w, float x, float y, float width, float step, moku_study_options* o, moku_review_options* review) {
    moku_ui_text("Add mistakes of at least", x, y + 6.0f, 170.0f, MOKU_BODY, MOKU_MUTED);
    moku_ui_number(&w->typing, (Rectangle){ x + 164.0f, y, 40.0f, height }, 2 + MOKU_WAITS, MOKU_MISTAKES_MAX, &review->least);
    moku_ui_text("points, and at most", x + 214.0f, y + 6.0f, 140.0f, MOKU_BODY, MOKU_MUTED);
    moku_ui_number(&w->typing, (Rectangle){ x + 346.0f, y, 40.0f, height }, 3 + MOKU_WAITS, MOKU_MISTAKES_MAX, &review->most);
    moku_ui_text("from one game", x + 396.0f, y + 6.0f, 120.0f, MOKU_BODY, MOKU_MUTED);

    y += step;
    moku_ui_check(x, y + 5.0f, "Bring missed puzzles back after", &o->again);
    if (!o->again) GuiDisable();
    for (int i = 0; i < MOKU_WAITS; i++) {
        moku_ui_number(&w->typing, (Rectangle){ x + 206.0f + 46.0f * (float)i, y, 40.0f, height }, 2 + i, MOKU_WAIT_MAX, &o->waits[i]);
    }
    GuiEnable();
    moku_ui_text("days", x + 206.0f + 46.0f * MOKU_WAITS + 4.0f, y + 6.0f, 50.0f, MOKU_BODY, MOKU_MUTED);

    y += step;
    if (w->asking) {
        moku_ui_text("Forget all progress in every set?", x, y + 6.0f, width - 160.0f, MOKU_BODY, MOKU_ACCENT);
        bool cancel = moku_ui_button((Rectangle){ x + width - 156.0f, y, 74.0f, height }, "Cancel", false);
        w->reset = moku_ui_button((Rectangle){ x + width - 74.0f, y, 74.0f, height }, "Reset", true);
        if (cancel || w->reset) w->asking = false;
        return;
    }
    moku_ui_text("Speed", x, y + 6.0f, indent, MOKU_BODY, MOKU_MUTED);
    moku_ui_choice((Rectangle){ x + indent, y, 210.0f, height }, "Slow;Normal;Fast", &o->speed);
    if (moku_ui_button((Rectangle){ x + width - 140.0f, y, 140.0f, height }, "Reset all progress", false)) w->asking = true;
}

void moku_menu_settings(moku_settings_window* w, moku_settings* s) {
    static const int sizes[] = { 19, 13, 9 };
    float screen = (float)GetScreenHeight();
    float step = fminf(row, (screen - 224.0f) / 10.0f); // closer together when the window is small
    Rectangle r = draw_window(560.0f, 224.0f + 10.0f * step);
    float x = r.x + pad;
    float width = r.width - 2.0f * pad;
    float control = x + indent;
    float y = r.y + pad;

    moku_ui_title("KataGo", x, y, width, MOKU_BODY, MOKU_TEXT);
    y += 24.0f;
    static const char* const labels[] = { "Program", "Network", "Config", "Ranks" };
    char* paths[] = { s->katago, s->model, s->config, s->human };
    for (int i = 0; i < 4; i++) {
        draw_path(w, labels[i], paths[i], (i == 3 && !w->human) ? "not found, see the README" : "found by moku", (Rectangle){ x, y, width, height });
        y += step;
    }
    moku_ui_text("Visits", x, y + 6.0f, width, MOKU_BODY, MOKU_MUTED);
    moku_ui_number(&w->typing, (Rectangle){ control, y, 100.0f, height }, 1, 1000000, &s->visits);
    moku_ui_text("when it stops thinking about a position", control + 112.0f, y + 6.0f, width - 232.0f, MOKU_SMALL, MOKU_MUTED);

    y += step + 8.0f;
    moku_ui_title("New games", x, y, width, MOKU_BODY, MOKU_TEXT);
    y += 24.0f;
    moku_ui_text("Board", x, y + 6.0f, width, MOKU_BODY, MOKU_MUTED);
    int size = (s->size == 9) ? 2 : (s->size == 13) ? 1 : 0;
    moku_ui_choice((Rectangle){ control, y, 240.0f, height }, "19 x 19;13 x 13;9 x 9", &size);
    s->size = sizes[size];
    y += step;
    draw_rules(x, y, &s->rules);
    y += step;
    draw_komi(x, y, &s->komi);

    y += step + 8.0f;
    moku_ui_title("Puzzles", x, y, width, MOKU_BODY, MOKU_TEXT);
    y += 24.0f;
    draw_puzzles(w, x, y, width, step, &s->study, &s->review);

    y += 3.0f * step + 8.0f;
    moku_ui_title("Moves", x, y, width, MOKU_BODY, MOKU_TEXT);
    y += 24.0f;
    moku_ui_check(x, y + 5.0f, "Animations", &s->animate);
    moku_ui_check(control, y + 5.0f, "Stone sound", &s->sound);
    if (moku_ui_button((Rectangle){ r.x + r.width - pad - 80.0f, y, 80.0f, height }, "Done", true) || IsKeyPressed(KEY_ESCAPE)) {
        w->open = false;
        w->typing.box = 0;
        w->asking = false;
    }
}

static const char* const info_ids[MOKU_INFO_FIELDS] = { "PB", "BR", "PW", "WR", "RE" };

void moku_menu_open_info(moku_info_window* w, const moku_tree* t) {
    *w = (moku_info_window){ .open = true, .typing = -1 };
    for (int i = 0; i < MOKU_INFO_FIELDS; i++) {
        moku_sgf_info(w->text[i], MOKU_INFO_MAX, t, info_ids[i]);
    }
    w->rules = moku_rules_find(t->root);
    w->komi = moku_rules_komi(t->root);
}

void moku_menu_info(moku_info_window* w, moku_tree* t) {
    static const char* const labels[MOKU_INFO_FIELDS] = { "Black", "Black's rank", "White", "White's rank", "Result" };
    Rectangle r = draw_window(460.0f, 294.0f);
    float x = r.x + pad;
    float y = r.y + pad;
    if (IsKeyPressed(KEY_TAB)) w->typing = (w->typing + 1) % MOKU_INFO_FIELDS;
    for (int i = 0; i < MOKU_INFO_FIELDS; i++) {
        moku_ui_text(labels[i], x, y + 6.0f, indent, MOKU_BODY, MOKU_MUTED);
        Rectangle box = { x + indent, y, r.width - 2.0f * pad - indent, height };
        moku_font_need(w->text[i]);
        if (GuiTextBox(box, w->text[i], MOKU_INFO_MAX, w->typing == i)) w->typing = (w->typing == i) ? -1 : i;
        y += row;
    }
    draw_rules(x, y, &w->rules);
    y += row;
    draw_komi(x, y, &w->komi);

    float right = r.x + r.width - pad;
    bool cancel = moku_ui_button((Rectangle){ right - 156.0f, y, 74.0f, height }, "Cancel", false) || IsKeyPressed(KEY_ESCAPE);
    bool done = moku_ui_button((Rectangle){ right - 74.0f, y, 74.0f, height }, "Done", true);
    if (cancel || done) w->open = false;
    if (!done) {
        return;
    }

    // only what was changed goes in the file
    for (int i = 0; i < MOKU_INFO_FIELDS; i++) {
        char before[MOKU_INFO_MAX];
        moku_sgf_info(before, sizeof(before), t, info_ids[i]);
        if (strcmp(w->text[i], before) != 0) moku_sgf_set_text(t, t->root, info_ids[i], w->text[i]);
    }
    bool komi = w->komi != moku_rules_komi(t->root);
    bool rules = w->rules != moku_rules_find(t->root);
    if (komi) moku_sgf_set_text(t, t->root, "KM", TextFormat("%g", w->komi));
    if (rules) moku_sgf_set_text(t, t->root, "RU", moku_rules[w->rules].name);
    if (komi || rules) moku_tree_forget_analysis(t);
}

void moku_menu_update(moku_settings_window* w) {
    if (w->choosing == NULL) {
        return;
    }
    if (!w->open) {
        moku_dialog_stop(&w->dialog);
        w->choosing = NULL;
        return;
    }
    if (w->dialog.state == MOKU_DIALOG_CLOSED) moku_dialog_open(&w->dialog);
    moku_dialog_poll(&w->dialog);
    if (w->dialog.state == MOKU_DIALOG_OPEN) {
        return;
    }
    if (w->dialog.state == MOKU_DIALOG_CHOSEN) strcpy(w->choosing, w->dialog.path);
    w->dialog.state = MOKU_DIALOG_CLOSED;
    w->choosing = NULL;
}
