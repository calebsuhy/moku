// the review tab: how to review, a graph of the game, and its biggest mistakes
#ifndef MOKU_REPORT_H
#define MOKU_REPORT_H

#include <raylib.h>
#include <stdbool.h>

#include "review.h"
#include "tree.h"

// start with { 0 }
typedef struct moku_report {
    // set these before drawing
    bool ready;       // whether katago is running
    bool paused;      // whether the analysis is turned off
    double speed;     // positions katago looks at in a second, or 0

    bool start;       // set when the button that starts the review is clicked
    int typing;       // the box that keys go to: 1 for the visits, 2 for the number of mistakes, or 0
    int typed;        // what is in it so far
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
