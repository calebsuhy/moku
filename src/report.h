// the review tab: how to review, a graph of the game, and its biggest mistakes
#ifndef MOKU_REPORT_H
#define MOKU_REPORT_H

#include <raylib.h>
#include <stdbool.h>

#include "books.h"
#include "review.h"
#include "tree.h"
#include "ui.h"

// start with { 0 }
typedef struct moku_report {
    // set these before drawing
    bool ready;       // whether katago is running
    bool paused;      // whether the analysis is turned off
    double speed;     // positions katago looks at in a second, or 0

    const moku_books* books; // the puzzles there are
    bool making;      // whether puzzles are being made from the mistakes
    const char* note; // how far that is, or how it went, or ""

    bool add;         // set when a button that starts or stops that is clicked
    moku_node* one;   // the only mistake to do it for, or NULL
    bool start;       // set when the button that starts the review is clicked
    moku_typing typing; // box 1 is for the visits, and 2 for the number of mistakes
    int player;       // whose mistakes to show, or MOKU_EMPTY for both
    Vector2 scroll;
    bool whole;       // whether the graph shrinks to show the whole game
    Vector2 graph_scroll;
    const moku_node* followed; // the move the graph last scrolled to
} moku_report;

// draws the tab in area, and changes o right away; clicks in it can stop r and move the cursor of t; mouse is off the
// screen when it isn't for this
void moku_report_draw(moku_report* p, Rectangle area, Vector2 mouse, moku_tree* t, moku_review* r, moku_review_options* o);

#endif
