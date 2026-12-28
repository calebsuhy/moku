#include "menu.h"
#include "ui.h"
#include "../third_party/raygui.h"

#include <string.h>

static const float pad = 20.0f;
static const float row = 38.0f;    // between the rows of the settings
static const float height = 26.0f; // of buttons and boxes

moku_menu_item moku_menu_draw(float width, const char* name, bool changed, const char* message) {
    static const char* const labels[] = { "New", "Open", "Save", "Save as" };
    static const float widths[] = { 50.0f, 54.0f, 50.0f, 70.0f };
    DrawRectangleRec((Rectangle){ 0.0f, 0.0f, width, MOKU_MENU_HEIGHT }, MOKU_CARD);
    moku_menu_item item = MOKU_MENU_NONE;
    float x = 10.0f;
    float y = (MOKU_MENU_HEIGHT - height) / 2.0f;
    for (int i = 0; i < 4; i++) {
        if (GuiButton((Rectangle){ x, y, widths[i], height }, labels[i])) item = MOKU_MENU_NEW + i;
        x += widths[i] + 6.0f;
    }
    if (GuiButton((Rectangle){ width - 86.0f, y, 76.0f, height }, "Settings")) item = MOKU_MENU_SETTINGS;

    bool told = message[0] != '\0';
    const char* text = told ? message : changed ? TextFormat("%s, edited", name) : name;
    moku_ui_text(text, x + 10.0f, y + 6.0f, width - x - 110.0f, MOKU_BODY, told ? MOKU_ACCENT : MOKU_MUTED);

    return item;
}

// dims everything and draws a card in the middle
static Rectangle draw_window(float w, float h) {
    float screen_w = (float)GetScreenWidth();
    float screen_h = (float)GetScreenHeight();
    DrawRectangleRec((Rectangle){ 0.0f, 0.0f, screen_w, screen_h }, Fade(BLACK, 0.6f));
    Rectangle r = { (float)(int)((screen_w - w) / 2.0f), (float)(int)((screen_h - h) / 2.0f), w, h };
    moku_ui_card(r);
    DrawRectangleRoundedLinesEx(r, 16.0f / h, 8, 1.0f, MOKU_EDGE);

    return r;
}

bool moku_menu_ask(const char* name, moku_answer* answer) {
    Rectangle r = draw_window(400.0f, 136.0f);
    float width = r.width - 2.0f * pad;
    moku_ui_text(TextFormat("Save the changes to %s?", name), r.x + pad, r.y + pad, width, MOKU_BODY, MOKU_TEXT);
    moku_ui_text("They are lost if you don't.", r.x + pad, r.y + pad + 24.0f, width, MOKU_SMALL, MOKU_MUTED);

    float y = r.y + r.height - pad - height;
    float right = r.x + r.width - pad;
    bool discard = GuiButton((Rectangle){ r.x + pad, y, 100.0f, height }, "Don't save");
    bool cancel = GuiButton((Rectangle){ right - 170.0f, y, 80.0f, height }, "Cancel") || IsKeyPressed(KEY_ESCAPE);
    bool save = GuiButton((Rectangle){ right - 80.0f, y, 80.0f, height }, "Save") || IsKeyPressed(KEY_ENTER);
    *answer = cancel ? MOKU_CANCEL : save ? MOKU_SAVE : MOKU_DISCARD;

    return discard || cancel || save;
}

// one of katago's files, with buttons to change it
static void draw_path(moku_settings_window* w, const char* label, char* path, Rectangle r) {
    moku_ui_text(label, r.x, r.y + 6.0f, 110.0f, MOKU_BODY, MOKU_TEXT);
    bool set = path[0] != '\0';
    const char* text = set ? GetFileName(path) : "found by moku";
    moku_ui_text(text, r.x + 120.0f, r.y + 6.0f, r.width - 290.0f, MOKU_BODY, set ? MOKU_TEXT : MOKU_MUTED);
    if (GuiButton((Rectangle){ r.x + r.width - 74.0f, r.y, 74.0f, height }, "Choose")) w->choosing = path;
    if (set && GuiButton((Rectangle){ r.x + r.width - 156.0f, r.y, 74.0f, height }, "Clear")) path[0] = '\0';
}

bool moku_menu_settings(moku_settings_window* w, moku_settings* s) {
    static const int sizes[] = { 19, 13, 9 };
    Rectangle r = draw_window(560.0f, 346.0f);
    float x = r.x + pad;
    float width = r.width - 2.0f * pad;
    float control = x + 120.0f;
    float y = r.y + pad;

    moku_ui_text("KataGo", x, y, width, MOKU_SMALL, MOKU_MUTED);
    y += 22.0f;
    draw_path(w, "Program", s->katago, (Rectangle){ x, y, width, height });
    y += row;
    draw_path(w, "Network", s->model, (Rectangle){ x, y, width, height });
    y += row;
    draw_path(w, "Config", s->config, (Rectangle){ x, y, width, height });
    y += row;
    moku_ui_text("Visits", x, y + 6.0f, width, MOKU_BODY, MOKU_TEXT);
    if (!w->typing) w->visits = s->visits;
    if (GuiValueBox((Rectangle){ control, y, 100.0f, height }, NULL, &w->visits, 0, 1000000, w->typing)) w->typing = !w->typing;
    moku_ui_text("when it stops thinking about a position", control + 112.0f, y + 6.0f, width - 232.0f, MOKU_SMALL, MOKU_MUTED);

    y += row + 8.0f;
    moku_ui_text("New games", x, y, width, MOKU_SMALL, MOKU_MUTED);
    y += 22.0f;
    moku_ui_text("Board", x, y + 6.0f, width, MOKU_BODY, MOKU_TEXT);
    int size = (s->size == 9) ? 2 : (s->size == 13) ? 1 : 0;
    GuiComboBox((Rectangle){ control, y, 170.0f, height }, "19 x 19;13 x 13;9 x 9", &size);
    s->size = sizes[size];
    y += row;
    moku_ui_text("Rules", x, y + 6.0f, width, MOKU_BODY, MOKU_TEXT);
    GuiComboBox((Rectangle){ control, y, 170.0f, height }, TextJoin((char**)moku_rules, MOKU_N_RULES, ";"), &s->rules);
    y += row;
    moku_ui_text("Komi", x, y + 6.0f, width, MOKU_BODY, MOKU_TEXT);
    if (GuiButton((Rectangle){ control, y, height, height }, "-") && s->komi > -150.0) s->komi -= 0.5;
    moku_ui_text(TextFormat("%g", s->komi), control + height + 12.0f, y + 6.0f, 60.0f, MOKU_BODY, MOKU_TEXT);
    if (GuiButton((Rectangle){ control + 80.0f, y, height, height }, "+") && s->komi < 150.0) s->komi += 0.5;

    bool done = GuiButton((Rectangle){ r.x + r.width - pad - 80.0f, y, 80.0f, height }, "Done") || IsKeyPressed(KEY_ESCAPE);
    if (done) {
        w->open = false;
        w->typing = false;
    }
    if (!w->typing) s->visits = (w->visits < 1) ? 1 : (w->visits > 1000000) ? 1000000 : w->visits;

    return done;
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
