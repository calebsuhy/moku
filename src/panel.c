#include "panel.h"
#include "author.h"
#include "font.h"
#include "render.h"
#include "rules.h"
#include "setup.h"
#include "sgf.h"
#include "ui.h"
#include "../third_party/raygui.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// sizes in pixels
static const float gap = 10.0f;       // between and around the cards
static const float pad = 14.0f;       // inside a card
static const float row_height = 22.0f; // of the suggestions
static const float node_size = 22.0f;  // between moves in the tree
static const float line_height = 19.0f; // of the comment
static const int max_rows = 6;
static const float middle = 216.0f;    // height of what is under the tabs

// a lead such as B+2.4
static const char* lead_text(float lead) {
    return TextFormat("%c+%.1f", (lead >= 0.0f) ? 'B' : 'W', fabsf(lead));
}

void moku_panel_init(moku_panel* p) {
    memset(p, 0, sizeof(*p));
    p->hovered = -1;
    p->winrate = -1.0f;
    snprintf(p->set, sizeof(p->set), "My puzzles");
}

int moku_panel_width(int w, int h) {
    int width = w * 3 / 8;
    width = (width < 380) ? 380 : (width > 560) ? 560 : width;

    return (w - width >= 420 && h >= 620) ? width : 0;
}

// one player: stone, name, rank, and captures
static void draw_player(const moku_tree* t, int color, Rectangle r) {
    const moku_board* b = &t->cursor->board;
    bool black = color == MOKU_BLACK;
    bool to_play = b->to_move == color;
    Vector2 stone = { black ? r.x + 12.0f : r.x + r.width - 12.0f, r.y + 17.0f };
    moku_ui_stone(stone, 11.0f, color);

    char name[128];
    char rank[128];
    char full[260];
    if (moku_sgf_info(name, sizeof(name), t, black ? "PB" : "PW") == 0) strcpy(name, black ? "Black" : "White");
    bool ranked = moku_sgf_info(rank, sizeof(rank), t, black ? "BR" : "WR") > 0;
    snprintf(full, sizeof(full), "%s%s%s", name, ranked ? " " : "", ranked ? rank : "");
    float max = r.width - 48.0f;
    float width = fminf(MeasureTextEx(moku_font_bold(), full, MOKU_BODY, 0.0f).x, max);
    float x = black ? r.x + 34.0f : r.x + r.width - 34.0f - width;
    moku_ui_title(full, x, r.y, max, MOKU_BODY, to_play ? MOKU_TEXT : MOKU_MUTED);
    if (to_play) DrawCircleV((Vector2){ black ? x + width + 9.0f : x - 9.0f, r.y + 7.5f }, 3.0f, MOKU_ACCENT);
    bool passed = t->cursor->color == color && t->cursor->point == MOKU_NO_POINT;
    const char* info = TextFormat("%d capture%s%s", b->captures[color], (b->captures[color] == 1) ? "" : "s",
        to_play ? ", to play" : passed ? ", passed" : "");
    if (black) moku_ui_text(info, x, r.y + 19.0f, max, MOKU_SMALL, MOKU_MUTED);
    else moku_ui_text_right(info, x + width, r.y + 19.0f, MOKU_SMALL, MOKU_MUTED);
}

// players, who is winning, and where in the game this is
static void draw_info(moku_panel* p, Rectangle r, const moku_tree* t, const moku_analysis* a, bool animate) {
    moku_ui_card(r);
    float width = r.width - 2.0f * pad;
    float x = r.x + pad;
    float y = r.y + pad;
    draw_player(t, MOKU_BLACK, (Rectangle){ x, y, width / 2.0f - 6.0f, 36.0f });
    draw_player(t, MOKU_WHITE, (Rectangle){ x + width / 2.0f + 6.0f, y, width / 2.0f - 6.0f, 36.0f });

    // the numbers that matter most, over a thin bar; the last ones stay until katago answers, so they don't blink on every step
    y += 44.0f;
    float step = (animate && p->winrate >= 0.0f) ? 1.0f - expf(-GetFrameTime() / 0.05f) : 1.0f; // most of the way in a tenth of a second
    if (a != NULL) {
        p->winrate += (a->winrate - p->winrate) * step;
        p->lead = a->lead;
    }
    Rectangle bar = { x, y + 28.0f, width, 8.0f };
    DrawRectangleRounded(bar, 1.0f, 6, MOKU_INSET);
    bool over = moku_tree_passes(t) >= 2;
    const char* final = !over ? NULL : (p->score == NULL) ? moku_score_recorded(t) : p->score->final ? moku_score_result(p->score) : NULL;
    bool shown = a != NULL || (p->waiting && p->winrate >= 0.0f);
    float winrate = (a != NULL) ? a->winrate : p->winrate;
    const char* numbers[] = { TextFormat("%.1f%%", winrate * 100.0f), (final != NULL) ? final : lead_text(p->lead), TextFormat("%.1f%%", (1.0f - winrate) * 100.0f) };
    for (int i = 0; i < 3; i++) {
        bool known = i == 1 && final != NULL; // the real result, which takes the place of katago's guess
        if (!shown && !known) continue;
        float space = width - MeasureTextEx(moku_font_bold(), numbers[i], MOKU_LARGE, 0.0f).x;
        moku_ui_title(numbers[i], x + space * (float)i / 2.0f, y, width, MOKU_LARGE, (a != NULL || known) ? MOKU_TEXT : MOKU_MUTED);
    }
    if (shown) {
        DrawRectangleRounded(bar, 1.0f, 6, (Color){ 236, 232, 222, 255 });
        BeginScissorMode((int)x, (int)bar.y, (int)(width * p->winrate), 8);
        DrawRectangleRounded(bar, 1.0f, 6, (Color){ 98, 106, 118, 255 });
        DrawRectangleRounded((Rectangle){ bar.x + 1.0f, bar.y + 1.0f, bar.width - 2.0f, bar.height - 2.0f }, 1.0f, 6, (Color){ 15, 16, 18, 255 });
        EndScissorMode();
    }

    y += 42.0f;
    int move = moku_tree_depth(t);
    int last = move;
    for (const moku_node* node = t->cursor->first_child; node != NULL; node = node->first_child) {
        last += node->color != MOKU_EMPTY;
    }
    char result[32] = "";
    if (over && (final != NULL || moku_sgf_info(result, sizeof(result), t, "RE") == 0)) strcpy(result, "both passed");
    moku_ui_text(TextFormat("Move %d of %d%s%s", move, last, over ? ", " : "", result), x, y, width * 0.5f, MOKU_SMALL, MOKU_MUTED);
    moku_ui_text_right(TextFormat("%s, komi %g", moku_rules[moku_rules_find(t->root)].name, moku_rules_komi(t->root)), x + width, y, MOKU_SMALL, MOKU_MUTED);
}

// the suggestions as a table; sets p->hovered
static void draw_table(moku_panel* p, Rectangle r, const moku_board* b, const moku_analysis* a, int point) {
    static const char* const titles[] = { "Move", "Win", "Score", "Lost", "Visits", "Expected line" };
    static const float columns[] = { 0.0f, 58.0f, 108.0f, 164.0f, 208.0f, 262.0f };
    float x = r.x + pad;
    float y = r.y + 4.0f;
    for (int i = 0; i < 6; i++) {
        moku_ui_text(titles[i], x + columns[i], y, r.width, MOKU_SMALL, MOKU_MUTED);
    }

    y += row_height;
    for (int i = 0; a != NULL && i < a->n_moves && i < max_rows; i++) {
        const moku_suggestion* move = &a->moves[i];
        Rectangle row = { r.x, y, r.width, row_height };
        if (CheckCollisionPointRec(p->mouse, row)) {
            p->hovered = i;
        }
        if (p->hovered == i || (point != MOKU_NO_POINT && point == move->point)) {
            DrawRectangleRounded((Rectangle){ row.x + 6.0f, row.y, row.width - 12.0f, row.height }, 0.4f, 6, MOKU_LINE);
        }

        char line[96] = "";
        for (int j = 0; j < move->n_line; j++) {
            size_t length = strlen(line);
            snprintf(line + length, sizeof(line) - length, "%s ", moku_ui_point(b, move->line[j]));
        }
        float text_y = y + 3.0f;
        DrawCircleV((Vector2){ x + 4.0f, y + row_height / 2.0f }, 4.0f, moku_render_loss_color(move->lost));
        moku_ui_text(moku_ui_point(b, move->point), x + 16.0f, text_y, 42.0f, MOKU_BODY, MOKU_TEXT);
        moku_ui_text(TextFormat("%.1f%%", move->winrate * 100.0f), x + columns[1], text_y, 60.0f, MOKU_BODY, MOKU_TEXT);
        moku_ui_text(lead_text(move->lead), x + columns[2], text_y, 60.0f, MOKU_BODY, MOKU_TEXT);
        moku_ui_text(TextFormat("%.1f", move->lost), x + columns[3], text_y, 60.0f, MOKU_BODY, MOKU_MUTED);
        moku_ui_text(TextFormat("%d", move->visits), x + columns[4], text_y, 60.0f, MOKU_BODY, MOKU_MUTED);
        moku_ui_text(line, x + columns[5], text_y, r.width - 2.0f * pad - columns[5], MOKU_BODY, MOKU_MUTED);
        y += row_height;
    }
}

// the variation tree; a click on a move goes there
static void draw_tree(moku_panel* p, Rectangle r, moku_tree* t) {
    bool grew = p->layout.nodes == NULL || p->layout.version != t->version;
    if (grew && !moku_layout_make(&p->layout, t)) {
        return;
    }
    const moku_layout* l = &p->layout;
    Rectangle content = { 0.0f, 0.0f, (float)(l->n_cols + 1) * node_size, (float)(l->n_rows + 1) * node_size };

    // keep the current move in view after a step; before the scroll panel, which limits the scroll to the content
    int col;
    int row;
    if ((grew || p->followed != t->cursor) && moku_layout_find(l, t->cursor, &col, &row)) {
        p->followed = t->cursor;
        p->scroll.x = moku_ui_follow(p->scroll.x, (float)(col + 1) * node_size, r.width, 4.0f * node_size);
        p->scroll.y = moku_ui_follow(p->scroll.y, (float)(row + 1) * node_size, r.height, 1.5f * node_size);
    }
    p->scroll.x += GetMouseWheelMoveV().x * node_size * (float)CheckCollisionPointRec(p->mouse, r);
    moku_ui_card(r);
    Rectangle view = moku_ui_scroll((Rectangle){ r.x + 6.0f, r.y + 4.0f, r.width - 12.0f, r.height - 8.0f }, content, &p->scroll);

    Vector2 origin = { r.x + p->scroll.x + node_size, r.y + p->scroll.y + node_size };
    Vector2 mouse = p->mouse;
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mouse, view)) {
        int mouse_col = (int)floorf((mouse.x - origin.x) / node_size + 0.5f);
        int mouse_row = (int)floorf((mouse.y - origin.y) / node_size + 0.5f);
        moku_node* node = moku_layout_at(l, mouse_col, mouse_row);
        if (node != NULL) {
            t->cursor = node;
            p->followed = node; // it is in view already
        }
    }

    // only what is in view, since a tree can have thousands of variations
    int first_col = (int)((r.x - origin.x) / node_size) - 1;
    int last_col = first_col + (int)(r.width / node_size) + 3;
    int first_row = (int)((r.y - origin.y) / node_size) - 1;
    int last_row = first_row + (int)(r.height / node_size) + 3;
    BeginScissorMode((int)view.x, (int)view.y, (int)view.width, (int)view.height);
    for (int i = 0; i < 2 * l->n_chains; i++) {
        bool lines = i < l->n_chains; // all the lines first, so the moves cover their ends
        const moku_chain* chain = &l->chains[i % l->n_chains];
        int end = chain->col + chain->n - 1;
        if (chain->from_row > last_row || chain->row < first_row || chain->col - 1 > last_col || end < first_col) {
            continue;
        }
        float x = origin.x + (float)chain->col * node_size;
        float y = origin.y + (float)chain->row * node_size;
        if (lines) {
            Vector2 start = { x, y };
            if (chain->from_row >= 0) {
                Vector2 from = { x - node_size, origin.y + (float)chain->from_row * node_size };
                Vector2 turn = { from.x, y - node_size };
                DrawLineEx(from, turn, 1.5f, MOKU_EDGE);
                DrawLineEx(turn, start, 1.5f, MOKU_EDGE);
            }
            DrawLineEx(start, (Vector2){ origin.x + (float)end * node_size, y }, 1.5f, MOKU_EDGE);
            continue;
        }

        int from = (chain->col > first_col) ? chain->col : first_col;
        int to = (end < last_col) ? end : last_col;
        for (int c = from; c <= to; c++) {
            const moku_node* node = l->nodes[chain->start + c - chain->col];
            Vector2 center = { origin.x + (float)c * node_size, y };
            if (node == t->cursor) DrawRing(center, 8.5f, 10.5f, 0.0f, 360.0f, 36, MOKU_ACCENT);
            if (moku_tree_prop(node, "BM") != NULL) DrawCircleV(center, 8.5f, MOKU_BAD);
            if (p->tab == MOKU_TAB_EDIT && p->making) {
                moku_role role = moku_author_role(node);
                if (role == MOKU_ROLE_CORRECT) DrawCircleV(center, 8.5f, moku_render_loss_color(0.0f));
                if (role == MOKU_ROLE_CLOSE) DrawCircleV(center, 8.5f, moku_render_loss_color(2.0f));
                if (role == MOKU_ROLE_MISS) DrawCircleV(center, 8.5f, MOKU_BAD);
            }
            if (node->color != MOKU_EMPTY && node->point == MOKU_NO_POINT) {
                // a pass is a small square, since there is no stone
                DrawRectangleV((Vector2){ center.x - 5.0f, center.y - 5.0f }, (Vector2){ 10.0f, 10.0f }, MOKU_MUTED);
                DrawRectangleV((Vector2){ center.x - 4.0f, center.y - 4.0f }, (Vector2){ 8.0f, 8.0f }, (node->color == MOKU_BLACK) ? BLACK : RAYWHITE);
                continue;
            }
            if (node->color == MOKU_EMPTY) DrawCircleV(center, 4.0f, MOKU_MUTED);
            moku_ui_stone(center, 6.0f, node->color);
        }
    }
    EndScissorMode();
}

void moku_panel_commit(moku_panel* p, moku_tree* t) {
    if (p->node != NULL && p->edit.changed && moku_sgf_set_text(t, p->node, "C", p->edit.text)) {
        p->edit.changed = false;
    }
}

void moku_panel_reset(moku_panel* p) {
    moku_layout_free(&p->layout);
    p->node = NULL;
    p->followed = NULL;
    p->noted = NULL;
    p->winrate = -1.0f;
    p->typing = false;
    p->edit.changed = false;
}

// puts the comment of the current node in the editor
static void load_comment(moku_panel* p, moku_tree* t) {
    moku_panel_commit(p, t);
    const moku_prop* prop = moku_tree_prop(t->cursor, "C");
    size_t length = moku_sgf_text(p->edit.text, sizeof(p->edit.text), (prop != NULL) ? prop->values->text : "");
    p->too_long = length >= sizeof(p->edit.text);
    p->edit.length = (int)strlen(p->edit.text);
    p->edit.cursor = 0;
    p->edit.anchor = 0;
    p->node = t->cursor;
    p->typing = false;
    p->edit.changed = false;
    p->edit_scroll = 0.0f;
}

// inserts text from outside, without the characters that can't be in a comment
static void paste(moku_edit* e, const char* text) {
    char* clean = (text != NULL) ? malloc(strlen(text) + 1) : NULL;
    if (clean == NULL) {
        return;
    }
    size_t n = 0;
    for (; *text != '\0'; text++) {
        char c = (*text == '\t') ? ' ' : *text;
        if ((unsigned char)c >= ' ' || c == '\n') clean[n++] = c;
    }
    if (n < MOKU_EDIT_MAX) moku_edit_insert(e, clean, (int)n);
    free(clean);
}

// changes the comment by what was typed this frame; max is the width of its lines
static void type_comment(moku_edit* e, float max) {
    bool select = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
    bool command = moku_ui_command_held();
    int from;
    int to;
    int c;
    while ((c = GetCharPressed()) > 0) {
        int n;
        const char* bytes = CodepointToUTF8(c, &n);
        if (!command) moku_edit_insert(e, bytes, n);
    }
    if (moku_ui_key(KEY_ENTER) || moku_ui_key(KEY_KP_ENTER)) moku_edit_insert(e, "\n", 1);

    moku_edit_selection(e, &from, &to);
    if (moku_ui_key(KEY_BACKSPACE) || moku_ui_key(KEY_DELETE)) {
        if (from == to) {
            bool back = moku_ui_key(KEY_BACKSPACE);
            if (back) e->anchor = moku_edit_prev(e->text, from);
            else if (to < e->length) e->anchor = moku_edit_next(e->text, to, &c);
        }
        moku_edit_insert(e, "", 0);
        moku_edit_selection(e, &from, &to);
    }
    if (command && IsKeyPressed(KEY_A)) {
        e->anchor = 0;
        e->cursor = e->length;
    }
    if (command && from != to && (IsKeyPressed(KEY_C) || IsKeyPressed(KEY_X))) {
        char after = e->text[to];
        e->text[to] = '\0';
        SetClipboardText(e->text + from);
        e->text[to] = after;
        if (IsKeyPressed(KEY_X)) moku_edit_insert(e, "", 0);
    }
    if (command && IsKeyPressed(KEY_V)) paste(e, GetClipboardText());

    // an arrow without shift goes to the end of what is selected
    int line;
    float x;
    moku_edit_find(e, e->cursor, max, moku_ui_char_width, &line, &x);
    bool jump = from != to && !select;
    int target = -1;
    if (moku_ui_key(KEY_HOME) || (command && moku_ui_key(KEY_LEFT))) target = moku_edit_at(e, line, 0.0f, max, moku_ui_char_width);
    else if (moku_ui_key(KEY_END) || (command && moku_ui_key(KEY_RIGHT))) target = moku_edit_at(e, line, INFINITY, max, moku_ui_char_width);
    else if (moku_ui_key(KEY_LEFT)) target = jump ? from : moku_edit_prev(e->text, e->cursor);
    else if (moku_ui_key(KEY_RIGHT)) target = jump ? to : (e->cursor < e->length) ? moku_edit_next(e->text, e->cursor, &c) : e->length;
    else if (moku_ui_key(KEY_UP)) target = moku_edit_at(e, line - 1, x, max, moku_ui_char_width);
    else if (moku_ui_key(KEY_DOWN)) target = moku_edit_at(e, line + 1, x, max, moku_ui_char_width);
    if (target >= 0) moku_edit_move(e, target, select);
}

// the comment on the current move; a click starts typing, and a click elsewhere or escape stops it
static void draw_comment(moku_panel* p, Rectangle r, moku_tree* t) {
    if (p->node != t->cursor) load_comment(p, t);
    moku_edit* e = &p->edit;
    moku_ui_card(r);
    moku_ui_title(p->too_long ? "Comment (too long to edit here)" : "Comment", r.x + pad, r.y + pad, r.width, MOKU_BODY, MOKU_TEXT);
    Rectangle box = { r.x + pad - 8.0f, r.y + 34.0f, r.width - 2.0f * pad + 16.0f, r.height - 34.0f - 8.0f };
    float max = box.width - 24.0f;
    float left = box.x + 8.0f;
    float top = box.y + 6.0f - p->edit_scroll;

    // mouse
    Vector2 mouse = p->mouse;
    if (p->blocked) p->typing = false;
    bool inside = CheckCollisionPointRec(mouse, box);
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) || (p->typing && IsMouseButtonDown(MOUSE_BUTTON_LEFT) && inside)) {
        bool click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
        if (click) p->typing = inside && !p->too_long;
        if (p->typing) {
            int line = (int)floorf((mouse.y - top) / line_height);
            bool select = !click || IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
            moku_edit_move(e, moku_edit_at(e, line, mouse.x - left, max, moku_ui_char_width), select);
        }
    }

    // keys
    int cursor = e->cursor;
    int length = e->length;
    if (p->typing) type_comment(e, max);
    if (p->typing && IsKeyPressed(KEY_ESCAPE)) p->typing = false;
    if (!p->typing) moku_panel_commit(p, t);

    // scroll with the wheel, and to the cursor when it moves
    int line;
    int last_line;
    float x;
    moku_edit_find(e, e->length, max, moku_ui_char_width, &last_line, &x);
    moku_edit_find(e, e->cursor, max, moku_ui_char_width, &line, &x);
    float height = box.height - 12.0f;
    float cursor_y = (float)line * line_height;
    if (inside) p->edit_scroll -= GetMouseWheelMove() * line_height;
    if (e->cursor != cursor || e->length != length) {
        p->edit_scroll = fminf(fmaxf(p->edit_scroll, cursor_y + line_height - height), cursor_y);
    }
    float lowest = fmaxf((float)(last_line + 1) * line_height - height, 0.0f);
    p->edit_scroll = fminf(fmaxf(p->edit_scroll, 0.0f), lowest);
    top = box.y + 6.0f - p->edit_scroll;

    float roundness = 10.0f / fminf(box.width, box.height);
    if (p->typing) DrawRectangleRounded(box, roundness, 6, MOKU_INSET);
    BeginScissorMode((int)box.x, (int)box.y, (int)box.width, (int)box.height);
    int from;
    int to;
    moku_edit_selection(e, &from, &to);
    float y = top;
    for (int start = 0; start != -1 && y < box.y + box.height; y += line_height) {
        int next = moku_edit_line_after(e, start, max, moku_ui_char_width);
        int end = (next == -1) ? e->length : next;
        float glyph_x = left;
        for (int i = start; i < end && y > box.y - line_height;) {
            int c;
            int after = moku_edit_next(e->text, i, &c);
            float width = moku_ui_char_width(c);
            if (p->typing && i >= from && i < to) {
                DrawRectangleRec((Rectangle){ glyph_x, y, fmaxf(width, 4.0f), line_height }, MOKU_EDGE);
            }
            if (c != '\n') DrawTextCodepoint(moku_font(), c, (Vector2){ glyph_x, y + 2.0f }, MOKU_BODY, MOKU_TEXT);
            glyph_x += width;
            i = after;
        }
        start = next;
    }
    if (p->typing) DrawRectangleRec((Rectangle){ left + x, top + cursor_y, 1.5f, line_height }, MOKU_ACCENT);
    if (e->length == 0 && !p->typing) moku_ui_text("Click to write a comment", left, top + 2.0f, max, MOKU_BODY, MOKU_FAINT);
    EndScissorMode();
    if (lowest > 0.0f) {
        float track = box.height - 8.0f;
        float handle = fmaxf(track * height / (height + lowest), 20.0f);
        float bar_y = box.y + 4.0f + (track - handle) * p->edit_scroll / lowest;
        DrawRectangleRec((Rectangle){ box.x + box.width - 7.0f, bar_y, 4.0f, handle }, MOKU_EDGE);
    }
    if (p->typing) DrawRectangleRoundedLinesEx(box, roundness, 6, 1.0f, MOKU_ACCENT);
}

// what katago says, what to show of it on the board, and the suggestions
static void draw_analysis(moku_panel* p, Rectangle r, const moku_tree* t, const moku_analysis* a, moku_view* view, const char* katago, int point) {
    moku_ui_card(r);
    float x = r.x + pad;
    float y = r.y + pad;
    float width = r.width - 2.0f * pad;
    const char* labels[] = { "Suggestions", "Lines", "Territory", "Coordinates" };
    bool* values[] = { &view->suggestions, &view->lines, &view->territory, &view->coordinates };
    float space = width; // what is left between them
    for (int i = 0; i < 4; i++) space -= 22.0f + MeasureTextEx(moku_font(), labels[i], MOKU_BODY, 0.0f).x;
    for (int i = 0; i < 4; i++) {
        moku_ui_check(x, y, labels[i], values[i]);
        x += 22.0f + MeasureTextEx(moku_font(), labels[i], MOKU_BODY, 0.0f).x + space / 3.0f;
    }
    y += 28.0f;
    DrawRectangleRec((Rectangle){ r.x + pad, y, width, 1.0f }, MOKU_LINE);
    draw_table(p, (Rectangle){ r.x, y + 6.0f, r.width, 162.0f }, &t->cursor->board, (moku_tree_passes(t) >= 2) ? NULL : a, point);
    if (a == NULL) moku_ui_text(TextFormat("KataGo: %s", katago), r.x + pad, y + 32.0f, width, MOKU_BODY, MOKU_MUTED);
}

void moku_panel_use_tool(const moku_panel* p, moku_tree* t, int point) {
    int stone = (p->tool == MOKU_TOOL_BLACK) ? MOKU_BLACK : (p->tool == MOKU_TOOL_WHITE) ? MOKU_WHITE : MOKU_EMPTY;
    if (p->tool <= MOKU_TOOL_ERASE) {
        if (t->cursor->board.cells[point] == stone) stone = MOKU_EMPTY; // a second click takes it away
        moku_setup_stone(t, point, stone);
    }
    else if (p->tool <= MOKU_TOOL_CROSS) {
        moku_setup_mark(t, point, MOKU_TRIANGLE + p->tool - MOKU_TOOL_TRIANGLE);
    }
    else {
        moku_setup_label(t, point, p->tool == MOKU_TOOL_NUMBER);
    }
}

// the picture on a tool's button
static void draw_tool(int tool, Vector2 pos) {
    switch (tool) {
        case MOKU_TOOL_BLACK:
        case MOKU_TOOL_WHITE: moku_ui_stone(pos, 8.0f, (tool == MOKU_TOOL_BLACK) ? MOKU_BLACK : MOKU_WHITE); break;
        case MOKU_TOOL_ERASE: DrawRing(pos, 6.5f, 8.0f, 0.0f, 360.0f, 24, MOKU_MUTED); break;
        case MOKU_TOOL_TRIANGLE: moku_render_mark(MOKU_TRIANGLE, pos, 8.0f, MOKU_TEXT); break;
        case MOKU_TOOL_SQUARE: moku_render_mark(MOKU_SQUARE, pos, 8.0f, MOKU_TEXT); break;
        case MOKU_TOOL_CIRCLE: moku_render_mark(MOKU_CIRCLE, pos, 8.0f, MOKU_TEXT); break;
        case MOKU_TOOL_CROSS: moku_render_mark(MOKU_CROSS, pos, 8.0f, MOKU_TEXT); break;
        default: break; // the rest have a word for it
    }
}

// marks moves as correct, and makes a puzzle from the position on screen and what comes after it
static void draw_making(moku_panel* p, float x, float y, float width, float label, moku_tree* t) {
    const moku_node* node = t->cursor;
    moku_ui_text("This move", x, y + 6.0f, label, MOKU_BODY, MOKU_MUTED);
    static const char* const help[] = {
        "Play the solution, then add wrong moves to explain", "Solves the puzzle", "Not the answer, but it doesn't count as a miss", "On the way to a correct move",
        "Shown with the solution", "Counts as a miss. Play the reply that shows why", "Shows why that doesn't work",
        "Wrong until it or a later move is marked as correct"
    };
    static const int choices[] = { -1, 0, 1, -1, -1, 2, -1, 2 };
    static const moku_answer_kind kinds[] = { MOKU_ANSWER_CORRECT, MOKU_ANSWER_CLOSE, MOKU_ANSWER_NONE };
    moku_role role = moku_author_role(node);
    int chosen = choices[role];
    bool locked = GuiIsLocked(); // by a window
    moku_ui_lock(locked || role == MOKU_ROLE_START);
    moku_ui_choice((Rectangle){ x + label, y, width - label, 26.0f }, "Correct;Close;Wrong", &chosen);
    moku_ui_lock(locked);
    if (chosen != choices[role]) moku_setup_set_answer(t, kinds[chosen]);
    y += 30.0f;
    moku_ui_text(help[role], x + label, y, width - label, MOKU_SMALL, MOKU_MUTED);

    // the name of a set, and arrows to go through the ones there are
    y += 22.0f;
    const moku_books* b = &p->shelf.books;
    moku_ui_text("Add to", x, y + 6.0f, label, MOKU_BODY, MOKU_MUTED);
    moku_font_need(p->set);
    if (GuiTextBox((Rectangle){ x + label, y, width - label - 60.0f, 26.0f }, p->set, sizeof(p->set), p->naming)) p->naming = !p->naming;
    if (p->blocked || IsKeyPressed(KEY_ESCAPE)) p->naming = false;
    int set = moku_books_named(b, p->set);
    if (b->n == 0) GuiDisable();
    int step = (int)moku_ui_button((Rectangle){ x + width - 26.0f, y, 26.0f, 26.0f }, ">", false) - (int)moku_ui_button((Rectangle){ x + width - 56.0f, y, 26.0f, 26.0f }, "<", false);
    GuiEnable();
    if (step != 0) {
        set = (set == -1 && step < 0) ? b->n - 1 : (set + step + b->n) % b->n;
        snprintf(p->set, sizeof(p->set), "%s", b->list[set].name);
        p->naming = false;
    }

    if (p->naming || step != 0) p->note[0] = '\0'; // it was about another set

    y += 34.0f;
    const moku_node* start = moku_author_start(node);
    moku_lines lines = moku_author_count(start);
    const char* text = "Play the solution, and mark its last move as correct";
    if (lines.correct > 0) {
        text = TextFormat("%s to play, %d correct, %s%d wrong", (start->first_child->color == MOKU_BLACK) ? "Black" : "White", lines.correct,
            (lines.close > 0) ? TextFormat("%d close, ", lines.close) : "", lines.wrong);
    }
    else if (moku_author_count(t->root).correct > 0) {
        text = "Go back to where the puzzle starts to add it";
    }
    if (p->noted == node && p->note[0] != '\0') text = p->note;
    moku_ui_text(text, x, y + 7.0f, width - 100.0f, MOKU_SMALL, MOKU_MUTED);
    if (lines.correct == 0 || p->set[0] == '\0') GuiDisable();
    if (moku_ui_button((Rectangle){ x + width - 92.0f, y, 92.0f, 26.0f }, "Add puzzle", true)) p->add = true;
    GuiEnable();
}

// the edit tab
static void draw_tools(moku_panel* p, Rectangle r, moku_tree* t) {
    static const char* const words[MOKU_N_TOOLS] = { "Play", "", "", "", "", "", "", "", "A", "1" };
    static const char* const help[MOKU_N_TOOLS] = {
        "Play a move", "Put a black stone, or take it away", "Put a white stone, or take it away", "Take a stone away",
        "Mark with a triangle", "Mark with a square", "Mark with a circle", "Mark with a cross", "Mark with the next letter",
        "Mark with the next number"
    };
    moku_ui_card(r);
    float x = r.x + pad;
    float y = r.y + pad;
    float width = r.width - 2.0f * pad;
    float space = 4.0f;
    float size = (width - 18.0f) / 10.0f; // the first is a bit wider for its word
    bool first = p->tool == 0;
    moku_ui_strip((Rectangle){ x, y, width, 32.0f }, x + 2.0f + (first ? 0.0f : 14.0f + size * (float)p->tool), first ? size + 14.0f : size);
    x += 2.0f;
    for (int i = 0; i < MOKU_N_TOOLS; i++) {
        Rectangle button = { x, y + 2.0f, (i == 0) ? size + 14.0f : size, 28.0f };
        bool chosen = p->tool == i;
        GuiToggle(button, words[i], &chosen);
        if (chosen) p->tool = i;
        draw_tool(i, (Vector2){ button.x + button.width / 2.0f, button.y + 14.0f });
        x += button.width;
    }
    x = r.x + pad;
    y += 40.0f;
    moku_ui_text(help[p->tool], x, y, width - 160.0f, MOKU_SMALL, MOKU_MUTED);
    moku_ui_choice((Rectangle){ x + width - 150.0f, y - 4.0f, 150.0f, 24.0f }, "Position;Puzzle", &p->making);

    // everything below changes the tree, and a comment being typed belongs to the move it is about now
    y += 26.0f;
    float label = 82.0f;
    if (p->making) {
        draw_making(p, x, y, width, label, t);
        return;
    }
    float quarter = (width - label - 3.0f * space) / 4.0f;
    moku_ui_text("To play", x, y + 6.0f, label, MOKU_BODY, MOKU_MUTED);
    int turn = (t->cursor->board.to_move == MOKU_BLACK) ? 0 : 1;
    int before = turn;
    moku_ui_choice((Rectangle){ x + label, y, 2.0f * quarter + space, 26.0f }, "Black;White", &turn);
    if (turn != before) moku_setup_turn(t, (turn == 0) ? MOKU_BLACK : MOKU_WHITE);

    y += 34.0f;
    moku_ui_text("Variation", x, y + 6.0f, label, MOKU_BODY, MOKU_MUTED);
    static const char* const actions[] = { "Up", "Down", "Main line", "Delete" };
    for (int i = 0; i < 4; i++) {
        if (!moku_ui_button((Rectangle){ x + label + (float)i * (quarter + space), y, quarter, 26.0f }, actions[i], false)) {
            continue;
        }
        moku_panel_commit(p, t);
        if (i < 2) moku_tree_reorder(t, (i == 0) ? -1 : 1);
        if (i == 2) moku_tree_promote(t);
        if (i == 3) moku_tree_delete(t);
    }

    y += 34.0f;
    moku_ui_text("Changes", x, y + 6.0f, label, MOKU_BODY, MOKU_MUTED);
    bool undo = moku_ui_button((Rectangle){ x + label, y, quarter, 26.0f }, "Undo", false);
    bool redo = moku_ui_button((Rectangle){ x + label + quarter + space, y, quarter, 26.0f }, "Redo", false);
    if (undo || redo) moku_panel_commit(p, t);
    if (undo) moku_tree_undo(t);
    if (redo) moku_tree_redo(t);
    if (moku_ui_button((Rectangle){ x + label + 2.0f * (quarter + space), y, 2.0f * quarter + space, 26.0f }, "Game info", false)) p->info = true;
}

// the count, with the buttons that end it
static void draw_score(moku_panel* p, Rectangle r, const moku_tree* t) {
    moku_score* s = p->score;
    bool captures = moku_rules[moku_rules_find(t->root)].captures;
    const int* others = captures ? s->captures : s->stones;
    const char* names[] = { "Territory", captures ? "Captures" : "Stones", "Komi", "Total" };
    double values[4][2] = { { s->territory[MOKU_BLACK], s->territory[MOKU_WHITE] }, { others[MOKU_BLACK], others[MOKU_WHITE] }, { 0.0, s->bonus } };
    moku_ui_card(r);
    float x = r.x + pad;
    float y = r.y + pad;
    float width = r.width - 2.0f * pad;
    int kind = s->final;
    moku_ui_choice((Rectangle){ x, y, width, 28.0f }, "Estimate;Final", &kind);
    s->final = kind == 1;
    y += 38.0f;
    bool over = s->final && moku_tree_passes(t) >= 2;
    moku_ui_title(TextFormat(over ? "Game over: %s" : "%s", moku_score_result(s)), x, y, width, MOKU_LARGE, MOKU_ACCENT);
    moku_ui_text_right("Black", x + width * 0.7f, y + 6.0f, MOKU_SMALL, MOKU_MUTED);
    moku_ui_text_right("White", x + width, y + 6.0f, MOKU_SMALL, MOKU_MUTED);
    y += 28.0f;
    for (int i = 0; i < 4; i++) {
        moku_ui_text(names[i], x, y, width, MOKU_BODY, MOKU_TEXT);
        for (int side = 0; side < 2; side++) {
            moku_ui_text_right(TextFormat("%g", values[i][side]), x + width * (side == 0 ? 0.7f : 1.0f), y, MOKU_BODY, MOKU_TEXT);
            if (i < 3) values[3][side] += values[i][side];
        }
        y += 21.0f;
    }
    y += 4.0f;
    moku_ui_text("Click a group to switch it, or an area to leave it out.", x, y + 4.0f, width, MOKU_SMALL, MOKU_MUTED);
    if (s->final && !p->can_accept) moku_ui_text("This isn't where the game ended, so its result stays.", x, y + 22.0f, width, MOKU_SMALL, MOKU_MUTED);
    float half = (width - gap) / 2.0f;
    y = r.y + r.height - pad - 28.0f;
    if (s->final && p->can_accept && moku_ui_button((Rectangle){ x, y, half, 28.0f }, "Accept", true)) p->accept = true;
    if (moku_ui_button((Rectangle){ x + half + gap, y, half, 28.0f }, p->can_resume ? "Resume" : "Close", false)) p->resume = true;
}

void moku_panel_draw(moku_panel* p, Rectangle area, moku_tree* t, const moku_analysis* a, moku_settings* s, const char* katago, int point) {
    p->mouse = p->blocked ? (Vector2){ -1.0f, -1.0f } : GetMousePosition();
    float x = area.x + gap;
    float y = area.y + gap;
    float width = area.width - 2.0f * gap;
    bool solving = p->tab == MOKU_TAB_PUZZLES && p->shelf.playing;
    if (solving) moku_shelf_draw_title(&p->shelf, (Rectangle){ x, y, width, 128.0f });
    else draw_info(p, (Rectangle){ x, y, width, 128.0f }, t, a, s->animate);
    y += 128.0f + 4.0f;

    float tabs = 34.0f + gap;
    Rectangle under = { x, y + tabs, width, middle };
    p->hovered = -1;
    if (p->tab != MOKU_TAB_REVIEW || p->score != NULL) p->report.typing.box = 0;
    if (p->tab != MOKU_TAB_EDIT || p->score != NULL || !p->making) p->naming = false;
    if (p->score != NULL) {
        draw_score(p, (Rectangle){ x, y, width, tabs + middle }, t);
    }
    else {
        moku_ui_tabs((Rectangle){ x, y, width, 34.0f }, "Analyze;Edit;Review;Play;Puzzles", &p->tab);
        if (p->tab == MOKU_TAB_REVIEW || p->tab == MOKU_TAB_PUZZLES) {
            // these take the place of the tree and the comment
            p->typing = false;
            moku_panel_commit(p, t);
            Rectangle rest = { x, y + tabs, width, area.y + area.height - gap - y - tabs };
            if (p->tab == MOKU_TAB_REVIEW) moku_report_draw(&p->report, rest, p->mouse, t, p->review, &s->review);
            else moku_shelf_draw(&p->shelf, rest, p->mouse, &s->study);
            return;
        }
        if (p->tab == MOKU_TAB_EDIT) draw_tools(p, under, t);
        else if (p->tab == MOKU_TAB_PLAY) p->action = moku_match_draw(&p->match, under, p->play, &s->play, t);
        else draw_analysis(p, under, t, a, &s->view, katago, point);
    }
    y += tabs + middle + gap;

    // the tree is as high as its variations need, and the comment gets the rest
    float rest = area.y + area.height - y - 2.0f * gap;
    float tree = fminf(fmaxf((float)(p->layout.n_rows + 1) * node_size + 18.0f, 66.0f), floorf(rest * 0.5f));
    draw_tree(p, (Rectangle){ x, y, width, tree }, t);
    y += tree + gap;
    draw_comment(p, (Rectangle){ x, y, width, rest - tree }, t);
}
