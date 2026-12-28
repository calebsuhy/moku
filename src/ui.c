#include "ui.h"
#include "edit.h"
#include "grid.h"
#include "render.h"
#include "../third_party/raygui.h"

#include <math.h>
#include <stdio.h>

void moku_ui_init(void) {
    GuiSetFont(moku_render_font());
    GuiSetStyle(DEFAULT, TEXT_SIZE, (int)MOKU_BODY);
    GuiSetStyle(DEFAULT, TEXT_SPACING, 0);
    GuiSetStyle(DEFAULT, BACKGROUND_COLOR, ColorToInt(MOKU_INSET));
    for (int i = 0; i < 3; i++) { // normal, under the mouse, and pressed
        GuiSetStyle(DEFAULT, BORDER_COLOR_NORMAL + 3 * i, ColorToInt(i == 0 ? MOKU_EDGE : MOKU_ACCENT));
        GuiSetStyle(DEFAULT, BASE_COLOR_NORMAL + 3 * i, ColorToInt(MOKU_EDGE));
        GuiSetStyle(DEFAULT, TEXT_COLOR_NORMAL + 3 * i, ColorToInt(MOKU_TEXT));
    }
    GuiSetStyle(DEFAULT, BORDER_COLOR_DISABLED, ColorToInt(MOKU_EDGE));
    GuiSetStyle(DEFAULT, BASE_COLOR_DISABLED, ColorToInt(MOKU_CARD));
    GuiSetStyle(DEFAULT, TEXT_COLOR_DISABLED, ColorToInt(MOKU_MUTED));
    GuiSetStyle(TOGGLE, BASE_COLOR_NORMAL, ColorToInt(MOKU_CARD)); // darker when it is not chosen
    GuiSetStyle(LISTVIEW, SCROLLBAR_WIDTH, 10);
    for (int i = 0; i < 3; i++) {
        GuiSetStyle(SLIDER, BORDER_COLOR_NORMAL + 3 * i, ColorToInt(i == 0 ? MOKU_MUTED : MOKU_ACCENT)); // the handle of a scroll bar
    }
    GuiSetStyle(SLIDER, BASE_COLOR_NORMAL, ColorToInt(MOKU_INSET));
    GuiSetStyle(SLIDER, BASE_COLOR_PRESSED, ColorToInt(MOKU_ACCENT)); // the handle of a slider, which raygui calls pressed
}

void moku_ui_lock(bool locked) {
    if (locked) GuiLock();
    else GuiUnlock();
}

bool moku_ui_command_held(void) {
    return IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL)
        || IsKeyDown(KEY_LEFT_SUPER) || IsKeyDown(KEY_RIGHT_SUPER);
}

bool moku_ui_key(int key) {
    return IsKeyPressed(key) || IsKeyPressedRepeat(key);
}

float moku_ui_char_width(int c) {
    static float widths[0x500]; // found once each, since looking one up in the font is slow
    if (c == '\n') {
        return 0.0f;
    }
    if (c < 0 || c >= 0x500) {
        c = '?';
    }
    if (widths[c] == 0.0f) {
        Font font = moku_render_font();
        widths[c] = (float)GetGlyphInfo(font, c).advanceX * MOKU_BODY / (float)font.baseSize;
    }

    return widths[c];
}

void moku_ui_text(const char* text, float x, float y, float max, float size, Color color) {
    char cut[300];
    if (MeasureTextEx(moku_render_font(), text, size, 0.0f).x > max) {
        float width = 3.0f * moku_ui_char_width('.');
        int end = 0;
        while (text[end] != '\0' && end < 290) {
            int c;
            int next = moku_edit_next(text, end, &c);
            width += moku_ui_char_width(c);
            if (width * size / MOKU_BODY > max) {
                break;
            }
            end = next;
        }
        snprintf(cut, sizeof(cut), "%.*s...", end, text);
        text = cut;
    }
    DrawTextEx(moku_render_font(), text, (Vector2){ x, y }, size, 0.0f, color);
}

void moku_ui_text_right(const char* text, float x, float y, float size, Color color) {
    x -= MeasureTextEx(moku_render_font(), text, size, 0.0f).x;
    DrawTextEx(moku_render_font(), text, (Vector2){ x, y }, size, 0.0f, color);
}

const char* moku_ui_point(const moku_board* b, int p) {
    if (p == MOKU_NO_POINT) {
        return "pass";
    }
    return TextFormat("%c%d", moku_grid_col_letter(p % b->stride - 1), b->n + 1 - p / b->stride);
}

void moku_ui_card(Rectangle r) {
    DrawRectangleRounded(r, 16.0f / fminf(r.width, r.height), 8, MOKU_CARD);
}

float moku_ui_follow(float scroll, float at, float view, float margin) {
    return fmaxf(fminf(scroll, view - margin - at), margin - at);
}
