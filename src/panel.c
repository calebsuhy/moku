#include "panel.h"
#include "grid.h"
#include "render.h"
#include "sgf.h"
#include "../third_party/raygui.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// sizes in pixels
static const float gap = 10.0f;       // between and around the cards
static const float pad = 12.0f;       // inside a card
static const float body = 14.0f;      // font sizes
static const float small = 12.5f;
static const float row_height = 22.0f; // of the suggestions
static const float node_size = 22.0f;  // between moves in the tree
static const float line_height = 19.0f; // of the comment
static const int max_rows = 6;

static const Color card_color = { 29, 32, 36, 255 };
static const Color inset_color = { 22, 24, 27, 255 };
static const Color edge_color = { 58, 64, 72, 255 };
static const Color text_color = { 232, 230, 225, 255 };
static const Color muted_color = { 154, 161, 171, 255 };
static const Color accent_color = { 233, 180, 76, 255 };

// width of a character at the body size
static float char_width(int c) {
    static float widths[0x500]; // found once each, since looking one up in the font is slow
    if (c == '\n') {
        return 0.0f;
    }
    if (c < 0 || c >= 0x500) {
        c = '?';
    }
    if (widths[c] == 0.0f) {
        Font font = moku_render_font();
        widths[c] = (float)GetGlyphInfo(font, c).advanceX * body / (float)font.baseSize;
    }

    return widths[c];
}

// draws text with its top left at x, y, cut off with dots when it is wider than max
static void draw_text(const char* text, float x, float y, float max, float size, Color color) {
    char cut[300];
    if (MeasureTextEx(moku_render_font(), text, size, 0.0f).x > max) {
        float width = 3.0f * char_width('.');
        int end = 0;
        while (text[end] != '\0' && end < 290) {
            int c;
            int next = moku_edit_next(text, end, &c);
            width += char_width(c);
            if (width * size / body > max) {
                break;
            }
            end = next;
        }
        snprintf(cut, sizeof(cut), "%.*s...", end, text);
        text = cut;
    }
    DrawTextEx(moku_render_font(), text, (Vector2){ x, y }, size, 0.0f, color);
}

// draws text that ends at x
static void draw_text_right(const char* text, float x, float y, float size, Color color) {
    x -= MeasureTextEx(moku_render_font(), text, size, 0.0f).x;
    DrawTextEx(moku_render_font(), text, (Vector2){ x, y }, size, 0.0f, color);
}

static void draw_card(Rectangle r) {
    DrawRectangleRounded(r, 16.0f / fminf(r.width, r.height), 8, card_color);
}

// name of a point such as Q16
static const char* point_name(const moku_board* b, int p) {
    if (p == MOKU_NO_POINT) {
        return "pass";
    }
    return TextFormat("%c%d", moku_grid_col_letter(p % b->stride - 1), b->n + 1 - p / b->stride);
}

// a lead such as B+2.4
static const char* lead_text(float lead) {
    return TextFormat("%c+%.1f", (lead >= 0.0f) ? 'B' : 'W', fabsf(lead));
}

bool moku_command_held(void) {
    return IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL)
        || IsKeyDown(KEY_LEFT_SUPER) || IsKeyDown(KEY_RIGHT_SUPER);
}

void moku_panel_init(moku_panel* p) {
    memset(p, 0, sizeof(*p));
    p->suggestions = true;
    p->line = true;
    p->coordinates = true;
    p->hovered = -1;
    p->winrate = -1.0f;

    GuiSetFont(moku_render_font());
    GuiSetStyle(DEFAULT, TEXT_SIZE, (int)body);
    GuiSetStyle(DEFAULT, TEXT_SPACING, 0);
    GuiSetStyle(DEFAULT, BACKGROUND_COLOR, ColorToInt(inset_color));
    for (int i = 0; i < 3; i++) { // normal, under the mouse, and pressed
        GuiSetStyle(DEFAULT, BORDER_COLOR_NORMAL + 3 * i, ColorToInt(i == 0 ? edge_color : accent_color));
        GuiSetStyle(DEFAULT, BASE_COLOR_NORMAL + 3 * i, ColorToInt(edge_color));
        GuiSetStyle(DEFAULT, TEXT_COLOR_NORMAL + 3 * i, ColorToInt(text_color));
    }
    GuiSetStyle(LISTVIEW, SCROLLBAR_WIDTH, 10);
    for (int i = 0; i < 3; i++) {
        GuiSetStyle(SLIDER, BORDER_COLOR_NORMAL + 3 * i, ColorToInt(i == 0 ? muted_color : accent_color)); // the handle
    }
}

int moku_panel_width(int w, int h) {
    int width = w * 3 / 8;
    width = (width < 380) ? 380 : (width > 560) ? 560 : width;

    return (w - width >= 420 && h >= 600) ? width : 0;
}

// the value of a property as one line of text; false when the file doesn't have it
static bool read_info(const moku_tree* t, const char* id, char out[128]) {
    const moku_prop* prop = moku_tree_prop(t->root, id);
    if (prop == NULL || moku_sgf_text(out, 128, prop->values->text) == 0) {
        return false;
    }
    for (char* c = out; *c != '\0'; c++) {
        if (*c == '\n') *c = ' ';
    }

    return true;
}

// one player: stone, name, rank, and captures
static void draw_player(const moku_tree* t, int color, Rectangle r) {
    const moku_board* b = &t->cursor->board;
    bool black = color == MOKU_BLACK;
    bool to_play = b->to_move == color && moku_tree_passes(t) < 2;
    Vector2 stone = { r.x + 11.0f, r.y + 18.0f };
    if (to_play) DrawCircleV(stone, 14.0f, accent_color);
    DrawCircleV(stone, 11.0f, black ? BLACK : RAYWHITE);

    char name[128];
    char rank[128];
    char full[260];
    if (!read_info(t, black ? "PB" : "PW", name)) {
        snprintf(name, sizeof(name), black ? "Black" : "White");
    }
    bool ranked = read_info(t, black ? "BR" : "WR", rank);
    snprintf(full, sizeof(full), "%s%s%s", name, ranked ? " " : "", ranked ? rank : "");
    float x = r.x + 34.0f;
    draw_text(full, x, r.y, r.width - 34.0f, body, text_color);
    const char* info = TextFormat("%d capture%s%s", b->captures[color], (b->captures[color] == 1) ? "" : "s",
        to_play ? ", to play" : "");
    draw_text(info, x, r.y + 19.0f, r.width - 34.0f, small, muted_color);
}

// players, who is winning, and where in the game this is
static void draw_info(moku_panel* p, Rectangle r, const moku_tree* t, const moku_analysis* a) {
    draw_card(r);
    float width = r.width - 2.0f * pad;
    float x = r.x + pad;
    float y = r.y + pad;
    draw_player(t, MOKU_BLACK, (Rectangle){ x, y, width / 2.0f - 6.0f, 36.0f });
    draw_player(t, MOKU_WHITE, (Rectangle){ x + width / 2.0f + 6.0f, y, width / 2.0f - 6.0f, 36.0f });

    y += 46.0f;
    DrawRectangleRec((Rectangle){ x, y, width, 20.0f }, inset_color);
    if (a != NULL) p->winrate = a->winrate;
    if (a != NULL || (p->waiting && p->winrate >= 0.0f)) {
        // without its numbers, the last bar stays up until katago answers, so it doesn't blink on every step
        DrawRectangleRec((Rectangle){ x, y, width * p->winrate, 20.0f }, BLACK);
        DrawRectangleRec((Rectangle){ x + width * p->winrate, y, width * (1.0f - p->winrate), 20.0f }, RAYWHITE);
    }
    if (a != NULL) {
        // each number goes on its own color, unless there is no room for it there
        if (a->winrate > 0.2f) draw_text(TextFormat("B %.1f%%", a->winrate * 100.0f), x + 8.0f, y + 3.0f, width, small, RAYWHITE);
        if (a->winrate < 0.8f) draw_text_right(TextFormat("%.1f%% W", (1.0f - a->winrate) * 100.0f), x + width - 8.0f, y + 3.0f, small, BLACK);
    }
    DrawRectangleLinesEx((Rectangle){ x, y, width, 20.0f }, 1.0f, edge_color);

    y += 28.0f;
    int move = moku_tree_depth(t);
    int last = move;
    for (const moku_node* node = t->cursor->first_child; node != NULL; node = node->first_child) {
        last += node->color != MOKU_EMPTY;
    }
    const char* over = (moku_tree_passes(t) >= 2) ? ", game over" : "";
    draw_text(TextFormat("Move %d of %d%s", move, last, over), x, y, width, small, muted_color);
    if (a != NULL) draw_text_right(lead_text(a->lead), x + width, y, small, text_color);
    char rules[32];
    snprintf(rules, sizeof(rules), "%s", moku_analysis_rules(t->root));
    rules[0] = (char)toupper((unsigned char)rules[0]);
    const char* text = TextFormat("%s, komi %g", rules, moku_analysis_komi(t->root));
    float text_width = MeasureTextEx(moku_render_font(), text, small, 0.0f).x;
    draw_text(text, x + (width - text_width) / 2.0f, y, width, small, muted_color);
}

// the suggestions as a table; sets p->hovered
static void draw_table(moku_panel* p, Rectangle r, const moku_board* b, const moku_analysis* a, int point) {
    static const char* const titles[] = { "Move", "Win", "Score", "Lost", "Visits", "Expected line" };
    static const float columns[] = { 0.0f, 58.0f, 108.0f, 164.0f, 208.0f, 262.0f };
    draw_card(r);
    float x = r.x + pad;
    float y = r.y + 8.0f;
    for (int i = 0; i < 6; i++) {
        draw_text(titles[i], x + columns[i], y, r.width, small, muted_color);
    }

    p->hovered = -1;
    y += row_height;
    for (int i = 0; a != NULL && i < a->n_moves && i < max_rows; i++) {
        const moku_suggestion* move = &a->moves[i];
        Rectangle row = { r.x, y, r.width, row_height };
        if (CheckCollisionPointRec(GetMousePosition(), row)) {
            p->hovered = i;
        }
        if (p->hovered == i || (point != MOKU_NO_POINT && point == move->point)) {
            DrawRectangleRec(row, edge_color);
        }

        char line[96] = "";
        for (int j = 0; j < move->n_line; j++) {
            size_t length = strlen(line);
            snprintf(line + length, sizeof(line) - length, "%s ", point_name(b, move->line[j]));
        }
        float text_y = y + 3.0f;
        DrawCircleV((Vector2){ x + 5.0f, y + row_height / 2.0f }, 5.0f, moku_render_loss_color(move->lost));
        draw_text(point_name(b, move->point), x + 16.0f, text_y, 42.0f, body, text_color);
        draw_text(TextFormat("%.1f%%", move->winrate * 100.0f), x + columns[1], text_y, 60.0f, body, text_color);
        draw_text(lead_text(move->lead), x + columns[2], text_y, 60.0f, body, text_color);
        draw_text(TextFormat("%.1f", move->lost), x + columns[3], text_y, 60.0f, body, muted_color);
        draw_text(TextFormat("%d", move->visits), x + columns[4], text_y, 60.0f, body, muted_color);
        draw_text(line, x + columns[5], text_y, r.width - 2.0f * pad - columns[5], body, muted_color);
        y += row_height;
    }
}

// the scroll closest to the old one that keeps the point at at least margin away from both ends of the view
static float follow(float scroll, float at, float view, float margin) {
    return fmaxf(fminf(scroll, view - margin - at), margin - at);
}

// the variation tree; a click on a move goes there
static void draw_tree(moku_panel* p, Rectangle r, moku_tree* t) {
    bool grew = p->layout.n_nodes != t->n_nodes;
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
        p->scroll.x = follow(p->scroll.x, (float)(col + 1) * node_size, r.width, 4.0f * node_size);
        p->scroll.y = follow(p->scroll.y, (float)(row + 1) * node_size, r.height, 1.5f * node_size);
    }
    Rectangle view;
    p->scroll.x += GetMouseWheelMoveV().x * node_size * (float)CheckCollisionPointRec(GetMousePosition(), r);
    GuiScrollPanel(r, NULL, content, &p->scroll, &view);

    Vector2 origin = { r.x + p->scroll.x + node_size, r.y + p->scroll.y + node_size };
    Vector2 mouse = GetMousePosition();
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
                DrawLineEx(from, turn, 1.5f, edge_color);
                DrawLineEx(turn, start, 1.5f, edge_color);
            }
            DrawLineEx(start, (Vector2){ origin.x + (float)end * node_size, y }, 1.5f, edge_color);
            continue;
        }

        int from = (chain->col > first_col) ? chain->col : first_col;
        int to = (end < last_col) ? end : last_col;
        for (int c = from; c <= to; c++) {
            const moku_node* node = l->nodes[chain->start + c - chain->col];
            Vector2 center = { origin.x + (float)c * node_size, y };
            if (node == t->cursor) DrawCircleV(center, 9.5f, accent_color);
            DrawCircleV(center, (node->color == MOKU_EMPTY) ? 4.0f : 7.0f, muted_color);
            if (node->color != MOKU_EMPTY) DrawCircleV(center, 6.0f, (node->color == MOKU_BLACK) ? BLACK : RAYWHITE);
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

// true on the press and on each repeat
static bool pressed(int key) {
    return IsKeyPressed(key) || IsKeyPressedRepeat(key);
}

// changes the comment by what was typed this frame; max is the width of its lines
static void type_comment(moku_edit* e, float max) {
    bool select = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
    bool command = moku_command_held();
    int from;
    int to;
    int c;
    while ((c = GetCharPressed()) > 0) {
        int n;
        const char* bytes = CodepointToUTF8(c, &n);
        if (!command) moku_edit_insert(e, bytes, n);
    }
    if (pressed(KEY_ENTER) || pressed(KEY_KP_ENTER)) moku_edit_insert(e, "\n", 1);

    moku_edit_selection(e, &from, &to);
    if (pressed(KEY_BACKSPACE) || pressed(KEY_DELETE)) {
        if (from == to) {
            bool back = pressed(KEY_BACKSPACE);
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

    int line;
    float x;
    moku_edit_find(e, e->cursor, max, char_width, &line, &x);
    if (pressed(KEY_HOME) || (command && pressed(KEY_LEFT))) {
        moku_edit_move(e, moku_edit_at(e, line, 0.0f, max, char_width), select);
    }
    else if (pressed(KEY_END) || (command && pressed(KEY_RIGHT))) {
        moku_edit_move(e, moku_edit_at(e, line, INFINITY, max, char_width), select);
    }
    else if (pressed(KEY_LEFT)) {
        moku_edit_move(e, (from != to && !select) ? from : moku_edit_prev(e->text, e->cursor), select);
    }
    else if (pressed(KEY_RIGHT) && from != to && !select) {
        moku_edit_move(e, to, false);
    }
    else if (pressed(KEY_RIGHT) && e->cursor < e->length) {
        moku_edit_move(e, moku_edit_next(e->text, e->cursor, &c), select);
    }
    else if (pressed(KEY_UP)) {
        moku_edit_move(e, moku_edit_at(e, line - 1, x, max, char_width), select);
    }
    else if (pressed(KEY_DOWN)) {
        moku_edit_move(e, moku_edit_at(e, line + 1, x, max, char_width), select);
    }
}

// the comment on the current move; a click starts typing, and a click elsewhere or escape stops it
static void draw_comment(moku_panel* p, Rectangle r, moku_tree* t) {
    if (p->node != t->cursor) load_comment(p, t);
    moku_edit* e = &p->edit;
    draw_card(r);
    draw_text(p->too_long ? "Comment (too long to edit here)" : "Comment", r.x + pad, r.y + 8.0f, r.width, small, muted_color);
    Rectangle box = { r.x + pad, r.y + 28.0f, r.width - 2.0f * pad, r.height - 28.0f - pad };
    float max = box.width - 24.0f;
    float left = box.x + 8.0f;
    float top = box.y + 6.0f - p->edit_scroll;

    // mouse
    Vector2 mouse = GetMousePosition();
    bool inside = CheckCollisionPointRec(mouse, box);
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) || (p->typing && IsMouseButtonDown(MOUSE_BUTTON_LEFT) && inside)) {
        bool click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
        if (click) p->typing = inside && !p->too_long;
        if (p->typing) {
            int line = (int)floorf((mouse.y - top) / line_height);
            bool select = !click || IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
            moku_edit_move(e, moku_edit_at(e, line, mouse.x - left, max, char_width), select);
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
    moku_edit_find(e, e->length, max, char_width, &last_line, &x);
    moku_edit_find(e, e->cursor, max, char_width, &line, &x);
    float height = box.height - 12.0f;
    float cursor_y = (float)line * line_height;
    if (inside) p->edit_scroll -= GetMouseWheelMove() * line_height;
    if (e->cursor != cursor || e->length != length) {
        p->edit_scroll = fminf(fmaxf(p->edit_scroll, cursor_y + line_height - height), cursor_y);
    }
    float lowest = fmaxf((float)(last_line + 1) * line_height - height, 0.0f);
    p->edit_scroll = fminf(fmaxf(p->edit_scroll, 0.0f), lowest);
    top = box.y + 6.0f - p->edit_scroll;

    DrawRectangleRec(box, inset_color);
    BeginScissorMode((int)box.x, (int)box.y, (int)box.width, (int)box.height);
    int from;
    int to;
    moku_edit_selection(e, &from, &to);
    float y = top;
    for (int start = 0; start != -1 && y < box.y + box.height; y += line_height) {
        int next = moku_edit_line_after(e, start, max, char_width);
        int end = (next == -1) ? e->length : next;
        float glyph_x = left;
        for (int i = start; i < end && y > box.y - line_height;) {
            int c;
            int after = moku_edit_next(e->text, i, &c);
            float width = char_width(c);
            if (p->typing && i >= from && i < to) {
                DrawRectangleRec((Rectangle){ glyph_x, y, fmaxf(width, 4.0f), line_height }, edge_color);
            }
            if (c != '\n') DrawTextCodepoint(moku_render_font(), c, (Vector2){ glyph_x, y + 2.0f }, body, text_color);
            glyph_x += width;
            i = after;
        }
        start = next;
    }
    if (p->typing) DrawRectangleRec((Rectangle){ left + x, top + cursor_y, 1.5f, line_height }, accent_color);
    if (e->length == 0 && !p->typing) draw_text("Click to write a comment", left, top + 2.0f, max, body, muted_color);
    EndScissorMode();
    if (lowest > 0.0f) {
        float track = box.height - 8.0f;
        float handle = fmaxf(track * height / (height + lowest), 20.0f);
        float bar_y = box.y + 4.0f + (track - handle) * p->edit_scroll / lowest;
        DrawRectangleRec((Rectangle){ box.x + box.width - 7.0f, bar_y, 4.0f, handle }, edge_color);
    }
    DrawRectangleLinesEx(box, 1.0f, p->typing ? accent_color : edge_color);
}

void moku_panel_draw(moku_panel* p, Rectangle area, moku_tree* t, const moku_analysis* a, const char* katago, int point) {
    float x = area.x + gap;
    float y = area.y + gap;
    float width = area.width - 2.0f * gap;
    draw_info(p, (Rectangle){ x, y, width, 116.0f }, t, a);
    y += 116.0f + gap;

    // what to show on the board
    draw_text(TextFormat("KataGo: %s", katago), x + 2.0f, y, width, small, muted_color);
    y += 22.0f;
    const char* labels[] = { "Suggestions", "Lines", "Territory", "Coordinates" };
    bool* values[] = { &p->suggestions, &p->line, &p->territory, &p->coordinates };
    float space = width - 2.0f; // what is left between them
    for (int i = 0; i < 4; i++) space -= 24.0f + MeasureTextEx(moku_render_font(), labels[i], body, 0.0f).x;
    float box_x = x + 2.0f;
    for (int i = 0; i < 4; i++) {
        GuiCheckBox((Rectangle){ box_x, y, 16.0f, 16.0f }, labels[i], values[i]);
        box_x += 24.0f + MeasureTextEx(moku_render_font(), labels[i], body, 0.0f).x + space / 3.0f;
    }
    y += 16.0f + gap;

    float table = 14.0f + row_height * (float)(max_rows + 1);
    draw_table(p, (Rectangle){ x, y, width, table }, &t->cursor->board, (moku_tree_passes(t) >= 2) ? NULL : a, point);
    y += table + gap;

    // the tree and the comment share the rest
    float rest = area.y + area.height - y - 2.0f * gap;
    draw_tree(p, (Rectangle){ x, y, width, floorf(rest * 0.45f) }, t);
    y += floorf(rest * 0.45f) + gap;
    draw_comment(p, (Rectangle){ x, y, width, rest * 0.55f }, t);
}
