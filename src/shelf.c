#include "shelf.h"
#include "font.h"
#include "render.h"
#include "sgf.h"
#include "ui.h"
#include "../third_party/raygui.h"

#include <math.h>
#include <string.h>

// sizes in pixels
static const float pad = 14.0f;
static const float gap = 8.0f;
static const float row_height = 34.0f;
static const float line_height = 18.0f;

void moku_shelf_go(moku_shelf* s, size_t i) {
    moku_puzzle_close(&s->puzzle);
    s->at = i;
    s->text_scroll = 0.0f;
    s->playing = true;
    if (moku_puzzle_open(&s->puzzle, moku_books_puzzle(&s->books, i))) moku_font_need_all(&s->puzzle.tree);
}

void moku_shelf_close(moku_shelf* s) {
    moku_puzzle_close(&s->puzzle);
    s->playing = false;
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
    moku_ui_text(book->name, x, r.y + pad, width - 90.0f, MOKU_BODY, MOKU_MUTED);
    moku_ui_text_right(TextFormat("%d of %d", (int)s->at + 1, (int)book->n), x + width, r.y + pad, MOKU_BODY, MOKU_MUTED);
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
    if (moku_ui_button((Rectangle){ right, y, half, 30.0f }, (p->state == MOKU_PUZZLE_WRONG) ? "Show why" : "Show the solution", false)) moku_puzzle_show(p, GetTime());
    GuiEnable();
    y += 30.0f + gap;
    if (s->at == 0) GuiDisable();
    bool back = moku_ui_button((Rectangle){ x, y, half, 30.0f }, "Previous", false);
    GuiEnable();
    if (s->at + 1 >= s->books.list[s->books.open].n) GuiDisable();
    bool next = moku_ui_button((Rectangle){ right, y, half, 30.0f }, "Next", over);
    GuiEnable();
    y += 30.0f + pad;

    float bottom = r.y + r.height - pad - 28.0f;
    if (p->start != NULL) draw_text(s, (Rectangle){ x, y, r.width - 2.0f * pad, bottom - gap - y }, mouse);
    if (moku_ui_button((Rectangle){ x, bottom, half, 28.0f }, "All sets", false)) moku_shelf_close(s);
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
        moku_ui_text_right(TextFormat("%d puzzle%s", (int)b->list[i].n, (b->list[i].n == 1) ? "" : "s"), x + width, row.y + 10.0f, MOKU_SMALL, MOKU_MUTED);
    }
    EndScissorMode();
    if (b->n == 0) {
        moku_ui_text("There are none yet. Add a game file with puzzles,", x, r.y + 60.0f, width, MOKU_BODY, MOKU_MUTED);
        moku_ui_text("or drop one here, or a folder of them.", x, r.y + 60.0f + line_height, width, MOKU_BODY, MOKU_MUTED);
    }
    moku_ui_text(b->message, x, r.y + r.height - 23.0f, width, MOKU_SMALL, MOKU_MUTED);
    if (clicked >= 0 && moku_books_open(b, clicked)) moku_shelf_go(s, 0);
}

void moku_shelf_draw(moku_shelf* s, Rectangle r, Vector2 mouse) {
    if (s->playing) draw_puzzle(s, r, mouse);
    else draw_sets(s, r, mouse);
}
