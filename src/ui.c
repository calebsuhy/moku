#include "ui.h"
#include "art.h"
#include "edit.h"
#include "font.h"
#include "grid.h"
#include "../third_party/raygui.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static float widths[0x10000]; // of each character once it was needed, since looking one up in the font is slow

void moku_ui_init(void) {
    GuiSetFont(moku_font());
    GuiSetStyle(DEFAULT, TEXT_SIZE, (int)MOKU_BODY);
    GuiSetStyle(DEFAULT, TEXT_SPACING, 0);
    GuiSetStyle(DEFAULT, BACKGROUND_COLOR, ColorToInt(MOKU_INSET));
    for (int i = 0; i < 3; i++) { // normal, under the mouse, and pressed
        GuiSetStyle(DEFAULT, BORDER_COLOR_NORMAL + 3 * i, ColorToInt(i == 0 ? MOKU_EDGE : MOKU_ACCENT));
        GuiSetStyle(DEFAULT, BASE_COLOR_NORMAL + 3 * i, ColorToInt(i == 0 ? MOKU_BUTTON : MOKU_EDGE));
        GuiSetStyle(DEFAULT, TEXT_COLOR_NORMAL + 3 * i, ColorToInt(MOKU_TEXT));
        GuiSetStyle(CHECKBOX, TEXT_COLOR_NORMAL + 3 * i, ColorToInt(MOKU_ACCENT)); // the mark in it
        GuiSetStyle(TOGGLE, BORDER_COLOR_NORMAL + 3 * i, ColorToInt(MOKU_EDGE));
        GuiSetStyle(SLIDER, BORDER_COLOR_NORMAL + 3 * i, ColorToInt(i == 0 ? MOKU_EDGE : MOKU_ACCENT)); // the handle of a scroll bar
    }
    GuiSetStyle(DEFAULT, BORDER_COLOR_DISABLED, ColorToInt(MOKU_EDGE));
    GuiSetStyle(DEFAULT, BASE_COLOR_DISABLED, ColorToInt(MOKU_CARD));
    GuiSetStyle(DEFAULT, TEXT_COLOR_DISABLED, ColorToInt(MOKU_FAINT));
    GuiSetStyle(TOGGLE, BASE_COLOR_NORMAL, ColorToInt(MOKU_CARD)); // darker when it is not chosen
    GuiSetStyle(TOGGLE, TEXT_COLOR_NORMAL, ColorToInt(MOKU_MUTED));
    GuiSetStyle(LISTVIEW, SCROLLBAR_WIDTH, 10);
    GuiSetStyle(SLIDER, BASE_COLOR_NORMAL, ColorToInt(MOKU_INSET));
    GuiSetStyle(SLIDER, BASE_COLOR_PRESSED, ColorToInt(MOKU_ACCENT)); // the handle of a slider, which raygui calls pressed
}

void moku_ui_update(void) {
    if (moku_font_update()) {
        GuiSetFont(moku_font());
        memset(widths, 0, sizeof(widths));
    }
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
    if (c == '\n') {
        return 0.0f;
    }
    if (c < 0 || c >= 0x10000) {
        c = '?';
    }
    if (widths[c] == 0.0f) {
        int size;
        moku_font_need(CodepointToUTF8(c, &size));
        Font font = moku_font();
        widths[c] = (float)GetGlyphInfo(font, c).advanceX * MOKU_BODY / (float)font.baseSize;
    }

    return widths[c];
}

static void draw_text(Font font, const char* text, float x, float y, float max, float size, Color color) {
    char cut[300];
    moku_font_need(text);
    if (MeasureTextEx(font, text, size, 0.0f).x > max) {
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
    DrawTextEx(font, text, (Vector2){ x, y }, size, 0.0f, color);
}

void moku_ui_text(const char* text, float x, float y, float max, float size, Color color) {
    draw_text(moku_font(), text, x, y, max, size, color);
}

void moku_ui_title(const char* text, float x, float y, float max, float size, Color color) {
    bool plain = true; // the bold font only has the characters that are there from the start
    for (int i = 0; text[i] != '\0' && plain;) {
        int c;
        i = moku_edit_next(text, i, &c);
        plain = c < 0x500;
    }
    draw_text(plain ? moku_font_bold() : moku_font(), text, x, y, max, size, color);
}

void moku_ui_text_right(const char* text, float x, float y, float size, Color color) {
    x -= MeasureTextEx(moku_font(), text, size, 0.0f).x;
    DrawTextEx(moku_font(), text, (Vector2){ x, y }, size, 0.0f, color);
}

void moku_ui_stone(Vector2 center, float radius, int color) {
    if (color == MOKU_BLACK) DrawCircleV(center, radius + 1.0f, (Color){ 98, 106, 118, 255 });
    moku_art_stone(center, radius, color, 1.0f);
}

const char* moku_ui_point(const moku_board* b, int p) {
    if (p == MOKU_NO_POINT) {
        return "pass";
    }
    return TextFormat("%c%d", moku_grid_col_letter(p % b->stride - 1), b->n + 1 - p / b->stride);
}

void moku_ui_card(Rectangle r) {
    float roundness = 18.0f / fminf(r.width, r.height);
    DrawRectangleRounded(r, roundness, 8, MOKU_CARD);
    DrawRectangleRoundedLinesEx((Rectangle){ r.x + 1.0f, r.y + 1.0f, r.width - 2.0f, r.height - 2.0f }, roundness, 8, 1.0f, MOKU_LINE);
}

float moku_ui_follow(float scroll, float at, float view, float margin) {
    return fmaxf(fminf(scroll, view - margin - at), margin - at);
}
