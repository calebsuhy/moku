// colors, text, and input shared by everything around the board
#ifndef MOKU_UI_H
#define MOKU_UI_H

#include <raylib.h>
#include <stdbool.h>

#include "board.h"

// font sizes in pixels
#define MOKU_BODY 14.0f
#define MOKU_SMALL 12.5f

#define MOKU_BACKGROUND (Color){ 20, 22, 25, 255 }
#define MOKU_CARD (Color){ 29, 32, 36, 255 }
#define MOKU_INSET (Color){ 22, 24, 27, 255 }
#define MOKU_LINE (Color){ 42, 46, 52, 255 } // around a card
#define MOKU_BUTTON (Color){ 38, 42, 48, 255 }
#define MOKU_EDGE (Color){ 58, 64, 72, 255 }
#define MOKU_FAINT (Color){ 98, 105, 115, 255 }
#define MOKU_TEXT (Color){ 232, 230, 225, 255 }
#define MOKU_MUTED (Color){ 154, 161, 171, 255 }
#define MOKU_ACCENT (Color){ 233, 180, 76, 255 }

// gives raygui moku's font and colors; call once after moku_font_init
void moku_ui_init(void);

// makes characters that were missing in the last frame available; call once per frame before drawing
void moku_ui_update(void);

// makes raygui ignore the mouse and keys, for the controls behind a window
void moku_ui_lock(bool locked);

// whether ctrl, or cmd on a mac, is held
bool moku_ui_command_held(void);

// true on the press of a key, and again on each repeat while it is held
bool moku_ui_key(int key);

// width of a character at the body size
float moku_ui_char_width(int c);

// draws text with its top left at x, y, cut off with dots when it is wider than max
void moku_ui_text(const char* text, float x, float y, float max, float size, Color color);

// the same in bold
void moku_ui_title(const char* text, float x, float y, float max, float size, Color color);

// draws text that ends at x
void moku_ui_text_right(const char* text, float x, float y, float size, Color color);

// name of a point such as Q16, or pass
const char* moku_ui_point(const moku_board* b, int p);

// draws a stone that can be seen on a dark background
void moku_ui_stone(Vector2 center, float radius, int color);

// draws a rounded background for a group of things
void moku_ui_card(Rectangle r);

// the scroll closest to the old one that keeps the point at at least margin away from both ends of the view
float moku_ui_follow(float scroll, float at, float view, float margin);

#endif
