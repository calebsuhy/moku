// colors, text, and input shared by everything around the board
#ifndef MOKU_UI_H
#define MOKU_UI_H

#include <raylib.h>
#include <stdbool.h>

#include "board.h"

// font sizes in pixels
#define MOKU_BODY 14.0f
#define MOKU_SMALL 12.0f
#define MOKU_LARGE 21.0f

#define MOKU_BACKGROUND (Color){ 17, 17, 18, 255 }
#define MOKU_CARD (Color){ 28, 28, 30, 255 }
#define MOKU_INSET (Color){ 20, 20, 21, 255 }
#define MOKU_LINE (Color){ 45, 45, 48, 255 } // between things in a card
#define MOKU_BUTTON (Color){ 50, 50, 54, 255 }
#define MOKU_EDGE (Color){ 68, 68, 73, 255 }
#define MOKU_FAINT (Color){ 106, 106, 112, 255 }
#define MOKU_TEXT (Color){ 238, 238, 240, 255 }
#define MOKU_MUTED (Color){ 160, 160, 166, 255 }
#define MOKU_ACCENT (Color){ 240, 235, 224, 255 } // what is chosen, and where you are; other colors are for what katago says
#define MOKU_ON_ACCENT (Color){ 20, 20, 21, 255 } // text and marks on it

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

// tabs with a line under the open one; names are separated by ;
void moku_ui_tabs(Rectangle r, const char* names, int* chosen);

// a dark strip, with a lighter part from there when it has a width
void moku_ui_strip(Rectangle r, float from, float width);

// a strip to choose one of a few things from
void moku_ui_choice(Rectangle r, const char* names, int* chosen);

// a tick in a square of 16 pixels at x, y
void moku_ui_tick(float x, float y, Color color);

// a box with a tick
void moku_ui_check(float x, float y, const char* label, bool* value);

// a button; main is for the most important one of a card
bool moku_ui_button(Rectangle r, const char* text, bool main);

// text between two small buttons, for stepping through values; returns -1 or 1 when one was clicked
int moku_ui_steps(Rectangle r, const char* less, const char* text, const char* more);

// where numbers are typed; start with { 0 }
typedef struct moku_typing {
    int box;    // the one that keys go to, or 0
    int number; // as typed so far
} moku_typing;

// box number i, for a number from 1 to max; value changes when typing is done
void moku_ui_number(moku_typing* t, Rectangle r, int i, int max, int* value);

// a view of content that is larger than r, with thin scroll bars; content goes in the view that comes back
Rectangle moku_ui_scroll(Rectangle r, Rectangle content, Vector2* scroll);

// draws a rounded background for a group of things
void moku_ui_card(Rectangle r);

// the scroll closest to the old one that keeps the point at at least margin away from both ends of the view
float moku_ui_follow(float scroll, float at, float view, float margin);

#endif
