#include "render.h"
#include <raylib.h>
#include <math.h>
#include <stddef.h>

// drawing constants
static const char* font_file = "assets/fonts/DejaVuSans.ttf"; // relative to the moku executable
static const int font_base = 64;        // pixel height the glyphs are rasterized at; drawn sizes scale from it
static const float star_frac = 0.1f;    // star point radius as a fraction of the line spacing
static const float label_frac = 0.02f;  // label font size as a fraction of the grid's span
static const float label_out_frac = 2.0f / 3.0f; // label centers sit this far across the pad, from the outer line toward the wood's edge
static const float label_min = 10.0f;   // smallest label that stays reasonable
static const float pad_frac = 3.0f;     // board pad as a multiple of the label size

// state
static Font label_font; // set by moku_render_init

void moku_render_init(void) {
    const char* path = TextFormat("%s%s", GetApplicationDirectory(), font_file);
    label_font = LoadFontEx(path, font_base, NULL, 0);
    if (!IsFontValid(label_font)) {
        label_font = GetFontDefault(); // file missing: fall back so the labels still draw
        return;
    }
    SetTextureFilter(label_font.texture, TEXTURE_FILTER_BILINEAR); // smooth when scaled
}

void moku_render_shutdown(void) {
    UnloadFont(label_font); // leaves the default font alone on its own
}

void moku_render_board(const moku_grid* g) {
    // sizes that follow the window 
    float span = (g->n - 1) * g->cell;
    float label_size = fmaxf(span * label_frac, label_min);
    float pad = label_size * pad_frac; // wood past the outer lines; holds the labels

    // background
    Vector2 board_pos = { g->x0 - pad, g->y0 - pad };
    float w = g->cell * (g->n - 1) + 2 * pad;
    float h = g->cell * (g->n - 1) + 2 * pad;
    Vector2 board_size = { w, h };
    Color bg = { 198, 152, 92, 255 };
    DrawRectangleV(board_pos, board_size, bg);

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
