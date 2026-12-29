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
    GuiSetStyle(DEFAULT, BACKGROUND_COLOR, ColorToInt(MOKU_CARD)); // behind what scrolls
    GuiSetStyle(DEFAULT, BORDER_WIDTH, 0);
    for (int i = 0; i < 3; i++) { // normal, under the mouse, and pressed
        GuiSetStyle(DEFAULT, BASE_COLOR_NORMAL + 3 * i, ColorToInt(i == 0 ? MOKU_BUTTON : MOKU_EDGE));
        GuiSetStyle(DEFAULT, TEXT_COLOR_NORMAL + 3 * i, ColorToInt(MOKU_TEXT));
        GuiSetStyle(TOGGLE, BASE_COLOR_NORMAL + 3 * i, 0); // moku_ui_strip shows the chosen one
        GuiSetStyle(LISTVIEW, TEXT_COLOR_NORMAL + 3 * i, 0); // the corner between two scroll bars
        GuiSetStyle(SLIDER, BORDER_COLOR_NORMAL + 3 * i, ColorToInt(i == 0 ? MOKU_EDGE : MOKU_MUTED)); // the handle of a scroll bar
        for (int box = TEXTBOX; box <= VALUEBOX; box += VALUEBOX - TEXTBOX) { // only what is being typed in has an outline
            GuiSetStyle(box, BORDER_WIDTH, 1);
            GuiSetStyle(box, BASE_COLOR_NORMAL + 3 * i, ColorToInt(MOKU_INSET));
            GuiSetStyle(box, BORDER_COLOR_NORMAL + 3 * i, ColorToInt(i == 0 ? MOKU_INSET : i == 1 ? MOKU_EDGE : MOKU_ACCENT));
        }
    }
    GuiSetStyle(DEFAULT, BORDER_COLOR_DISABLED, ColorToInt(MOKU_CARD)); // and behind a scroll bar
    GuiSetStyle(DEFAULT, BASE_COLOR_DISABLED, ColorToInt(MOKU_LINE));
    GuiSetStyle(DEFAULT, TEXT_COLOR_DISABLED, ColorToInt(MOKU_FAINT));
    GuiSetStyle(TOGGLE, GROUP_PADDING, 0);
    GuiSetStyle(TOGGLE, TEXT_COLOR_NORMAL, ColorToInt(MOKU_MUTED));
    GuiSetStyle(LISTVIEW, SCROLLBAR_WIDTH, 8);
    GuiSetStyle(SCROLLBAR, SCROLL_SLIDER_PADDING, 2);
    GuiSetStyle(SLIDER, BASE_COLOR_NORMAL, ColorToInt(MOKU_INSET));
    GuiSetStyle(SLIDER, BASE_COLOR_PRESSED, ColorToInt(MOKU_TEXT)); // the handle of a slider, which raygui calls pressed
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

static float width_of_each(float width, const char* names) {
    int n = 1;
    for (const char* c = names; *c != '\0'; c++) n += *c == ';';

    return width / (float)n;
}

void moku_ui_tabs(Rectangle r, const char* names, int* chosen) {
    float width = width_of_each(r.width, names);
    GuiToggleGroup((Rectangle){ r.x, r.y, width, r.height - 3.0f }, names, chosen);
    DrawRectangleRec((Rectangle){ r.x, r.y + r.height - 1.0f, r.width, 1.0f }, MOKU_LINE);
    DrawRectangleRounded((Rectangle){ r.x + width * (float)*chosen + 10.0f, r.y + r.height - 2.5f, width - 20.0f, 2.5f }, 1.0f, 4, MOKU_ACCENT);
}

void moku_ui_strip(Rectangle r, float from, float width) {
    DrawRectangleRounded(r, 14.0f / r.height, 6, MOKU_INSET);
    if (width > 0.0f) DrawRectangleRounded((Rectangle){ from, r.y + 2.0f, width, r.height - 4.0f }, 10.0f / (r.height - 4.0f), 6, MOKU_EDGE);
}

void moku_ui_choice(Rectangle r, const char* names, int* chosen) {
    float width = width_of_each(r.width - 4.0f, names);
    moku_ui_strip(r, r.x + 2.0f + width * (float)*chosen, (*chosen >= 0) ? width : 0.0f);
    GuiToggleGroup((Rectangle){ r.x + 2.0f, r.y + 2.0f, width, r.height - 4.0f }, names, chosen);
}

void moku_ui_tick(float x, float y, Color color) {
    Vector2 tick[] = { { x + 4.2f, y + 8.4f }, { x + 7.0f, y + 11.2f }, { x + 11.9f, y + 5.2f } };
    DrawLineEx(tick[0], tick[1], 2.0f, color);
    DrawLineEx(tick[1], tick[2], 2.0f, color);
    for (int i = 0; i < 3; i++) DrawCircleV(tick[i], 1.0f, color);
}

void moku_ui_check(float x, float y, const char* label, bool* value) {
    Rectangle box = { x, y, 16.0f, 16.0f };
    GuiCheckBox(box, label, value);
    bool off = GuiGetState() == STATE_DISABLED;
    DrawRectangleRounded(box, 0.5f, 6, *value ? (off ? MOKU_FAINT : MOKU_ACCENT) : MOKU_INSET);
    if (!*value) {
        DrawRectangleRoundedLinesEx((Rectangle){ x + 1.0f, y + 1.0f, 14.0f, 14.0f }, 0.5f, 6, 1.0f, off ? MOKU_LINE : MOKU_FAINT);
        return;
    }
    moku_ui_tick(x, y, MOKU_ON_ACCENT);
}

bool moku_ui_button(Rectangle r, const char* text, bool main) {
    static Rectangle hovered;
    static float warmth; // from 0 to 1 in the first tenth of a second under the mouse
    bool same = hovered.x == r.x && hovered.y == r.y;
    bool inside = CheckCollisionPointRec(GetMousePosition(), r);
    if (inside) warmth = same ? fminf(warmth + GetFrameTime() / 0.1f, 1.0f) : 0.0f;
    if (inside) hovered = r;
    else if (same) hovered = (Rectangle){ 0 };

    Color color = main ? MOKU_ACCENT : MOKU_BUTTON;
    Color warm = main ? WHITE : MOKU_EDGE;
    GuiSetStyle(BUTTON, BASE_COLOR_NORMAL, ColorToInt(color));
    GuiSetStyle(BUTTON, BASE_COLOR_FOCUSED, ColorToInt(ColorLerp(color, warm, warmth)));
    GuiSetStyle(BUTTON, BASE_COLOR_PRESSED, ColorToInt(warm));
    for (int i = 0; i < 3; i++) GuiSetStyle(BUTTON, TEXT_COLOR_NORMAL + 3 * i, ColorToInt(main ? MOKU_ON_ACCENT : MOKU_TEXT));

    return GuiButton(r, text);
}

int moku_ui_steps(Rectangle r, const char* less, const char* text, const char* more) {
    moku_ui_strip(r, 0.0f, 0.0f);
    float width = MeasureTextEx(moku_font(), text, MOKU_BODY, 0.0f).x;
    moku_ui_text(text, r.x + (r.width - width) / 2.0f, r.y + (r.height - MOKU_BODY) / 2.0f, r.width, MOKU_BODY, MOKU_TEXT);
    float size = r.height - 4.0f;
    bool down = moku_ui_button((Rectangle){ r.x + 2.0f, r.y + 2.0f, size, size }, less, false);
    bool up = moku_ui_button((Rectangle){ r.x + r.width - 2.0f - size, r.y + 2.0f, size, size }, more, false);

    return (int)up - (int)down;
}

void moku_ui_number(moku_typing* t, Rectangle r, int i, int max, int* value) {
    int shown = (t->box == i) ? t->number : *value;
    bool clicked = GuiValueBox(r, NULL, &shown, 0, max, t->box == i);
    if (t->box == i) {
        t->number = shown;
        if (clicked || IsKeyPressed(KEY_ESCAPE)) {
            *value = (shown < 1) ? 1 : (shown > max) ? max : shown;
            t->box = 0;
        }
    }
    else if (clicked && t->box == 0) {
        *t = (moku_typing){ i, *value };
    }
}

Rectangle moku_ui_scroll(Rectangle r, Rectangle content, Vector2* scroll) {
    GuiSetStyle(BUTTON, BASE_COLOR_NORMAL, 0); // which raygui draws behind the handle too
    Rectangle view;
    GuiScrollPanel(r, NULL, content, scroll, &view);

    return view;
}

void moku_ui_card(Rectangle r) {
    DrawRectangleRounded(r, 20.0f / fminf(r.width, r.height), 8, MOKU_CARD);
}

float moku_ui_follow(float scroll, float at, float view, float margin) {
    return fmaxf(fminf(scroll, view - margin - at), margin - at);
}
