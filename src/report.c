#include "report.h"
#include "maker.h"
#include "font.h"
#include "render.h"
#include "ui.h"
#include "../third_party/raygui.h"

#include <math.h>
#include <stdio.h>

// sizes in pixels
static const float gap = 10.0f;
static const float pad = 14.0f;
static const float row_height = 24.0f; // of the mistakes
static const float move_width = 6.0f;  // in the graph
static const float gutter = 34.0f; // for the numbers next to the graph
static const Color lead_color = { 122, 122, 130, 255 };

static int move_number(const moku_node* node) {
    int number = 0;
    for (; node != NULL; node = node->parent) number += node->color != MOKU_EMPTY;

    return number;
}

// what a variation is shown with, and where it leaves the game
typedef struct variation {
    moku_node* nodes[256]; // from the last position of the game to the end of the variation
    int n;
    int moves;             // from there to the position on screen, or 0 on the game itself
    int from;              // where that position is in the game
} variation;

static variation find_variation(const moku_review* review, const moku_tree* t) {
    variation v = { 0 };
    moku_node* node = t->cursor;
    while (node->parent != NULL && moku_review_find(review, node) == -1) {
        node = node->parent;
        v.moves++;
    }
    v.from = moku_review_find(review, node);
    if (v.moves == 0 || v.moves >= 256) {
        return v;
    }
    node = t->cursor;
    for (int i = v.moves; i >= 0; i--, node = node->parent) v.nodes[i] = node;
    v.n = v.moves + 1;
    for (node = t->cursor->first_child; node != NULL && v.n < 256; node = node->first_child) v.nodes[v.n++] = node;

    return v;
}

// how long this many visits take
static const char* time_text(double visits, double speed) {
    double minutes = visits / speed / 60.0;
    if (minutes < 0.75) return "less than a minute";
    if (minutes < 90.0) return TextFormat("about %.0f min", minutes);
    return TextFormat("about %.1f hours", minutes / 60.0);
}

static void draw_progress(Rectangle r, const moku_progress* progress) {
    DrawRectangleRounded(r, 1.0f, 4, MOKU_INSET);
    r.width *= (float)progress->done / fmaxf((float)progress->total, 1.0f);
    DrawRectangleRounded(r, 1.0f, 4, MOKU_ACCENT);
}

// in place of the controls while the position on screen isn't one of the game
static void draw_exploring(const moku_report* p, Rectangle r, moku_tree* t, moku_review* review, const moku_review_options* o, const variation* v) {
    moku_ui_card(r);
    float x = r.x + pad;
    float width = r.width - 2.0f * pad;
    moku_node* game = review->line[v->from];
    const moku_analysis* here = t->cursor->analysis;
    const moku_analysis* before = game->analysis;
    moku_ui_title("Trying a variation", x, r.y + pad, width, MOKU_BODY, MOKU_TEXT);
    moku_ui_text_right(TextFormat("%d move%s from move %d", v->moves, (v->moves == 1) ? "" : "s", move_number(game)), x + width, r.y + pad + 1.0f, MOKU_SMALL, MOKU_MUTED);
    const char* text = (p->ready && !p->paused) ? "KataGo is thinking" : "";
    if (here != NULL && before != NULL) {
        text = TextFormat("Black's win rate is %.0f%% here, and was %.0f%% in the game", here->winrate * 100.0f, before->winrate * 100.0f);
    }
    moku_ui_text(text, x, r.y + pad + 26.0f, width, MOKU_BODY, MOKU_MUTED);

    float half = (width - gap) / 2.0f;
    float y = r.y + r.height - pad - 32.0f;
    bool other = moku_ui_button((Rectangle){ x + half + gap, y, half, 32.0f }, review->running ? "Stop the review" : "Review this variation", false);
    if (review->running) {
        moku_progress progress = moku_review_progress(review, o);
        draw_progress((Rectangle){ x, y + 38.0f, width, 3.0f }, &progress);
    }
    if (moku_ui_button((Rectangle){ x, y, half, 32.0f }, "Back to the game", true)) t->cursor = game;
    if (!other) {
        return;
    }
    if (!review->running) moku_review_start(review, t);
    review->running = false; // it starts once its options are chosen
}

// how deep to look, and the button with how far it is
static void draw_controls(moku_report* p, Rectangle r, moku_review* review, moku_review_options* o) {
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
    moku_ui_choice((Rectangle){ x, y, width - 70.0f, 28.0f }, "Quick;Normal;Deep;Very deep", &chosen);
    if (chosen != before && chosen >= 0) o->visits = depths[chosen];
    moku_ui_number(&p->typing, (Rectangle){ x + width - 62.0f, y, 62.0f, 28.0f }, 1, 1000000, &o->visits);

    // what the second step adds is worth knowing before it is turned on
    moku_review_options with = *o;
    with.check = true;
    moku_review_options without = *o;
    without.check = false;
    double extra = moku_review_progress(review, &with).visits - moku_review_progress(review, &without).visits;
    bool deep = o->visits >= MOKU_REVIEW_CHECK;
    y += 39.0f;
    if (deep) GuiDisable();
    moku_ui_check(x, y, "Double-check the biggest mistakes", &o->check);
    GuiEnable();
    const char* note = deep ? "already this deep" : (extra > 0.0 && p->speed > 0.0) ? time_text(extra, p->speed) : "";
    moku_ui_text_right(note, x + width, y + 1.0f, MOKU_SMALL, MOKU_MUTED);

    if (review->n_all > review->n_line) {
        y += 24.0f;
        moku_ui_check(x, y, "Include moves I took back", &o->taken);
    }

    y += 28.0f;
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
    else if (progress.visits == 0.0) {
        snprintf(step, sizeof(step), "Every move is already this deep");
        time = "";
    }

    if (!review->running && (!p->ready || progress.visits == 0.0)) GuiDisable();
    float button = 116.0f;
    Rectangle place = { x, y, button, 32.0f };
    if (moku_ui_button(place, review->running ? "Stop" : "Review game", !review->running)) {
        if (review->running) review->running = false;
        else p->start = true;
    }
    GuiEnable();
    x += button + 14.0f;
    moku_ui_text(step, x, y, width - button - 12.0f, MOKU_SMALL, MOKU_TEXT);
    moku_ui_text(time, x, y + ((step[0] != '\0') ? 16.0f : 8.0f), width - button - 12.0f, MOKU_SMALL, MOKU_MUTED);
    if (review->running) {
        draw_progress((Rectangle){ r.x + pad, y + 38.0f, width, 3.0f }, &progress);
    }
}

// black's win rate between two of n positions, on a line through all of them without corners or overshoot, or -1 without one
static float curve(moku_node* const* line, int n, float at) {
    int i = (int)floorf(at);
    float value[4];
    for (int j = 0; j < 4; j++) {
        int k = i - 1 + j;
        const moku_analysis* a = (k >= 0 && k < n) ? line[k]->analysis : NULL;
        value[j] = (a != NULL) ? a->winrate : -1.0f;
    }
    if (value[1] < 0.0f) return -1.0f;
    float t = at - (float)i;
    if (value[2] < 0.0f) return (t < 0.001f) ? value[1] : -1.0f;
    float rise = value[2] - value[1];
    float before = (value[0] < 0.0f) ? rise : value[1] - value[0];
    float after = (value[3] < 0.0f) ? rise : value[3] - value[2];
    float from = (before * rise <= 0.0f) ? 0.0f : 2.0f * before * rise / (before + rise);
    float to = (after * rise <= 0.0f) ? 0.0f : 2.0f * after * rise / (after + rise);

    return value[1] + t * (from + t * (3.0f * rise - 2.0f * from - to + t * (from + to - 2.0f * rise)));
}

// black's win rate in n positions, the first of which is at left
static void draw_curve(moku_node* const* line, int n, Rectangle box, float left, float step, float middle, float half, bool game) {
    Vector2 points[512];
    int n_points = 0;
    for (float x = fmaxf(box.x, left); x <= box.x + box.width + 2.0f && n_points < 512; x += 2.0f) {
        float value = curve(line, n, (x - left) / step);
        if (value < 0.0f) {
            if (n_points > 1) DrawSplineLinear(points, n_points, 2.0f, game ? MOKU_TEXT : MOKU_MUTED);
            n_points = 0;
            continue;
        }
        float y = middle + half * (1.0f - 2.0f * value);
        points[n_points++] = (Vector2){ x, y };
        if (game) DrawRectangleGradientV((int)x, (int)y, 2, (int)(middle + half - y), Fade(MOKU_TEXT, 0.16f), Fade(MOKU_TEXT, 0.02f));
    }
    if (n_points > 1) DrawSplineLinear(points, n_points, 2.0f, game ? MOKU_TEXT : MOKU_MUTED);
}

// black's win rate as a line and the lead as bars, with a dot on each mistake; a click goes to that move
static void draw_graph(moku_report* p, Rectangle r, Vector2 mouse, moku_tree* t, const moku_review* review, const variation* v, moku_node* const* mistakes, int n_mistakes) {
    moku_ui_card(r);
    moku_ui_title("Black's win rate", r.x + pad, r.y + pad, r.width, MOKU_BODY, MOKU_TEXT);
    bool whole = p->whole;
    moku_ui_check(r.x + r.width - pad - 22.0f - MeasureTextEx(moku_font(), "Whole game", MOKU_BODY, 0.0f).x, r.y + pad, "Whole game", &p->whole);
    if (p->whole != whole) p->followed = NULL;

    int current = v->from + v->moves; // the position on screen
    int longest = (v->from + v->n > review->n_line) ? v->from + v->n : review->n_line;
    Rectangle bounds = { r.x + pad + gutter, r.y + 36.0f, r.width - 2.0f * pad - gutter, r.height - 36.0f - 6.0f };
    float step = (bounds.width - 12.0f) / fmaxf((float)(longest - 1), 1.0f);
    if (!p->whole) step = fmaxf(step, move_width);
    if (p->followed != t->cursor) {
        p->followed = t->cursor;
        p->graph_scroll.x = moku_ui_follow(p->graph_scroll.x, 6.0f + (float)current * step, bounds.width, bounds.width / 5.0f);
    }
    Vector2 wheel = GetMouseWheelMoveV();
    float turn = (fabsf(wheel.x) > fabsf(wheel.y)) ? wheel.x : wheel.y;
    p->graph_scroll.x += turn * 4.0f * move_width * (float)CheckCollisionPointRec(mouse, bounds);
    Rectangle content = { 0.0f, 0.0f, 10.0f + (float)(longest - 1) * step, 0.0f };
    Rectangle box = { bounds.x + 1.0f, bounds.y + 1.0f, bounds.width - 2.0f, bounds.height - 2.0f };
    if (content.width > box.width) box.height -= (float)GuiGetStyle(LISTVIEW, SCROLLBAR_WIDTH);
    moku_ui_scroll(bounds, content, &p->graph_scroll);
    p->graph_scroll.y = 0.0f;
    float left = bounds.x + 6.0f + p->graph_scroll.x;
    box.height = bounds.height - 12.0f; // the same with and without a scroll bar
    float strip = 28.0f; // for the lead, under the win rate
    float half = (box.height - strip - 14.0f) / 2.0f;
    float middle = box.y + 4.0f + half;
    float base = box.y + box.height - strip / 2.0f;
    float most = 10.0f; // the lead that reaches the edge
    for (int i = 0; i < review->n_line; i++) {
        const moku_analysis* a = review->line[i]->analysis;
        if (a != NULL) most = fmaxf(most, fabsf(a->lead));
    }

    for (int i = 0; i < 3; i++) {
        float y = middle + half * (float)(i - 1) * 0.5f;
        DrawRectangleRec((Rectangle){ box.x, y, box.width, 1.0f }, (i == 1) ? MOKU_EDGE : MOKU_LINE);
        if (i == 1 || half > 26.0f) moku_ui_text_right(TextFormat("%d%%", 75 - 25 * i), box.x - 8.0f, y - 6.0f, 11.0f, MOKU_FAINT);
    }
    moku_ui_text_right("Lead", box.x - 8.0f, base - 6.0f, 11.0f, MOKU_FAINT);

    BeginScissorMode((int)box.x, (int)box.y, (int)box.width, (int)box.height);
    float bar = fminf(fmaxf(step * 0.6f, 1.0f), 6.0f);
    DrawRectangleRec((Rectangle){ box.x, base, box.width, 1.0f }, MOKU_LINE);
    for (int i = 0; i < review->n_line; i++) {
        const moku_analysis* a = review->line[i]->analysis;
        if (a == NULL) continue;
        float height = strip / 2.0f * fabsf(a->lead) / most;
        DrawRectangleRec((Rectangle){ left + (float)i * step - bar / 2.0f, (a->lead > 0.0f) ? base - height : base, bar, height }, lead_color);
    }
    draw_curve(review->line, review->n_line, box, left, step, middle, half, true);
    draw_curve(v->nodes, v->n, box, left + (float)v->from * step, step, middle, half, false);
    for (int i = 0; i < n_mistakes; i++) {
        int at = moku_review_find(review, mistakes[i]);
        if (at == -1) continue; // it was taken back
        Vector2 pos = { left + (float)at * step, middle + half * (1.0f - 2.0f * mistakes[i]->analysis->winrate) };
        DrawCircleV(pos, 5.0f, MOKU_CARD);
        DrawCircleV(pos, 3.5f, MOKU_BAD);
    }
    float x = left + (float)current * step;
    DrawLineEx((Vector2){ x, box.y }, (Vector2){ x, box.y + box.height }, 1.0f, MOKU_ACCENT);
    const moku_analysis* now = t->cursor->analysis;
    if (now != NULL) DrawCircleV((Vector2){ x, middle + half * (1.0f - 2.0f * now->winrate) }, 4.0f, MOKU_ACCENT);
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
    moku_ui_title("Biggest mistakes", x, r.y + 16.0f, width, MOKU_BODY, MOKU_TEXT);
    moku_ui_number(&p->typing, (Rectangle){ x + 122.0f, r.y + 10.0f, 36.0f, 26.0f }, 2, MOKU_MISTAKES_MAX, &o->mistakes);
    moku_ui_choice((Rectangle){ x + width - 160.0f, r.y + 10.0f, 160.0f, 26.0f }, "Both;Black;White", &p->player);
    for (int i = 0; i < 4; i++) moku_ui_text(titles[i], x + columns[i], r.y + 46.0f, width, MOKU_SMALL, MOKU_MUTED);
    bool any = false;
    for (int i = 0; i < n; i++) any = any || moku_maker_takes(mistakes[i], (float)o->least);
    bool idle = p->ready && !review->running && !p->making;
    if (!p->making && (!idle || !any)) GuiDisable();
    if (moku_ui_button((Rectangle){ x + width - 96.0f, r.y + 41.0f, 96.0f, 22.0f }, p->making ? "Stop" : "Add the worst", false)) p->add = true;
    GuiEnable();

    Rectangle list = { r.x, r.y + 64.0f, r.width, r.height - 64.0f - 28.0f };
    Rectangle view = moku_ui_scroll(list, (Rectangle){ 0.0f, 0.0f, r.width - 14.0f, (float)n * row_height }, &p->scroll);
    bool taken = o->taken && review->n_all > review->n_line; // which leaves less room for the bars
    float longest = width - columns[3] - (taken ? 160.0f : 92.0f);
    bool locked = GuiIsLocked(); // by a window
    bool rough = false; // whether the mouse is on a number with a ~
    BeginScissorMode((int)view.x, (int)view.y, (int)view.width, (int)view.height);
    for (int i = 0; i < n; i++) {
        const moku_node* node = mistakes[i];
        const moku_node* before = node->parent;
        Rectangle row = { list.x, list.y + p->scroll.y + (float)i * row_height, list.width, row_height };
        bool exact = moku_review_exact(node);
        bool hovered = CheckCollisionPointRec(mouse, row) && CheckCollisionPointRec(mouse, view);
        if (hovered || t->cursor == before) DrawRectangleRounded((Rectangle){ row.x + 6.0f, row.y, row.width - 12.0f, row.height }, 0.4f, 6, MOKU_LINE);
        if (hovered) {
            rough = !exact;
            if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && mouse.x < x + width - 26.0f) t->cursor = node->parent;
        }
        float lost = moku_analysis_lost(node);
        float y = row.y + 4.0f;
        moku_ui_text(TextFormat("%d", move_number(node)), x, y, 40.0f, MOKU_BODY, MOKU_TEXT);
        moku_ui_stone((Vector2){ x + 44.0f, row.y + row_height / 2.0f }, 6.0f, node->color);
        moku_ui_text(moku_ui_point(&node->board, node->point), x + columns[1], y, 50.0f, MOKU_BODY, MOKU_TEXT);
        if (before->analysis->n_moves > 0) {
            moku_ui_text(moku_ui_point(&node->board, before->analysis->moves[0].point), x + columns[2], y, 50.0f, MOKU_BODY, MOKU_TEXT);
        }
        moku_ui_text(TextFormat("%s%.1f", exact ? "" : "~", lost), x + columns[3], y, 50.0f, MOKU_BODY, MOKU_TEXT);
        if (moku_review_find(review, node) == -1) moku_ui_text_right("taken back", x + width - 30.0f, y + 1.0f, MOKU_SMALL, MOKU_MUTED);
        float bar = longest * lost / moku_analysis_lost(mistakes[0]);
        DrawRectangleRounded((Rectangle){ x + columns[3] + 52.0f, row.y + 10.0f, bar, 4.0f }, 1.0f, 4, moku_render_loss_color(lost));

        // a button to make a puzzle from it, or a tick when there is one
        if (moku_maker_has(node, p->books)) {
            moku_ui_tick(x + width - 18.0f, row.y + 4.0f, MOKU_MUTED);
            continue;
        }
        if (!hovered) GuiLock(); // what is scrolled out of the view can't be clicked
        if (!idle || !moku_maker_takes(node, 1.0f)) GuiDisable();
        if (moku_ui_button((Rectangle){ x + width - 20.0f, row.y + 2.0f, 20.0f, 20.0f }, "+", false)) {
            p->add = true;
            p->one = mistakes[i];
        }
        GuiEnable();
        if (!locked) GuiUnlock();
    }
    EndScissorMode();

    const char* text = TextFormat("Points lost to mistakes: Black %.1f, White %.1f", moku_review_total(review, MOKU_BLACK),
        moku_review_total(review, MOKU_WHITE));
    if (p->note[0] != '\0') text = p->note;
    if (rough) text = "~ means roughly, as this one isn't double-checked yet";
    else if (n == 0) text = "Moves that lose a point or more show up here";
    moku_ui_text(text, x, r.y + r.height - 23.0f, width, MOKU_SMALL, MOKU_MUTED);
}

void moku_report_draw(moku_report* p, Rectangle area, Vector2 mouse, moku_tree* t, moku_review* r, moku_review_options* o) {
    if (r->n_line == 0) {
        return; // there was no memory for it
    }
    moku_node* mistakes[MOKU_MISTAKES_MAX];
    int n = moku_review_mistakes(r, o, p->player, mistakes);
    float height = (r->n_all > r->n_line) ? 154.0f : 128.0f; // with a choice about moves that were taken back
    Rectangle top = { area.x, area.y, area.width, height };
    variation v = find_variation(r, t);
    if (v.moves > 0 && p->typing.box == 1) p->typing.box = 0; // its box is gone
    if (v.moves > 0) draw_exploring(p, top, t, r, o, &v);
    else draw_controls(p, top, r, o);
    if (v.moves > 0) v = find_variation(r, t); // which one of its buttons may have changed
    float y = area.y + height + gap;
    float graph = fmaxf(130.0f, area.height * 0.325f);
    draw_graph(p, (Rectangle){ area.x, y, area.width, graph }, mouse, t, r, &v, mistakes, n);
    y += graph + gap;
    draw_mistakes(p, (Rectangle){ area.x, y, area.width, area.y + area.height - y }, mouse, t, r, mistakes, n, o);
}
