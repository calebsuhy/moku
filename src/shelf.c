#include "shelf.h"
#include "font.h"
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
static const float row_height = 38.0f;
static const float line_height = 18.0f;

// counts the solved puzzles of each set
static void count(moku_shelf* s) {
    free(s->solved);
    s->solved = calloc((size_t)s->books.n + 1, sizeof(*s->solved));
    for (int i = 0; s->solved != NULL && i < s->books.n; i++) {
        for (size_t k = 0; k < s->books.list[i].n; k++) {
            const moku_record* r = moku_study_find(&s->study, s->books.list[i].keys[k]);
            s->solved[i] += r != NULL && r->solved;
        }
    }
}

void moku_shelf_find(moku_shelf* s, const char* settings) {
    moku_books_find(&s->books, settings);
    moku_study_load(&s->study, settings);
    count(s);
}

static uint64_t key(const moku_shelf* s) {
    return s->books.list[s->books.open].keys[(s->n_picks > 0) ? s->picks[s->at].at : s->at];
}

void moku_shelf_update(moku_shelf* s) {
    const moku_puzzle* p = &s->puzzle;
    if (!s->playing || p->start == NULL) {
        return;
    }
    bool solved = p->state == MOKU_PUZZLE_SOLVED;
    bool ok = true;
    if (!s->tried && (solved || p->missed)) {
        ok = moku_study_try(&s->study, key(s), !p->missed, moku_study_today());
        s->n_right += !p->missed;
        s->n_tried++;
        s->tried = true;
    }
    else if (solved) {
        ok = moku_study_solve(&s->study, key(s));
    }
    if (!ok) snprintf(s->books.message, sizeof(s->books.message), "Can't save your progress");
}

size_t moku_shelf_count(const moku_shelf* s) {
    return (s->n_picks > 0) ? (size_t)s->n_picks : s->books.list[s->books.open].n;
}

void moku_shelf_go(moku_shelf* s, size_t i) {
    moku_puzzle_close(&s->puzzle);
    s->at = i;
    s->text_scroll = 0.0f;
    s->tried = false;
    s->playing = true;
    if (s->n_picks > 0) {
        // turned, so that it has to be read again instead of remembered
        const moku_pick* pick = &s->picks[i];
        bool there = s->books.open == pick->book || moku_books_open(&s->books, pick->book);
        if (!there || pick->at >= s->books.list[pick->book].n) { // the file changed in the meantime
            moku_shelf_close(s);
            return;
        }
        moku_puzzle_open_turned(&s->puzzle, moku_books_puzzle(&s->books, pick->at), GetRandomValue(0, 7));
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
    free(s->solved);
    s->solved = NULL;
}

// chooses puzzles from all sets, and starts with the first
static void practice(moku_shelf* s) {
    s->n_picks = moku_study_pick(&s->study, &s->books, moku_study_today(), s->picks);
    s->n_right = 0;
    s->n_tried = 0;
    for (int i = s->n_picks - 1; i > 0; i--) {
        int k = GetRandomValue(0, i);
        moku_pick other = s->picks[i];
        s->picks[i] = s->picks[k];
        s->picks[k] = other;
    }
    if (s->n_picks > 0) moku_shelf_go(s, 0);
    else snprintf(s->books.message, sizeof(s->books.message), "Nothing to practice yet. Play a few puzzles from a set first.");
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
    moku_shelf_go(s, at);
}

// what to do, or how it went
static const char* status(const moku_puzzle* p) {
    switch (p->state) {
        case MOKU_PUZZLE_ASKING: return (p->tree.cursor == p->start) ? TextFormat("%s to play", (p->color == MOKU_BLACK) ? "Black" : "White") : "Good, keep going";
        case MOKU_PUZZLE_WRONG: return "That doesn't work";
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
    bool wrong = p->state == MOKU_PUZZLE_WRONG;
    moku_ui_title(status(p), x + 36.0f, r.y + 49.0f, width - 36.0f, MOKU_LARGE, wrong ? MOKU_BAD : MOKU_ACCENT);
    if (!p->marked) moku_ui_text("The file doesn't say which moves are right, so this uses its first line.", x, r.y + 96.0f, width, MOKU_SMALL, MOKU_MUTED);
}

// what the file says about the position
static void draw_text(moku_shelf* s, Rectangle r, Vector2 mouse) {
    const moku_puzzle* p = &s->puzzle;
    const moku_prop* comment = moku_tree_prop(p->tree.cursor, "C");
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
    if (p->start != NULL) draw_text(s, (Rectangle){ x, y, r.width - 2.0f * pad, bottom - gap - y }, mouse);
    if (moku_ui_button((Rectangle){ x, bottom, half, 28.0f }, (s->n_picks > 0) ? "End practice" : "All sets", s->at + 1 == moku_shelf_count(s) && over)) {
        if (s->n_picks > 0 && s->n_tried > 0) snprintf(s->books.message, sizeof(s->books.message), "%d of %d right on the first try", s->n_right, s->n_tried);
        moku_shelf_close(s);
    }
    else if (back) moku_shelf_go(s, s->at - 1);
    else if (next) moku_shelf_go(s, s->at + 1);
}

static void draw_sets(moku_shelf* s, Rectangle r, Vector2 mouse) {
    moku_books* b = &s->books;
    moku_ui_card(r);
    float x = r.x + pad;
    float width = r.width - 2.0f * pad;
    moku_ui_title("Your sets", x, r.y + 18.0f, width, MOKU_BODY, MOKU_TEXT);
    if (moku_ui_button((Rectangle){ x + width - 90.0f, r.y + 11.0f, 90.0f, 28.0f }, "Add set", b->n == 0)) s->add = true;
    if (b->n > 0 && moku_ui_button((Rectangle){ x + width - 188.0f, r.y + 11.0f, 90.0f, 28.0f }, "Practice", true)) practice(s);
    if (s->playing) return; // the list is gone

    Rectangle list = { r.x, r.y + 50.0f, r.width, r.height - 50.0f - 30.0f };
    Rectangle view = moku_ui_scroll(list, (Rectangle){ 0.0f, 0.0f, r.width - 14.0f, (float)b->n * row_height }, &s->scroll);
    int clicked = -1;
    BeginScissorMode((int)view.x, (int)view.y, (int)view.width, (int)view.height);
    for (int i = 0; i < b->n; i++) {
        Rectangle row = { list.x + 6.0f, list.y + s->scroll.y + (float)i * row_height, list.width - 12.0f, row_height };
        bool hovered = CheckCollisionPointRec(mouse, row) && CheckCollisionPointRec(mouse, view);
        if (hovered) DrawRectangleRounded(row, 0.4f, 6, MOKU_LINE);
        if (hovered && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) clicked = i;
        moku_ui_text(b->list[i].name, x, row.y + 9.0f, width - 110.0f, MOKU_BODY, MOKU_TEXT);
        int solved = (s->solved != NULL) ? s->solved[i] : 0;
        moku_ui_text_right(TextFormat("%d of %d solved", solved, (int)b->list[i].n), x + width, row.y + 10.0f, MOKU_SMALL, MOKU_MUTED);
        float part = (float)solved / (float)b->list[i].n;
        DrawRectangleRec((Rectangle){ x, row.y + row_height - 2.0f, width, 2.0f }, MOKU_LINE);
        DrawRectangleRec((Rectangle){ x, row.y + row_height - 2.0f, width * part, 2.0f }, MOKU_ACCENT);
    }
    EndScissorMode();
    if (b->n == 0) {
        moku_ui_text("There are none yet. Add a game file with puzzles,", x, r.y + 60.0f, width, MOKU_BODY, MOKU_MUTED);
        moku_ui_text("or drop one here, or a folder of them.", x, r.y + 60.0f + line_height, width, MOKU_BODY, MOKU_MUTED);
    }
    moku_ui_text(b->message, x, r.y + r.height - 23.0f, width, MOKU_SMALL, MOKU_MUTED);
    if (clicked >= 0) resume(s, clicked);
}

void moku_shelf_draw(moku_shelf* s, Rectangle r, Vector2 mouse) {
    if (s->playing) draw_puzzle(s, r, mouse);
    else draw_sets(s, r, mouse);
}
