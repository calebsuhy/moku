#include "render.h"
#include "sgf.h"
#include <raylib.h>
#include <math.h>
#include <stddef.h>

// drawing constants
static const char* font_file = "assets/fonts/DejaVuSans.ttf"; // relative to the moku executable
static const int font_base = 64;         // pixel height the glyphs are rasterized at; drawn sizes scale from it
static const float star_frac = 0.1f;     // star point radius as a fraction of the line spacing
static const float label_frac = 0.02f;   // label font size as a fraction of the grid's span
static const float label_out_frac = 2.0f / 3.0f; // label centers sit this far across the pad, from the outer line toward the wood's edge
static const float label_min = 10.0f;    // smallest label that stays reasonable
static const float pad_frac = 3.0f;      // board pad as a multiple of the label size
static const float stone_frac = 0.48f;   // stone radius relative to cell size
static const float status_frac = 0.025f; // status font size as a fraction of the window's shorter side
static const float status_min = 16.0f;   // smallest status font size, in pixels
static const float var_frac = 0.36f;     // variation letter background radius relative to cell size
static const float hint_frac = 0.45f;    // suggestion circle radius relative to cell size
static const float ring_frac = 1.13f;    // outer edge of a ring around a suggestion, relative to the circle
static const Color wood = { 198, 152, 92, 255 }; // board background

// state
static Font label_font; // set by moku_render_init
                    
static void draw_stone(Vector2 center, float radius, int color, float alpha) {
    if (color != MOKU_BLACK && color != MOKU_WHITE) {
        return;
    }

    float offset = radius * 0.08f;
    Vector2 shadow = { center.x + offset, center.y + offset };
    DrawCircleV(shadow, radius, Fade(BLACK, 0.3f * alpha));

    if (color == MOKU_BLACK) {
        DrawCircleV(center, radius, Fade(BLACK, alpha));
    }
    else if (color == MOKU_WHITE) {
        DrawCircleV(center, radius, Fade(BLACK, alpha));
        DrawCircleV(center, radius - 1.5f, Fade(WHITE, alpha));
    }
}

// where the cell p is on screen
static Vector2 point_pos(const moku_grid* g, int p) {
    int stride = g->n + 2;
    return (Vector2){ moku_grid_px(g, p % stride - 1), moku_grid_py(g, p / stride - 1) };
}

// draws text centered on pos
static void draw_label(const char* text, Vector2 pos, float size, Color color) {
    Vector2 dim = MeasureTextEx(label_font, text, size, 0.0f);
    DrawTextEx(label_font, text, (Vector2){ pos.x - dim.x / 2.0f, pos.y - dim.y / 2.0f }, size, 0.0f, color);
}

// status font size for the current window
static float status_size(void) {
    float side = fminf((float)GetScreenWidth(), (float)GetScreenHeight());
    return fmaxf(side * status_frac, status_min);
}

void moku_render_init(void) {
    const char* path = TextFormat("%s%s", GetApplicationDirectory(), font_file);

    // letters for most european languages, and the punctuation that programs like to put in
    static const int ranges[][2] = { { 0x20, 0x17f }, { 0x370, 0x3ff }, { 0x400, 0x45f }, { 0x2010, 0x2027 } };
    int codepoints[1024];
    int n = 0;
    for (int i = 0; i < 4; i++) {
        for (int c = ranges[i][0]; c <= ranges[i][1]; c++) codepoints[n++] = c;
    }
    label_font = LoadFontEx(path, font_base, codepoints, n);
    if (!IsFontValid(label_font)) {
        label_font = GetFontDefault(); // file missing: fall back so the labels still draw
        return;
    }
    GenTextureMipmaps(&label_font.texture); // small text needs these to stay smooth
    SetTextureFilter(label_font.texture, TEXTURE_FILTER_TRILINEAR);
}

void moku_render_shutdown(void) {
    UnloadFont(label_font); // leaves the default font alone on its own
}

Font moku_render_font(void) {
    return label_font;
}

void moku_render_board(const moku_grid* g, bool coordinates) {
    // sizes that follow the window 
    float span = (g->n - 1) * g->cell;
    float label_size = fmaxf(span * label_frac, label_min);
    float pad = label_size * pad_frac; // wood past the outer lines; holds the labels

    // background
    Vector2 board_pos = { g->x0 - pad, g->y0 - pad };
    float w = g->cell * (g->n - 1) + 2 * pad;
    float h = g->cell * (g->n - 1) + 2 * pad;
    Vector2 board_size = { w, h };
    DrawRectangleV(board_pos, board_size, wood);

    // lines
    float line_length = (g->n - 1) * g->cell;
    for (int i = 0; i < g->n; i++) {
        Vector2 v_start_pos = { moku_grid_px(g, i), g->y0 };
        Vector2 v_end_pos = { moku_grid_px(g, i), g->y0 + line_length };
        Vector2 h_start_pos = { g->x0, moku_grid_py(g, i)};
        Vector2 h_end_pos = { g->x0 + line_length, moku_grid_py(g, i) };
        DrawLineEx(v_start_pos, v_end_pos, 1.5f, BLACK);
        DrawLineEx(h_start_pos, h_end_pos, 1.5f, BLACK);
    }
    
    // star points
    int star_lines[3];
    int count = moku_grid_star_lines(g->n, star_lines);
    float radius = g->cell * star_frac;
    for (int i = 0; i < count; i++) {
        int row = star_lines[i];
        float y = moku_grid_py(g, row);
        for (int j = 0; j < count; j++) {
            int col = star_lines[j];
            float x = moku_grid_px(g, col);
            Vector2 center = { x, y };
            DrawCircleV(center, radius, BLACK);
        }
    } 

    // coordinate labels
    if (!coordinates) {
        return;
    }
    float label_out = pad * label_out_frac;   // distance from the outer line to each label's center
    float top_label_y = g->y0 - label_out;    // center line of the column letters
    float left_label_x = g->x0 - label_out;   // center line of the row numbers
    for (int i = 0; i < g->n; i++) {
        // column letter above column i, in the top pad
        char letter[2] = { moku_grid_col_letter(i), '\0' };
        Vector2 letter_dim = MeasureTextEx(label_font, letter, label_size, 0.0f);
        Vector2 letter_pos = { moku_grid_px(g, i) - letter_dim.x / 2.0f, top_label_y - letter_dim.y / 2.0f };
        DrawTextEx(label_font, letter, letter_pos, label_size, 0.0f, BLACK);

        // row number left of row i, in the left pad
        const char* number = TextFormat("%d", g->n - i);
        Vector2 number_dim = MeasureTextEx(label_font, number, label_size, 0.0f);
        Vector2 number_pos = { left_label_x - number_dim.x / 2.0f, moku_grid_py(g, i) - number_dim.y / 2.0f };
        DrawTextEx(label_font, number, number_pos, label_size, 0.0f, BLACK);
    }
}

void moku_render_stones(const moku_grid* g, const moku_board* b, int last_point, bool bad) {
    if (g->n != b->n) {
        return;
    }

    float radius = g->cell * stone_frac;
    for (int row = 0; row < g->n; row++) {
        float y = moku_grid_py(g, row);
        for (int col = 0; col < g->n; col++) {
            float x = moku_grid_px(g, col);
            int p = moku_board_point(b, col, row);
            int color = b->cells[p];
            Vector2 center = { x, y };
            draw_stone(center, radius, color, 1.0f);
            if (p == last_point) {
                Color ring = bad ? MOKU_BAD : (color == MOKU_BLACK) ? WHITE : BLACK;
                DrawRing(center, radius * 0.38f, radius * 0.5f, 0.0f, 360.0f, 36, ring);
            }
        }   
    }
}

void moku_render_ghost(const moku_grid* g, int p, int color) {
    draw_stone(point_pos(g, p), g->cell * stone_frac, color, 0.4f);
}


float moku_render_status_height(void) {
    return status_size() * 2.0f; // the text plus half its height above and below
}

void moku_render_status(const moku_board* b, int move, bool over, const char* katago, float y) {
    float size = status_size();
    Vector2 pos = { size * 0.6f, y + size * 0.5f };

    const char* turn = "White to move";
    if (over) {
        turn = "Both passed";
    }
    else if (b->to_move == MOKU_BLACK) {
        turn = "Black to move";
    }
    const char* text = TextFormat("Move %d -- %s -- Captures: Black %d, White %d -- KataGo: %s",
        move, turn, b->captures[MOKU_BLACK], b->captures[MOKU_WHITE], katago);
    float fit = (GetScreenWidth() - 2.0f * pos.x) / MeasureTextEx(label_font, text, size, 0.0f).x;
    size *= fminf(fit, 1.0f);
    DrawTextEx(label_font, text, pos, size, 0.0f, RAYWHITE);
}

void moku_render_variations(const moku_grid* g, const moku_node* node, const moku_analysis* a) {
    bool only = node->first_child == node->last_child;
    char letter = 'A';
    for (const moku_node* child = node->first_child; child != NULL && letter <= 'Z'; child = child->next_sibling, letter++) {
        if (child->point == MOKU_NO_POINT) {
            continue;
        }
        Vector2 pos = point_pos(g, child->point);
        bool suggested = false;
        for (int i = 0; a != NULL && i < a->n_moves; i++) {
            suggested = suggested || a->moves[i].point == child->point;
        }
        char label[2] = { letter, '\0' };
        if (only) {
            // around the suggestion, or just inside its edge when the best move's ring is there already
            bool best = a != NULL && a->n_moves > 0 && a->moves[0].point == child->point;
            float radius = g->cell * hint_frac * (best ? ring_frac - 0.13f : ring_frac);
            DrawRing(pos, radius - g->cell * 0.06f, radius, 0.0f, 360.0f, 48, WHITE);
        }
        else if (suggested) {
            float radius = g->cell * 0.2f; // on the corner of the suggestion, clear of its numbers
            pos.x -= g->cell * 0.4f;
            pos.y -= g->cell * 0.4f;
            DrawCircleV(pos, radius, (Color){ 20, 22, 25, 255 });
            draw_label(label, pos, radius * 1.7f, WHITE);
        }
        else {
            DrawCircleV(pos, g->cell * var_frac, wood);
            draw_label(label, pos, g->cell * 0.6f, BLACK);
        }
    }
}

void moku_render_mark(int shape, Vector2 pos, float radius, Color color) {
    float thick = fmaxf(radius * 0.22f, 1.5f);
    float r = radius * 0.8f;
    if (shape == MOKU_TRIANGLE) DrawPolyLinesEx(pos, 3, radius, -90.0f, thick, color);
    if (shape == MOKU_SQUARE) DrawRectangleLinesEx((Rectangle){ pos.x - r, pos.y - r, 2.0f * r, 2.0f * r }, thick, color);
    if (shape == MOKU_CIRCLE) DrawRing(pos, radius - thick, radius, 0.0f, 360.0f, 36, color);
    if (shape == MOKU_CROSS) {
        DrawLineEx((Vector2){ pos.x - r, pos.y - r }, (Vector2){ pos.x + r, pos.y + r }, thick, color);
        DrawLineEx((Vector2){ pos.x - r, pos.y + r }, (Vector2){ pos.x + r, pos.y - r }, thick, color);
    }
}

void moku_render_marks(const moku_grid* g, const moku_board* b, const moku_marks* m) {
    for (int p = 0; p < b->stride * b->stride; p++) {
        if (m->shape[p] == MOKU_NO_MARK && m->label[p] == NULL) {
            continue;
        }
        Vector2 pos = point_pos(g, p);
        Color color = (b->cells[p] == MOKU_BLACK) ? WHITE : BLACK;
        if (b->cells[p] == MOKU_EMPTY) DrawCircleV(pos, g->cell * var_frac, wood); // so the lines don't run through it
        moku_render_mark(m->shape[p], pos, g->cell * 0.27f, color);
        if (m->label[p] != NULL) {
            char text[16];
            moku_sgf_text(text, sizeof(text), m->label[p]);
            float size = g->cell * 0.6f;
            float width = MeasureTextEx(label_font, text, size, 0.0f).x;
            draw_label(text, pos, size * fminf(g->cell * 0.8f / fmaxf(width, 1.0f), 1.0f), color);
        }
    }
}

Color moku_render_loss_color(float lost) {
    static const float limits[] = { 0.3f, 1.0f, 2.0f, 3.5f }; // points lost where the next color starts
    const Color colors[] = {
        { 76, 195, 138, 255 }, { 166, 207, 75, 255 }, { 230, 196, 64, 255 }, { 240, 151, 58, 255 }, MOKU_BAD
    };
    int c = 0;
    while (c < 4 && lost >= limits[c]) {
        c++;
    }

    return colors[c];
}

void moku_render_suggestions(const moku_grid* g, const moku_analysis* a) {
    float radius = g->cell * hint_frac;
    for (int i = a->n_moves - 1; i >= 0; i--) {
        const moku_suggestion* move = &a->moves[i];
        if (move->point == MOKU_NO_POINT) {
            continue;
        }
        Vector2 pos = point_pos(g, move->point);
        DrawCircleV(pos, radius, moku_render_loss_color(move->lost));
        if (i == 0) {
            DrawRing(pos, radius, radius * ring_frac, 0.0f, 360.0f, 48, BLACK);
        }

        float percent = move->winrate * 100.0f;
        float lost = roundf(move->lost * 10.0f) / 10.0f; // so a tiny loss is 0.0 and not -0.0
        Vector2 top = { pos.x, pos.y - radius * 0.27f };
        Vector2 bottom = { pos.x, pos.y + radius * 0.42f };
        draw_label(TextFormat(percent < 99.95f ? "%.1f" : "%.0f", percent), top, radius * 0.72f, BLACK);
        draw_label(TextFormat(lost < 10.0f ? "%.1f" : "%.0f", lost > 0.0f ? -lost : 0.0f), bottom, radius * 0.6f, BLACK);
    }
}

void moku_render_line(const moku_grid* g, const moku_suggestion* move, int color) {
    bool drawn[MOKU_BOARD_CELLS] = { false }; // a point can come up again after a capture; the first time counts
    for (int i = 0; i < move->n_line; i++) {
        int p = move->line[i];
        if (p != MOKU_NO_POINT && !drawn[p]) {
            drawn[p] = true;
            Vector2 pos = point_pos(g, p);
            draw_stone(pos, g->cell * stone_frac, color, 1.0f);
            draw_label(TextFormat("%d", i + 1), pos, g->cell * 0.5f, (color == MOKU_BLACK) ? WHITE : BLACK);
        }
        color = moku_board_opponent(color);
    }
}

// draws a square of side centered on the cell p
static void draw_square(const moku_grid* g, int p, float side, Color color) {
    Vector2 pos = point_pos(g, p);
    DrawRectangleV((Vector2){ pos.x - side / 2.0f, pos.y - side / 2.0f }, (Vector2){ side, side }, color);
}

void moku_render_territory(const moku_grid* g, const moku_board* b, const moku_analysis* a) {
    for (int p = 0; p < b->stride * b->stride; p++) {
        if (b->cells[p] != MOKU_BORDER) {
            draw_square(g, p, g->cell, Fade(a->owner[p] > 0.0f ? BLACK : WHITE, fabsf(a->owner[p]) * 0.5f));
        }
    }
}

void moku_render_dead(const moku_grid* g, const moku_board* b, const moku_analysis* a) {
    for (int p = 0; p < b->stride * b->stride; p++) {
        if (b->cells[p] == MOKU_BLACK && a->owner[p] < -0.5f) draw_square(g, p, g->cell * 0.4f, WHITE);
        if (b->cells[p] == MOKU_WHITE && a->owner[p] > 0.5f) draw_square(g, p, g->cell * 0.4f, BLACK);
    }
}

void moku_render_score(const moku_grid* g, const moku_score* s) {
    const moku_board* b = &s->node->board;
    moku_board live = moku_score_live(s);
    moku_render_stones(g, &live, MOKU_NO_POINT, false);
    for (int p = 0; p < b->stride * b->stride; p++) {
        if (s->dead[p]) moku_render_ghost(g, p, b->cells[p]);
        if (s->owner[p] != MOKU_EMPTY) draw_square(g, p, g->cell * 0.3f, (s->owner[p] == MOKU_BLACK) ? BLACK : WHITE);
    }
}

void moku_render_pass(const moku_grid* g, int color, bool bad) {
    // in the wood past the last line, which the labels leave free there
    float span = (float)(g->n - 1) * g->cell;
    float size = fmaxf(span * label_frac, label_min);
    float space = size * pad_frac;
    size = space * 0.45f;
    const char* text = (color == MOKU_BLACK) ? "Black passed" : "White passed";
    float width = MeasureTextEx(label_font, text, size, 0.0f).x;
    Vector2 center = { g->x0 + span / 2.0f, g->y0 + span + space * 0.58f };
    Rectangle badge = { center.x - width / 2.0f - size * 0.8f, center.y - size * 0.75f, width + size * 1.6f, size * 1.5f };
    DrawRectangleRounded(badge, 1.0f, 12, (color == MOKU_BLACK) ? BLACK : RAYWHITE);
    DrawRectangleRoundedLinesEx(badge, 1.0f, 12, 2.0f, bad ? MOKU_BAD : BLACK); // so a white one stands out from white stones
    DrawTextEx(label_font, text, (Vector2){ center.x - width / 2.0f, center.y - size / 2.0f }, size, 0.0f, (color == MOKU_BLACK) ? RAYWHITE : BLACK);
}
