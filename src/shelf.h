// the puzzles tab: the sets, and the controls for the puzzle on the board
#ifndef MOKU_SHELF_H
#define MOKU_SHELF_H

#include <raylib.h>
#include <stdbool.h>

#include "books.h"
#include "edit.h"
#include "puzzle.h"
#include "study.h"

// start with { 0 }
typedef struct moku_shelf {
    moku_books books;
    moku_study study;
    int* solved;        // how many of each set
    moku_pick* picks;   // what is practiced
    int n_picks;        // 0 when not practicing
    int n_tried;        // of those
    int n_right;        // on the first try
    moku_puzzle puzzle; // the one on the board, whose start is NULL when there is none
    size_t at;          // which one of the open set it is, or of the practice
    bool playing;       // whether a set is open, even when this puzzle can't be read
    bool tried;         // whether the first try at it was counted
    bool turn;          // whether to turn the board of each
    int asked;          // the set to reset or remove, counted from 1, or 0; the button for it was clicked once
    bool removing;      // which of the two it is
    bool add;           // set when the button for adding a set is clicked
    moku_edit text;     // the comment on screen, to break it into lines
    Vector2 scroll;
    float text_scroll;
} moku_shelf;

// finds the sets and what was solved again
void moku_shelf_find(moku_shelf* s, const char* settings);

// counts the first try at the puzzle once it is over; call once per frame
void moku_shelf_update(moku_shelf* s, const moku_study_options* o);

// forgets all progress
void moku_shelf_reset(moku_shelf* s);

// how many puzzles there are to go through
size_t moku_shelf_count(const moku_shelf* s);

// opens one of them
void moku_shelf_go(moku_shelf* s, size_t i);

// closes the open set, or ends the practice
void moku_shelf_close(moku_shelf* s);

// frees everything
void moku_shelf_free(moku_shelf* s);

// draws what goes above the tabs while a set is open
void moku_shelf_draw_title(const moku_shelf* s, Rectangle r);

// draws the tab in r and does what is clicked there; changes o right away
void moku_shelf_draw(moku_shelf* s, Rectangle r, Vector2 mouse, moku_study_options* o);

#endif
