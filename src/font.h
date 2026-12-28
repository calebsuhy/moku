// the fonts, which grow when a game has chinese, japanese, or korean characters
#ifndef MOKU_FONT_H
#define MOKU_FONT_H

#include <raylib.h>
#include <stdbool.h>

#include "tree.h"

// loads the fonts; call after the window opens, and the other one before it closes
void moku_font_init(void);
void moku_font_shutdown(void);

Font moku_font(void);
Font moku_font_bold(void); // without the characters that were added

// makes sure the characters of text are there from the next update on
void moku_font_need(const char* text);

// the same for everything written in t, so nothing is missing while stepping through it
void moku_font_need_all(const moku_tree* t);

// adds the characters that are needed; returns whether the fonts changed; call once per frame before drawing
bool moku_font_update(void);

#endif
