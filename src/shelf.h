// the puzzles tab: the sets, and the controls for the puzzle on the board
#ifndef MOKU_SHELF_H
#define MOKU_SHELF_H

#include <raylib.h>
#include <stdbool.h>

#include "books.h"
#include "edit.h"
#include "puzzle.h"

// start with { 0 }
typedef struct moku_shelf {
    moku_books books;
    moku_puzzle puzzle; // the one on the board, whose start is NULL when there is none
    size_t at;          // which one of the open set it is
    bool playing;       // whether a set is open, even when this puzzle can't be read
    bool add;           // set when the button for adding a set is clicked
    moku_edit text;     // the comment on screen, to break it into lines
    Vector2 scroll;
    float text_scroll;
} moku_shelf;

// opens a puzzle of the open set
void moku_shelf_go(moku_shelf* s, size_t i);

// closes the open set
void moku_shelf_close(moku_shelf* s);

// draws what goes above the tabs while a set is open
void moku_shelf_draw_title(const moku_shelf* s, Rectangle r);

// draws the tab in r and does what is clicked there
void moku_shelf_draw(moku_shelf* s, Rectangle r, Vector2 mouse);

#endif
