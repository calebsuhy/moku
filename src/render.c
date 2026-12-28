#include "render.h"
#include "art.h"
#include "font.h"
#include "sgf.h"
#include "ui.h"
#include <raylib.h>
#include <math.h>
#include <stddef.h>

// drawing constants
static const float star_frac = 0.1f;     // star point radius as a fraction of the line spacing
static const float label_frac = 0.02f;   // label font size as a fraction of the width that stones can cover
static const float label_min = 10.0f;    // smallest label that stays reasonable
static const float strip_frac = 2.1f;    // wood past the outermost stones, which holds the labels, as a multiple of the label size
static const float held_height = 0.35f;  // of a stone before it is played, which is where it falls from
static const float held_alpha = 0.55f;   // how solid it is until then
static const float gap_frac = 0.03f;     // space around the wood as a fraction of the window's shorter side
static const float stone_frac = 0.48f;   // stone radius relative to cell size
static const float status_frac = 0.025f; // status font size as a fraction of the window's shorter side
static const float status_min = 16.0f;   // smallest status font size, in pixels
static const float var_frac = 0.36f;     // variation letter background radius relative to cell size
static const float hint_frac = 0.45f;    // suggestion circle radius relative to cell size
static const float ring_frac = 1.13f;    // outer edge of a ring around a suggestion, relative to the circle
static const Color plain = { 211, 170, 103, 255 }; // about the color of the wood, to hide lines with
static const Color ink = { 58, 41, 20, 255 };      // lines on the wood
static const Color label_ink = { 92, 66, 32, 255 };

// where the cell p is on screen
static Vector2 point_pos(const moku_grid* g, int p) {
    int stride = g->n + 2;
    return (Vector2){ moku_grid_px(g, p % stride - 1), moku_grid_py(g, p / stride - 1) };
}

// draws text centered on pos
static void draw_label(const char* text, Vector2 pos, float size, Color color) {
    Vector2 dim = MeasureTextEx(moku_font(), text, size, 0.0f);
    DrawTextEx(moku_font(), text, (Vector2){ pos.x - dim.x / 2.0f, pos.y - dim.y / 2.0f }, size, 0.0f, color);
}

// status font size for the current window
static float status_size(void) {
    float side = fminf((float)GetScreenWidth(), (float)GetScreenHeight());
    return fmaxf(side * status_frac, status_min);
}

moku_grid moku_render_grid(int w, int h, int n) {
    float shorter = (float)((w < h) ? w : h);
    float side = shorter * (1.0f - 2.0f * gap_frac);
    float strips = 2.0f * strip_frac;
    float stones = fminf(side / (1.0f + strips * label_frac), side - strips * label_min); // the width that they can cover
    float cell = stones / ((float)(n - 1) + 2.0f * stone_frac);

    return moku_grid_make(w, h, n, (shorter - (float)(n - 1) * cell) / 2.0f);
}

static float label_size_of(const moku_grid* g) {
    return fmaxf(((float)(g->n - 1) + 2.0f * stone_frac) * g->cell * label_frac, label_min);
}

void moku_render_board(const moku_grid* g, bool coordinates) {
    // sizes that follow the window
    float span = (g->n - 1) * g->cell;
    float label_size = label_size_of(g);
    float strip = label_size * strip_frac;
    float pad = g->cell * stone_frac + strip; // wood past the outer lines

    float side = span + 2.0f * pad;
    moku_art_board((Rectangle){ g->x0 - pad, g->y0 - pad, side, side });

    // lines, with thicker ones around them, on whole pixels of the screen so that they all look the same
    float scale = GetWindowScaleDPI().x;
    for (int i = 0; i < g->n; i++) {
        bool outer = i == 0 || i == g->n - 1;
        float thick = roundf((outer ? 2.0f : 1.2f) * scale) / scale;
        float past = outer ? 1.0f : 0.0f; // so the corners are filled
        float x = roundf((moku_grid_px(g, i) - thick / 2.0f) * scale) / scale + thick / 2.0f;
        float y = roundf((moku_grid_py(g, i) - thick / 2.0f) * scale) / scale + thick / 2.0f;
        DrawLineEx((Vector2){ x, g->y0 - past }, (Vector2){ x, g->y0 + span + past }, thick, ink);
        DrawLineEx((Vector2){ g->x0 - past, y }, (Vector2){ g->x0 + span + past, y }, thick, ink);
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
            DrawCircleV((Vector2){ moku_grid_px(g, col), y }, radius, ink);
        }
    }

    // coordinate labels
    if (!coordinates) {
        return;
    }
    float label_out = pad - strip * 0.5f;     // distance from the outer line to each label's center
    float top_label_y = g->y0 - label_out;    // center line of the column letters
    float left_label_x = g->x0 - label_out;   // center line of the row numbers
    for (int i = 0; i < g->n; i++) {
        // column letter above column i, in the top pad
        char letter[2] = { moku_grid_col_letter(i), '\0' };
        Vector2 letter_dim = MeasureTextEx(moku_font(), letter, label_size, 0.0f);
        Vector2 letter_pos = { moku_grid_px(g, i) - letter_dim.x / 2.0f, top_label_y - letter_dim.y / 2.0f };
        DrawTextEx(moku_font(), letter, letter_pos, label_size, 0.0f, label_ink);

        // row number left of row i, in the left pad
        const char* number = TextFormat("%d", g->n - i);
        Vector2 number_dim = MeasureTextEx(moku_font(), number, label_size, 0.0f);
        Vector2 number_pos = { left_label_x - number_dim.x / 2.0f, moku_grid_py(g, i) - number_dim.y / 2.0f };
        DrawTextEx(moku_font(), number, number_pos, label_size, 0.0f, label_ink);
    }
}

// a stone above the board: a height of 1 is well up in the air
static void draw_raised(const moku_grid* g, int p, int color, float height, float alpha) {
    float radius = g->cell * stone_frac;
    moku_art_shadow(point_pos(g, p), radius, height, alpha);
    moku_art_stone(point_pos(g, p), radius * (1.0f + 0.2f * height), color, alpha);
}

void moku_render_stones(const moku_grid* g, const moku_board* b, const moku_board* before, float since, int last_point, bool bad) {
    if (g->n != b->n) {
        return;
    }

    float radius = g->cell * stone_frac;
    float drop = fminf(since / MOKU_DROP, 1.0f);
    float height = held_height * (1.0f - drop * drop); // it falls faster and faster
    float alpha = held_alpha + (1.0f - held_alpha) * fminf(1.6f * drop, 1.0f);
    float lift = fminf(fmaxf(since - MOKU_DROP, 0.0f) / MOKU_LIFT, 1.0f);
    int cells = b->stride * b->stride;
    for (int i = 0; i < 3 * cells; i++) { // shadows, then stones, then what is in the air above them
        int p = i % cells;
        int layer = i / cells;
        bool stone = b->cells[p] == MOKU_BLACK || b->cells[p] == MOKU_WHITE;
        bool was = before != NULL && (before->cells[p] == MOKU_BLACK || before->cells[p] == MOKU_WHITE);
        bool moves = before != NULL && stone != was;
        if ((!stone && !was) || moves != (layer == 2)) {
            continue;
        }
        Vector2 pos = point_pos(g, p);
        if (layer == 0) moku_art_shadow(pos, radius, 0.0f, 1.0f);
        if (layer == 1) moku_art_stone(pos, radius, b->cells[p], 1.0f);
        if (layer == 2 && stone) draw_raised(g, p, b->cells[p], height, alpha);
        if (layer == 2 && !stone) draw_raised(g, p, before->cells[p], lift, 1.0f - lift);
    }
    if (last_point != MOKU_NO_POINT) {
        Color ring = bad ? MOKU_BAD : (b->cells[last_point] == MOKU_BLACK) ? WHITE : BLACK;
        ring = Fade(ring, fminf(fmaxf(since - MOKU_DROP, 0.0f) / 0.08f, 1.0f)); // once the stone is there
        DrawRing(point_pos(g, last_point), radius * 0.38f, radius * 0.5f, 0.0f, 360.0f, 36, ring);
    }
}

void moku_render_ghost(const moku_grid* g, int p, int color) {
    moku_art_stone(point_pos(g, p), g->cell * stone_frac, color, 0.4f);
}

void moku_render_held(const moku_grid* g, int p, int color) {
    draw_raised(g, p, color, held_height, held_alpha);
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
    float fit = (GetScreenWidth() - 2.0f * pos.x) / MeasureTextEx(moku_font(), text, size, 0.0f).x;
    size *= fminf(fit, 1.0f);
    DrawTextEx(moku_font(), text, pos, size, 0.0f, RAYWHITE);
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
            DrawCircleV(pos, g->cell * var_frac, plain);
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
        if (b->cells[p] == MOKU_EMPTY) DrawCircleV(pos, g->cell * var_frac, plain); // so the lines don't run through it
        moku_render_mark(m->shape[p], pos, g->cell * 0.27f, color);
        if (m->label[p] != NULL) {
            char text[16];
            moku_sgf_text(text, sizeof(text), m->label[p]);
            float size = g->cell * 0.6f;
            float width = MeasureTextEx(moku_font(), text, size, 0.0f).x;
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
            moku_art_stone(pos, g->cell * stone_frac, color, 1.0f);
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
    moku_render_stones(g, &live, NULL, 0.0f, MOKU_NO_POINT, false);
    for (int p = 0; p < b->stride * b->stride; p++) {
        if (s->dead[p]) moku_render_ghost(g, p, b->cells[p]);
        if (s->owner[p] != MOKU_EMPTY) draw_square(g, p, g->cell * 0.3f, (s->owner[p] == MOKU_BLACK) ? BLACK : WHITE);
    }
}

void moku_render_pass(const moku_grid* g, int color, bool over, bool bad, float since) {
    // in the wood past the lowest stones, which the labels leave free there
    float span = (float)(g->n - 1) * g->cell;
    float strip = label_size_of(g) * strip_frac;
    float t = fminf(fmaxf(since - (over ? MOKU_END : MOKU_HOLD), 0.0f) / MOKU_SHRINK, 1.0f);
    float large = (1.0f - t) * (1.0f - t);
    float size = strip * 0.5f * (1.0f + 1.2f * large) * (0.8f + 0.2f * fminf(since / 0.08f, 1.0f));
    const char* text = over ? "Game over, both players passed" : (color == MOKU_BLACK) ? "Black passed" : "White passed";
    float width = MeasureTextEx(moku_font(), text, size, 0.0f).x;
    float middle = g->y0 + span / 2.0f;
    float edge = g->y0 + span + g->cell * stone_frac + strip * 0.5f;
    Vector2 center = { g->x0 + span / 2.0f, edge + (middle - edge) * large };

    // a stone and the text, in a box like the ones around the board; both stones at the end
    float stone = size * 0.5f;
    float second = over ? size * 0.7f : 0.0f;
    Rectangle box = { center.x - (width + second) / 2.0f - size * 1.35f, center.y - size * 0.85f, width + second + size * 2.7f, size * 1.7f };
    for (int i = 1; i <= 6; i++) {
        float grow = size * 0.1f * (float)i;
        DrawRectangleRounded((Rectangle){ box.x - grow, box.y - grow + size * 0.2f, box.width + 2.0f * grow, box.height + 2.0f * grow }, 1.0f, 12, Fade(BLACK, 0.03f + 0.04f * large));
    }
    DrawRectangleRounded(box, 1.0f, 12, MOKU_CARD);
    DrawRectangleRoundedLinesEx(box, 1.0f, 12, bad ? 2.0f : 1.0f, bad ? MOKU_BAD : MOKU_EDGE);
    moku_ui_stone((Vector2){ box.x + size * 0.45f + stone, center.y }, stone, over ? MOKU_BLACK : color);
    if (over) moku_ui_stone((Vector2){ box.x + size * 0.45f + stone + second, center.y }, stone, MOKU_WHITE);
    DrawTextEx(moku_font(), text, (Vector2){ box.x + second + size * 1.85f, center.y - size / 2.0f }, size, 0.0f, MOKU_TEXT);
}
