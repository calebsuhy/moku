#include "report.h"
#include "render.h"
#include "ui.h"
#include "../third_party/raygui.h"

#include <math.h>
#include <stdio.h>

// sizes in pixels
static const float gap = 10.0f;
static const float pad = 12.0f;
static const float row_height = 24.0f; // of the mistakes
static const float move_width = 6.0f;  // in the graph
static const Color lead_color = { 118, 130, 148, 255 };

// a box for a number; which tells the boxes apart, and value changes when typing is done
static void draw_number(moku_report* p, Rectangle r, int which, int max, int* value) {
    int shown = (p->typing == which) ? p->typed : *value;
    bool clicked = GuiValueBox(r, NULL, &shown, 0, max, p->typing == which);
    if (p->typing == which) {
        p->typed = shown;
        if (clicked || IsKeyPressed(KEY_ESCAPE)) {
            *value = (shown < 1) ? 1 : (shown > max) ? max : shown;
            p->typing = 0;
        }
    }
    else if (clicked && p->typing == 0) {
        p->typing = which;
        p->typed = *value;
    }
}

// how long this many visits take
static const char* time_text(double visits, double speed) {
    double minutes = visits / speed / 60.0;
    if (minutes < 0.75) return "less than a minute";
    if (minutes < 90.0) return TextFormat("about %.0f min", minutes);
    return TextFormat("about %.1f hours", minutes / 60.0);
}

// how deep to look, and the button with how far it is
static void draw_controls(moku_report* p, Rectangle r, const moku_tree* t, moku_review* review, moku_review_options* o) {
    static const int depths[] = { 50, 100, 400, 1000 };
    moku_ui_card(r);
    float x = r.x + pad;
    float y = r.y + pad;
    float width = r.width - 2.0f * pad;
    int chosen = -1;
    for (int i = 0; i < 4; i++) {
        if (o->visits == depths[i]) chosen = i;
    }
    int before = chosen;
    GuiToggleGroup((Rectangle){ x, y, (width - 66.0f) / 4.0f - 2.0f, 26.0f }, "Quick;Normal;Deep;Very deep", &chosen);
    if (chosen != before && chosen >= 0) o->visits = depths[chosen];
    draw_number(p, (Rectangle){ x + width - 62.0f, y, 62.0f, 26.0f }, 1, 1000000, &o->visits);

    // what the second step adds is worth knowing before it is turned on
    moku_review_options with = { o->visits, o->mistakes, true, o->taken };
    moku_review_options without = { o->visits, o->mistakes, false, o->taken };
    double extra = moku_review_progress(review, &with).visits - moku_review_progress(review, &without).visits;
    bool deep = o->visits >= MOKU_REVIEW_CHECK;
    bool here = moku_review_find(review, t->cursor) >= 0;
    y += 34.0f;
    if (deep) GuiDisable();
    GuiCheckBox((Rectangle){ x, y, 16.0f, 16.0f }, "Double-check the biggest mistakes", &o->check);
    GuiEnable();
    const char* note = deep ? "already this deep" : (here && extra > 0.0 && p->speed > 0.0) ? time_text(extra, p->speed) : "";
    moku_ui_text_right(note, x + width, y + 1.0f, MOKU_SMALL, MOKU_MUTED);

    if (review->n_all > review->n_line) {
        y += 24.0f;
        GuiCheckBox((Rectangle){ x, y, 16.0f, 16.0f }, "Include moves I took back", &o->taken);
    }

    y += 26.0f;
    moku_progress progress = moku_review_progress(review, o);
    bool two = o->check && !deep;
    char step[64] = "";
    const char* time = (p->speed > 0.0) ? time_text(progress.visits, p->speed) : "time unknown until KataGo has run";
    if (!p->ready) {
        snprintf(step, sizeof(step), "KataGo isn't running");
        time = "";
    }
    else if (review->running) {
        snprintf(step, sizeof(step), "%s%d of %d %s", !two ? "" : progress.checking ? "Step 2 of 2: " : "Step 1 of 2: ", progress.done,
            progress.total, progress.checking ? "mistakes" : "positions");
        if (p->paused) time = "paused, Space continues";
        else if (p->speed > 0.0) time = TextFormat("%s left", time);
    }
    else if (!here) {
        time = "";
    }
    else if (progress.visits == 0.0) {
        snprintf(step, sizeof(step), "Nothing left to review");
        time = "";
    }

    if (!review->running && (!p->ready || (here && progress.visits == 0.0))) GuiDisable();
    float button = here ? 116.0f : 156.0f;
    if (GuiButton((Rectangle){ x, y, button, 30.0f }, review->running ? "Stop" : here ? "Review game" : "Review this variation")) {
        if (review->running) review->running = false;
        else p->start = true;
    }
    GuiEnable();
    x += button + 12.0f;
    moku_ui_text(step, x, y, width - button - 12.0f, MOKU_SMALL, MOKU_TEXT);
    moku_ui_text(time, x, y + ((step[0] != '\0') ? 16.0f : 8.0f), width - button - 12.0f, MOKU_SMALL, MOKU_MUTED);
    if (review->running) {
        DrawRectangleRec((Rectangle){ r.x + pad, y + 36.0f, width, 4.0f }, MOKU_INSET);
        DrawRectangleRec((Rectangle){ r.x + pad, y + 36.0f, width * (float)progress.done / fmaxf((float)progress.total, 1.0f), 4.0f }, MOKU_ACCENT);
    }
}

// black's win rate as a line and the lead as bars, with a dot on each mistake; a click goes to that move
static void draw_graph(moku_report* p, Rectangle r, Vector2 mouse, moku_tree* t, const moku_review* review, moku_node* const* mistakes, int n_mistakes) {
    moku_ui_card(r);
    moku_ui_text("Black's win rate", r.x + pad, r.y + 9.0f, r.width, MOKU_SMALL, MOKU_ACCENT);
    moku_ui_text("Score lead", r.x + pad + 112.0f, r.y + 9.0f, r.width, MOKU_SMALL, lead_color);
    bool whole = p->whole;
    GuiCheckBox((Rectangle){ r.x + r.width - pad - 104.0f, r.y + 8.0f, 16.0f, 16.0f }, "Whole game", &p->whole);
    if (p->whole != whole) p->followed = NULL;

    // the move on screen, or the last one before the variation it is in
    const moku_node* node = t->cursor;
    while (node->parent != NULL && moku_review_find(review, node) == -1) {
        node = node->parent;
    }
    int current = moku_review_find(review, node);
    Rectangle bounds = { r.x + pad, r.y + 30.0f, r.width - 2.0f * pad, r.height - 30.0f - 8.0f };
    float step = (bounds.width - 12.0f) / fmaxf((float)(review->n_line - 1), 1.0f);
    if (!p->whole) step = fmaxf(step, move_width);
    if (p->followed != t->cursor) {
        p->followed = t->cursor;
        p->graph_scroll.x = moku_ui_follow(p->graph_scroll.x, 6.0f + (float)current * step, bounds.width, bounds.width / 5.0f);
    }
    Vector2 wheel = GetMouseWheelMoveV();
    float turn = (fabsf(wheel.x) > fabsf(wheel.y)) ? wheel.x : wheel.y;
    p->graph_scroll.x += turn * 4.0f * move_width * (float)CheckCollisionPointRec(mouse, bounds);
    Rectangle content = { 0.0f, 0.0f, 10.0f + (float)(review->n_line - 1) * step, 0.0f };
    Rectangle box = { bounds.x + 1.0f, bounds.y + 1.0f, bounds.width - 2.0f, bounds.height - 2.0f };
    if (content.width > box.width) box.height -= (float)GuiGetStyle(LISTVIEW, SCROLLBAR_WIDTH);
    Rectangle view; // only as high as the content, which has no height of its own
    GuiScrollPanel(bounds, NULL, content, &p->graph_scroll, &view);
    p->graph_scroll.y = 0.0f;
    float left = bounds.x + 6.0f + p->graph_scroll.x;
    float middle = box.y + box.height / 2.0f;
    float half = box.height / 2.0f - 5.0f;
    float most = 10.0f; // the lead that reaches the edge
    for (int i = 0; i < review->n_line; i++) {
        const moku_analysis* a = review->line[i]->analysis;
        if (a != NULL) most = fmaxf(most, fabsf(a->lead));
    }

    BeginScissorMode((int)box.x, (int)box.y, (int)box.width, (int)box.height);
    for (int i = 0; i < review->n_line; i++) {
        const moku_analysis* a = review->line[i]->analysis;
        if (a == NULL) continue;
        float height = half * fabsf(a->lead) / most;
        float bar = fminf(fmaxf(step * 0.8f, 1.0f), 8.0f);
        DrawRectangleRec((Rectangle){ left + (float)i * step - bar / 2.0f, (a->lead > 0.0f) ? middle - height : middle, bar, height }, lead_color);
    }
    DrawLineEx((Vector2){ box.x, middle }, (Vector2){ box.x + box.width, middle }, 1.0f, MOKU_MUTED);
    for (int i = 1; i < review->n_line; i++) {
        const moku_analysis* a = review->line[i - 1]->analysis;
        const moku_analysis* b = review->line[i]->analysis;
        if (a == NULL || b == NULL) continue;
        Vector2 from = { left + (float)(i - 1) * step, middle + half * (1.0f - 2.0f * a->winrate) };
        Vector2 to = { left + (float)i * step, middle + half * (1.0f - 2.0f * b->winrate) };
        DrawLineEx(from, to, 2.0f, MOKU_ACCENT);
    }
    for (int i = 0; i < n_mistakes; i++) {
        int at = moku_review_find(review, mistakes[i]);
        if (at == -1) continue; // it was taken back
        Vector2 pos = { left + (float)at * step, middle + half * (1.0f - 2.0f * mistakes[i]->analysis->winrate) };
        DrawCircleV(pos, 4.5f, MOKU_INSET);
        DrawCircleV(pos, 3.5f, MOKU_BAD);
    }
    float x = left + (float)current * step;
    DrawLineEx((Vector2){ x, box.y }, (Vector2){ x, box.y + box.height }, 1.5f, Fade(MOKU_TEXT, 0.75f));
    EndScissorMode();
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mouse, box)) {
        int i = (int)roundf((mouse.x - left) / step);
        t->cursor = review->line[(i < 0) ? 0 : (i >= review->n_line) ? review->n_line - 1 : i];
        p->followed = t->cursor; // it is in view already
    }
}

// the mistakes, the worst first; a click goes to the position before one
static void draw_mistakes(moku_report* p, Rectangle r, Vector2 mouse, moku_tree* t, const moku_review* review, moku_node* const* mistakes, int n, moku_review_options* o) {
    static const char* const titles[] = { "Move", "Played", "Best", "Points lost" };
    static const float columns[] = { 0.0f, 66.0f, 118.0f, 170.0f };
    moku_ui_card(r);
    float x = r.x + pad;
    float width = r.width - 2.0f * pad;
    moku_ui_text("Biggest mistakes", x, r.y + 13.0f, width, MOKU_BODY, MOKU_TEXT);
    draw_number(p, (Rectangle){ x + 118.0f, r.y + 8.0f, 36.0f, 24.0f }, 2, MOKU_MISTAKES_MAX, &o->mistakes);
    GuiToggleGroup((Rectangle){ x + width - 154.0f, r.y + 8.0f, 50.0f, 24.0f }, "Both;Black;White", &p->player);
    for (int i = 0; i < 4; i++) moku_ui_text(titles[i], x + columns[i], r.y + 38.0f, width, MOKU_SMALL, MOKU_MUTED);

    Rectangle list = { r.x, r.y + 56.0f, r.width, r.height - 56.0f - 26.0f };
    Rectangle view;
    int style = GuiGetStyle(DEFAULT, BORDER_WIDTH);
    GuiSetStyle(DEFAULT, BORDER_WIDTH, 0);
    GuiScrollPanel(list, NULL, (Rectangle){ 0.0f, 0.0f, r.width - 14.0f, (float)n * row_height }, &p->scroll, &view);
    GuiSetStyle(DEFAULT, BORDER_WIDTH, style);
    bool taken = o->taken && review->n_all > review->n_line; // which leaves less room for the bars
    float longest = width - columns[3] - (taken ? 134.0f : 66.0f);
    bool rough = false; // whether the mouse is on a number with a ~
    BeginScissorMode((int)view.x, (int)view.y, (int)view.width, (int)view.height);
    for (int i = 0; i < n; i++) {
        const moku_node* node = mistakes[i];
        const moku_node* before = node->parent;
        Rectangle row = { list.x, list.y + p->scroll.y + (float)i * row_height, list.width, row_height };
        bool exact = moku_review_exact(node);
        bool hovered = CheckCollisionPointRec(mouse, row) && CheckCollisionPointRec(mouse, view);
        if (hovered || t->cursor == before) DrawRectangleRec(row, MOKU_EDGE);
        if (hovered) {
            rough = !exact;
            if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) t->cursor = node->parent;
        }
        int number = 0;
        for (const moku_node* k = node; k != NULL; k = k->parent) number += k->color != MOKU_EMPTY;
        float lost = moku_analysis_lost(node);
        float y = row.y + 4.0f;
        moku_ui_text(TextFormat("%d", number), x, y, 40.0f, MOKU_BODY, MOKU_TEXT);
        DrawCircleV((Vector2){ x + 44.0f, row.y + row_height / 2.0f }, 6.0f, (node->color == MOKU_BLACK) ? BLACK : RAYWHITE);
        moku_ui_text(moku_ui_point(&node->board, node->point), x + columns[1], y, 50.0f, MOKU_BODY, MOKU_TEXT);
        if (before->analysis->n_moves > 0) {
            moku_ui_text(moku_ui_point(&node->board, before->analysis->moves[0].point), x + columns[2], y, 50.0f, MOKU_BODY, MOKU_TEXT);
        }
        moku_ui_text(TextFormat("%s%.1f", exact ? "" : "~", lost), x + columns[3], y, 50.0f, MOKU_BODY, MOKU_TEXT);
        if (moku_review_find(review, node) == -1) moku_ui_text_right("taken back", x + width - 4.0f, y + 1.0f, MOKU_SMALL, MOKU_MUTED);
        float bar = longest * lost / moku_analysis_lost(mistakes[0]);
        DrawRectangleRec((Rectangle){ x + columns[3] + 52.0f, row.y + 8.0f, bar, 8.0f }, moku_render_loss_color(lost));
    }
    EndScissorMode();

    const char* text = TextFormat("Points lost to mistakes: Black %.1f, White %.1f", moku_review_total(review, MOKU_BLACK),
        moku_review_total(review, MOKU_WHITE));
    if (rough) text = "~ means roughly, as this one isn't double-checked yet";
    else if (n == 0) text = "Moves that lose a point or more show up here";
    moku_ui_text(text, x, r.y + r.height - 21.0f, width, MOKU_SMALL, MOKU_MUTED);
}

void moku_report_draw(moku_report* p, Rectangle area, Vector2 mouse, moku_tree* t, moku_review* r, moku_review_options* o) {
    if (r->n_line == 0) {
        return; // there was no memory for it
    }
    moku_node* mistakes[MOKU_MISTAKES_MAX];
    int n = moku_review_mistakes(r, o, p->player, mistakes);
    float height = (r->n_all > r->n_line) ? 148.0f : 124.0f; // with a choice about moves that were taken back
    draw_controls(p, (Rectangle){ area.x, area.y, area.width, height }, t, r, o);
    float y = area.y + height + gap;
    draw_graph(p, (Rectangle){ area.x, y, area.width, 128.0f }, mouse, t, r, mistakes, n);
    y += 128.0f + gap;
    draw_mistakes(p, (Rectangle){ area.x, y, area.width, area.y + area.height - y }, mouse, t, r, mistakes, n, o);
}
