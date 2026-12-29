#include "shelf.h"
#include "font.h"
#include "maker.h"
#include "render.h"
#include "sgf.h"
#include "ui.h"
#include "../third_party/raygui.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// sizes in pixels
static const float pad = 14.0f;
static const float gap = 8.0f;
static const float row_height = 52.0f;
static const float line_height = 18.0f;
static const float square = 34.0f; // from one number in the overview to the next

// counts the solved puzzles of each set
static void count(moku_shelf* s) {
    free(s->tallies);
    s->tallies = calloc((size_t)s->books.n + 1, sizeof(*s->tallies));
    for (int i = 0; s->tallies != NULL && i < s->books.n; i++) {
        for (size_t k = 0; k < s->books.list[i].n; k++) {
            const moku_record* r = moku_study_find(&s->study, s->books.list[i].keys[k]);
            if (r == NULL) continue;
            s->tallies[i].started = true;
            s->tallies[i].solved += r->solved;
        }
    }
}

// says that something can't be saved, unless it was
static void check(moku_shelf* s, bool saved) {
    if (!saved) snprintf(s->books.message, sizeof(s->books.message), "Can't save your progress");
}

void moku_shelf_find(moku_shelf* s, const char* settings) {
    moku_books_find(&s->books, settings);
    moku_study_load(&s->study, settings);
    s->row = MOKU_ROW_PLAY;
    count(s);
}

void moku_shelf_reset(moku_shelf* s) {
    moku_shelf_close(s);
    s->n_tried = 0;
    check(s, moku_study_reset(&s->study, NULL));
    count(s);
}

static uint64_t key(const moku_shelf* s) {
    return s->books.list[s->books.open].keys[(s->n_picks > 0) ? s->picks[s->at].at : s->at];
}

void moku_shelf_update(moku_shelf* s, const moku_study_options* o) {
    static const double paces[] = { 2.0, 1.0, 0.5 };
    moku_puzzle* p = &s->puzzle;
    if (!s->playing || p->start == NULL) {
        return;
    }
    p->pace = paces[o->speed];
    bool solved = p->state == MOKU_PUZZLE_SOLVED;
    if (!s->tried && (solved || p->missed)) {
        check(s, moku_study_try(&s->study, key(s), !p->missed, moku_study_today(), o->waits));
        if (s->n_picks > 0) {
            s->n_right += !p->missed;
            s->n_tried++;
        }
        s->tried = true;
    }
    else if (solved) {
        check(s, moku_study_solve(&s->study, key(s)));
    }
}

size_t moku_shelf_count(const moku_shelf* s) {
    return (s->n_picks > 0) ? (size_t)s->n_picks : s->books.list[s->books.open].n;
}

void moku_shelf_go(moku_shelf* s, size_t i) {
    moku_puzzle_close(&s->puzzle);
    s->at = i;
    s->text_scroll = 0.0f;
    s->tried = false;
    s->overview = false;
    s->cutting = false;
    s->playing = true;
    if (s->n_picks > 0) {
        const moku_pick* pick = &s->picks[i];
        bool there = s->books.open == pick->book || moku_books_open(&s->books, pick->book);
        if (!there || pick->at >= s->books.list[pick->book].n) { // the file changed in the meantime
            moku_shelf_close(s);
            return;
        }
        moku_puzzle_open_turned(&s->puzzle, moku_books_puzzle(&s->books, pick->at), s->turn ? GetRandomValue(0, 7) : 0);
    }
    else {
        moku_puzzle_open(&s->puzzle, moku_books_puzzle(&s->books, i));
    }
    if (s->puzzle.start != NULL) moku_font_need_all(&s->puzzle.tree);
}

void moku_shelf_close(moku_shelf* s) {
    moku_puzzle_close(&s->puzzle);
    if (s->playing) count(s);
    s->playing = false;
    s->n_picks = 0;
}

void moku_shelf_free(moku_shelf* s) {
    moku_puzzle_close(&s->puzzle);
    moku_books_free(&s->books);
    moku_study_free(&s->study);
    free(s->tallies);
    free(s->picks);
    s->tallies = NULL;
    s->picks = NULL;
}

// chooses puzzles from the sets with a tick, and starts with the first
static void practice(moku_shelf* s, const moku_study_options* o) {
    free(s->picks);
    s->n_picks = moku_study_pick(&s->study, &s->books, o, moku_study_today(), &s->picks);
    s->turn = o->turn;
    s->n_right = 0;
    s->n_tried = 0;
    for (int i = s->n_picks - 1; i > 0; i--) {
        int k = GetRandomValue(0, i);
        moku_pick other = s->picks[i];
        s->picks[i] = s->picks[k];
        s->picks[k] = other;
    }
    if (s->n_picks > 0) moku_shelf_go(s, 0);
}

// opens a set after the last puzzle that was tried, or at one that isn't solved when that was the end
static void resume(moku_shelf* s, int i) {
    if (!moku_books_open(&s->books, i)) {
        return;
    }
    const moku_book* book = &s->books.list[i];
    size_t at = book->n;
    while (at > 0 && moku_study_find(&s->study, book->keys[at - 1]) == NULL) at--;
    if (at == book->n) {
        const moku_record* r = NULL;
        for (at = 0; at < book->n && (r = moku_study_find(&s->study, book->keys[at])) != NULL && r->solved;) at++;
        if (at == book->n) at = 0;
    }
    s->n_tried = 0;
    moku_shelf_go(s, at);
}

// removes the puzzle on the board from its set, and goes on with the next one
static void cut(moku_shelf* s) {
    int open = s->books.open;
    size_t at = (s->n_picks > 0) ? s->picks[s->at].at : s->at;
    check(s, moku_study_drop(&s->study, key(s))); // so it isn't added again either
    if (!moku_books_cut(&s->books, at) || s->books.open == -1) {
        moku_shelf_close(s); // which says why, or there was nothing else in it
        return;
    }
    if (s->n_picks > 0) {
        s->n_picks--;
        memmove(&s->picks[s->at], &s->picks[s->at + 1], ((size_t)s->n_picks - s->at) * sizeof(s->picks[0]));
        for (int i = 0; i < s->n_picks; i++) s->picks[i].at -= s->picks[i].book == open && s->picks[i].at > at;
        if (s->at == (size_t)s->n_picks) moku_shelf_close(s);
        else moku_shelf_go(s, s->at);
        return;
    }
    moku_shelf_go(s, (s->at < s->books.list[open].n) ? s->at : s->at - 1);
}

// what to do, or how it went
static const char* status(const moku_puzzle* p) {
    switch (p->state) {
        case MOKU_PUZZLE_ASKING: return (p->tree.cursor == p->start) ? TextFormat("%s to play", (p->color == MOKU_BLACK) ? "Black" : "White") : "Good, keep going";
        case MOKU_PUZZLE_WRONG: return p->close ? "Close, but there's better" : "That doesn't work";
        case MOKU_PUZZLE_SOLVED: return "Solved";
        case MOKU_PUZZLE_SHOWING: return "This is how it goes";
        case MOKU_PUZZLE_SHOWN: return "That was the solution";
    }

    return "";
}

void moku_shelf_draw_title(const moku_shelf* s, Rectangle r) {
    const moku_book* book = &s->books.list[s->books.open];
    const moku_puzzle* p = &s->puzzle;
    moku_ui_card(r);
    float x = r.x + pad;
    float width = r.width - 2.0f * pad;
    const moku_record* record = moku_study_find(&s->study, key(s));
    const char* name = (s->n_picks > 0) ? "Practice" : book->name; // which set it is from could give it away
    moku_ui_text(name, x, r.y + pad, width - 90.0f, MOKU_BODY, MOKU_MUTED);
    moku_ui_text_right(TextFormat("%s%d of %d", (s->n_picks == 0 && !s->tried && record != NULL && record->solved) ? "Solved before,  " : "", (int)s->at + 1, (int)moku_shelf_count(s)), x + width, r.y + pad, MOKU_BODY, MOKU_MUTED);
    if (p->start == NULL) {
        moku_ui_title("This puzzle can't be read", x, r.y + 48.0f, width, MOKU_LARGE, MOKU_TEXT);
        return;
    }
    moku_ui_stone((Vector2){ x + 12.0f, r.y + 60.0f }, 12.0f, p->color);
    bool wrong = p->state == MOKU_PUZZLE_WRONG && !p->close;
    moku_ui_title(status(p), x + 36.0f, r.y + 49.0f, width - 36.0f, MOKU_LARGE, wrong ? MOKU_BAD : MOKU_ACCENT);
    if (!p->marked) moku_ui_text("The file doesn't say which moves are correct, so this uses its first line.", x, r.y + 96.0f, width, MOKU_SMALL, MOKU_MUTED);
}

// what the file says about the position, or about the last one before it that it says something about
static void draw_text(moku_shelf* s, Rectangle r, Vector2 mouse) {
    const moku_puzzle* p = &s->puzzle;
    const moku_node* node = p->tree.cursor;
    while (node != p->start && node->parent != p->start && moku_tree_prop(node, "C") == NULL) node = node->parent;
    const moku_prop* comment = moku_tree_prop(node, "C");
    if (comment == NULL && p->tree.cursor == p->start) comment = moku_tree_prop(p->tree.root, "C");
    if (comment == NULL) {
        return;
    }
    s->text.length = (int)moku_sgf_text(s->text.text, sizeof(s->text.text), comment->values->text);
    if (s->text.length >= MOKU_EDIT_MAX) s->text.length = MOKU_EDIT_MAX - 1;

    int lines = 0;
    for (int at = 0; at >= 0; at = moku_edit_line_after(&s->text, at, r.width, moku_ui_char_width)) lines++;
    if (CheckCollisionPointRec(mouse, r)) s->text_scroll -= GetMouseWheelMove() * line_height;
    s->text_scroll = fmaxf(fminf(s->text_scroll, (float)lines * line_height - r.height), 0.0f);
    BeginScissorMode((int)r.x, (int)r.y, (int)r.width, (int)r.height);
    float y = r.y - s->text_scroll;
    for (int at = 0, next; at >= 0; at = next, y += line_height) {
        next = moku_edit_line_after(&s->text, at, r.width, moku_ui_char_width);
        int end = (next >= 0) ? next : s->text.length;
        if (y + line_height < r.y || y > r.y + r.height) {
            continue;
        }
        char kept = s->text.text[end];
        s->text.text[end] = '\0';
        moku_ui_text(s->text.text + at, r.x, y, r.width + 20.0f, MOKU_BODY, MOKU_TEXT);
        s->text.text[end] = kept;
    }
    EndScissorMode();
}

// all puzzles of the open set by number; returns the one that was clicked, or -1
static int draw_overview(moku_shelf* s, Rectangle r, Vector2 mouse) {
    static const char* const names[] = { "Solved", "Missed", "Not tried" };
    const Color colors[] = { MOKU_ACCENT, MOKU_BAD, MOKU_BUTTON };
    const moku_book* book = &s->books.list[s->books.open];
    for (int i = 0; i < 3; i++) {
        float x = r.x + 90.0f * (float)i;
        DrawRectangleRounded((Rectangle){ x, r.y + 3.0f, 10.0f, 10.0f }, 0.4f, 4, colors[i]);
        moku_ui_text(names[i], x + 16.0f, r.y, 72.0f, MOKU_SMALL, MOKU_MUTED);
    }

    int columns = (int)((r.width - 14.0f) / square);
    Rectangle list = { r.x, r.y + 26.0f, r.width, r.height - 26.0f };
    Rectangle view = moku_ui_scroll(list, (Rectangle){ 0.0f, 0.0f, r.width - 14.0f, square * (float)((book->n + (size_t)columns - 1) / (size_t)columns) }, &s->overview_scroll);
    int clicked = -1;
    BeginScissorMode((int)view.x, (int)view.y, (int)view.width, (int)view.height);
    for (int i = 0; i < (int)book->n; i++) {
        Rectangle box = { list.x + square * (float)(i % columns) + 2.0f, list.y + s->overview_scroll.y + square * (float)(i / columns) + 2.0f, square - 6.0f, square - 6.0f };
        if (box.y + square < view.y || box.y > view.y + view.height) continue;
        const moku_record* record = moku_study_find(&s->study, book->keys[i]);
        int kind = (record == NULL) ? 2 : record->solved ? 0 : 1;
        bool hovered = CheckCollisionPointRec(mouse, box) && CheckCollisionPointRec(mouse, view);
        DrawRectangleRounded(box, 0.3f, 6, hovered ? ColorLerp(colors[kind], WHITE, 0.25f) : colors[kind]);
        if ((size_t)i == s->at) DrawRectangleRoundedLinesEx((Rectangle){ box.x - 1.0f, box.y - 1.0f, box.width + 2.0f, box.height + 2.0f }, 0.3f, 6, 1.5f, WHITE);
        const char* number = TextFormat("%d", i + 1);
        moku_ui_text_right(number, box.x + (box.width + MeasureTextEx(moku_font(), number, MOKU_SMALL, 0.0f).x) / 2.0f, box.y + 7.0f, MOKU_SMALL, (kind == 2) ? MOKU_TEXT : MOKU_ON_ACCENT);
        if (hovered && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) clicked = i;
    }
    EndScissorMode();

    return clicked;
}

static void draw_puzzle(moku_shelf* s, Rectangle r, Vector2 mouse) {
    moku_puzzle* p = &s->puzzle;
    moku_ui_card(r);
    float x = r.x + pad;
    float y = r.y + pad;
    float half = (r.width - 2.0f * pad - gap) / 2.0f;
    float right = x + half + gap;
    bool over = p->state == MOKU_PUZZLE_SOLVED || p->state == MOKU_PUZZLE_SHOWN;
    bool first = p->state == MOKU_PUZZLE_ASKING && p->tree.cursor == p->start;
    if (p->start == NULL || first) GuiDisable();
    if (moku_ui_button((Rectangle){ x, y, half, 30.0f }, (p->state == MOKU_PUZZLE_WRONG) ? "Try again" : "Start over", p->state == MOKU_PUZZLE_WRONG)) moku_puzzle_retry(p);
    GuiEnable();
    if (p->start == NULL || p->state == MOKU_PUZZLE_SHOWING) GuiDisable();
    if (moku_ui_button((Rectangle){ right, y, half, 30.0f }, "Show the solution", false)) moku_puzzle_show(p, GetTime());
    GuiEnable();
    y += 30.0f + gap;
    if (s->at == 0 || s->n_picks > 0) GuiDisable(); // practice only goes forward, so that each one counts once
    bool back = moku_ui_button((Rectangle){ x, y, half, 30.0f }, "Previous", false);
    GuiEnable();
    if (s->at + 1 >= moku_shelf_count(s)) GuiDisable();
    bool next = moku_ui_button((Rectangle){ right, y, half, 30.0f }, "Next", over);
    GuiEnable();
    y += 30.0f + pad;

    float bottom = r.y + r.height - pad - 28.0f;
    bool own = strcmp(s->books.list[s->books.open].name, MOKU_MISTAKES) == 0; // moku made it, so it may not be a good one
    Rectangle rest = { x, y, r.width - 2.0f * pad, bottom - gap - y - (own ? 28.0f + gap : 0.0f) };
    int clicked = -1;
    if (s->overview) clicked = draw_overview(s, rest, mouse);
    else if (p->start != NULL) draw_text(s, rest, mouse);

    if (s->n_picks == 0 && moku_ui_button((Rectangle){ right, bottom, half, 28.0f }, s->overview ? "Close overview" : "Overview", false)) {
        s->overview = !s->overview;
        s->overview_scroll.y = moku_ui_follow(0.0f, square * floorf((float)s->at / floorf((rest.width - 14.0f) / square)), rest.height - 26.0f, 2.0f * square);
    }
    if (moku_ui_button((Rectangle){ x, bottom, half, 28.0f }, (s->n_picks > 0) ? "End practice" : "All sets", s->at + 1 == moku_shelf_count(s) && over)) moku_shelf_close(s);
    else if (own && moku_ui_button((Rectangle){ x, bottom - gap - 28.0f, half, 28.0f }, s->cutting ? "Really remove it?" : "Remove puzzle", s->cutting)) {
        if (s->cutting) cut(s);
        else s->cutting = true;
    }
    else if (clicked >= 0) moku_shelf_go(s, (size_t)clicked);
    else if (back) moku_shelf_go(s, s->at - 1);
    else if (next) moku_shelf_go(s, s->at + 1);
}

// makes a part of a strip look like it can't be chosen
static void dim(Rectangle r) {
    DrawRectangleRec(r, Fade(MOKU_INSET, 0.65f));
}

// what to practice
static void draw_practice(moku_shelf* s, Rectangle r, moku_study_options* o) {
    static const int numbers[] = { 5, 10, 20, 0 };
    moku_ui_card(r);
    float x = r.x + pad;
    float y = r.y + pad;
    float width = r.width - 2.0f * pad;
    float label = 58.0f;
    moku_waiting w = moku_study_waiting(&s->study, &s->books, moku_study_today());
    if (!o->again) w.due = 0;
    moku_ui_title("Practice", x, y, width, MOKU_BODY, MOKU_TEXT);
    if (w.sets > 0) moku_ui_text_right(o->again ? TextFormat("%d due, %d new", w.due, w.new) : TextFormat("%d new", w.new), x + width, y, MOKU_BODY, MOKU_MUTED);
    y += 22.0f;
    if (s->n_tried > 0) moku_ui_text(TextFormat("%d of %d correct on the first try", s->n_right, s->n_tried), x, y, width, MOKU_BODY, MOKU_ACCENT);
    else moku_ui_text((w.sets > 0) ? TextFormat("Mixed puzzles from the %d ticked set%s", w.sets, (w.sets == 1) ? "" : "s") : "Tick a set to practice from it, or start one", x, y, width, MOKU_BODY, MOKU_MUTED);

    y += 28.0f;
    moku_ui_text("Puzzles", x, y + 7.0f, label, MOKU_BODY, MOKU_MUTED);
    int chosen = -1;
    for (int i = 0; i < 4; i++) {
        if (o->puzzles == numbers[i]) chosen = i;
    }
    int before = chosen;
    Rectangle strip = { x + label, y, width - label, 28.0f };
    moku_ui_choice(strip, "5;10;20;All due", &chosen);
    if (w.due == 0) dim((Rectangle){ strip.x + 0.75f * strip.width, y + 2.0f, 0.25f * strip.width - 2.0f, 24.0f });
    if (chosen != before && chosen >= 0 && (numbers[chosen] > 0 || w.due > 0)) o->puzzles = numbers[chosen];

    y += 28.0f + gap;
    moku_ui_text("Include", x, y + 7.0f, label, MOKU_BODY, MOKU_MUTED);
    int only = !o->again ? MOKU_KIND_NEW : MOKU_KIND_MISSED;
    bool fixed = !o->again || o->puzzles == 0;
    bool locked = GuiIsLocked(); // by a window
    strip.y = y;
    moku_ui_lock(locked || fixed);
    moku_ui_choice(strip, "Missed and new;Missed;New", fixed ? &only : &o->kind);
    moku_ui_lock(locked);
    if (fixed) dim((Rectangle){ strip.x + 2.0f, y + 2.0f, strip.width - 4.0f, 24.0f });

    y += 28.0f + gap;
    moku_ui_check(x, y + 6.0f, "Flip and rotate the board", &o->turn);
    if (o->puzzles == 0 || (o->again && o->kind == MOKU_KIND_MISSED)) w.new = 0;
    if (o->puzzles > 0 && o->kind == MOKU_KIND_NEW) w.due = 0;
    if (w.due + w.new == 0) GuiDisable();
    if (moku_ui_button((Rectangle){ x + width - 90.0f, y, 90.0f, 28.0f }, "Practice", false)) practice(s, o);
    GuiEnable();
}

// the right side of a set's row, after a click on its dots
static void draw_more(moku_shelf* s, int i, float right, float y) {
    moku_book* book = &s->books.list[i];
    if (moku_ui_button((Rectangle){ right - 66.0f, y, 66.0f, 28.0f }, "Cancel", false)) s->row = MOKU_ROW_PLAY;
    if (s->row == MOKU_ROW_MORE) {
        if (moku_ui_button((Rectangle){ right - 212.0f, y, 66.0f, 28.0f }, "Reset", false)) s->row = MOKU_ROW_RESET;
        if (moku_ui_button((Rectangle){ right - 140.0f, y, 68.0f, 28.0f }, "Remove", false)) s->row = MOKU_ROW_REMOVE;
        return;
    }
    bool removing = s->row == MOKU_ROW_REMOVE;
    if (s->row == MOKU_ROW_PLAY || !moku_ui_button((Rectangle){ right - 140.0f, y, 68.0f, 28.0f }, removing ? "Remove" : "Reset", true)) {
        return;
    }
    s->row = MOKU_ROW_PLAY;
    if (removing) moku_books_remove(&s->books, i);
    else check(s, moku_study_reset(&s->study, book));
    count(s);
}

static void draw_sets(moku_shelf* s, Rectangle r, Vector2 mouse) {
    moku_books* b = &s->books;
    moku_ui_card(r);
    float x = r.x + pad;
    float width = r.width - 2.0f * pad;
    moku_ui_title("Your sets", x, r.y + 18.0f, width, MOKU_BODY, MOKU_TEXT);
    if (moku_ui_button((Rectangle){ x + width - 90.0f, r.y + 11.0f, 90.0f, 28.0f }, "Add set", b->n == 0)) s->add = true;

    Rectangle list = { r.x, r.y + 50.0f, r.width, r.height - 50.0f - 30.0f };
    Rectangle view = moku_ui_scroll(list, (Rectangle){ 0.0f, 0.0f, r.width - 14.0f, (float)b->n * row_height }, &s->scroll);
    int clicked = -1;
    bool locked = GuiIsLocked(); // by a window
    BeginScissorMode((int)view.x, (int)view.y, (int)view.width, (int)view.height);
    for (int i = 0; i < b->n; i++) {
        moku_book* book = &b->list[i];
        moku_tally tally = (s->tallies != NULL) ? s->tallies[i] : (moku_tally){ 0 };
        Rectangle row = { x, list.y + s->scroll.y + (float)i * row_height, width, row_height };
        bool hovered = CheckCollisionPointRec(mouse, row) && CheckCollisionPointRec(mouse, view);
        bool usual = s->row == MOKU_ROW_PLAY || s->chosen != i;
        DrawRectangleRec((Rectangle){ x, row.y + row_height - 2.0f, width, 2.0f }, MOKU_LINE);
        DrawRectangleRec((Rectangle){ x, row.y + row_height - 2.0f, width * (float)tally.solved / (float)book->n, 2.0f }, MOKU_ACCENT);

        if (!hovered) GuiLock(); // what is scrolled out of the view can't be clicked
        bool use = moku_study_uses(&s->study, book);
        bool used = use;
        moku_ui_check(x, row.y + 17.0f, "", &use);
        if (use != used) check(s, moku_study_use(&s->study, book, use));
        float right = x + width;
        float space = width - 26.0f - (usual ? 142.0f : (s->row == MOKU_ROW_MORE) ? 218.0f : 146.0f); // beside the buttons
        const char* detail = TextFormat("%d of %d solved", tally.solved, (int)book->n);
        if (!usual && s->row == MOKU_ROW_RESET) detail = "Clear your progress in this set?";
        if (!usual && s->row == MOKU_ROW_REMOVE) detail = "Delete moku's copy of this set?";
        moku_ui_text(book->name, x + 26.0f, row.y + 8.0f, space, MOKU_BODY, MOKU_TEXT);
        moku_ui_text(detail, x + 26.0f, row.y + 28.0f, space, MOKU_SMALL, (usual || s->row == MOKU_ROW_MORE) ? MOKU_MUTED : MOKU_ACCENT);
        if (!usual) {
            draw_more(s, i, right, row.y + 11.0f);
        }
        else {
            if (moku_ui_button((Rectangle){ right - 134.0f, row.y + 11.0f, 34.0f, 28.0f }, "...", false)) {
                s->chosen = i;
                s->row = MOKU_ROW_MORE;
            }
            const char* play = (tally.solved == (int)book->n) ? "Play again" : tally.started ? "Continue" : "Start";
            if (moku_ui_button((Rectangle){ right - 94.0f, row.y + 11.0f, 94.0f, 28.0f }, play, hovered)) clicked = i;
            if (hovered && !locked && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && mouse.x > x + 22.0f && mouse.x < right - 138.0f) clicked = i;
        }
        if (!locked) GuiUnlock();
    }
    EndScissorMode();
    if (b->n == 0) {
        moku_ui_text("There are none yet. Add a game file with puzzles,", x, r.y + 60.0f, width, MOKU_BODY, MOKU_MUTED);
        moku_ui_text("or drop one here, or a folder of them.", x, r.y + 60.0f + line_height, width, MOKU_BODY, MOKU_MUTED);
    }
    moku_ui_text(b->message, x, r.y + r.height - 23.0f, width, MOKU_SMALL, MOKU_MUTED);
    if (clicked >= 0) resume(s, clicked);
}

void moku_shelf_draw(moku_shelf* s, Rectangle r, Vector2 mouse, moku_study_options* o) {
    if (s->playing) {
        draw_puzzle(s, r, mouse);
        return;
    }
    float height = (s->books.n == 0) ? -gap : 2.0f * pad + 50.0f + 3.0f * 28.0f + 2.0f * gap;
    draw_sets(s, (Rectangle){ r.x, r.y, r.width, r.height - height - gap }, mouse);
    if (s->books.n > 0 && !s->playing) draw_practice(s, (Rectangle){ r.x, r.y + r.height - height, r.width, height }, o);
}
