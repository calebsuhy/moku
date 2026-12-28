// the play tab: starting a game against katago, and what can be done during one
#ifndef MOKU_MATCH_H
#define MOKU_MATCH_H

#include <raylib.h>
#include <stdbool.h>

#include "play.h"
#include "tree.h"

// what was clicked
typedef enum moku_match_action {
    MOKU_MATCH_NOTHING,
    MOKU_MATCH_NEW,       // start a new game
    MOKU_MATCH_HERE,      // start from the position on screen
    MOKU_MATCH_PASS,
    MOKU_MATCH_TAKE_BACK,
    MOKU_MATCH_RESIGN,
    MOKU_MATCH_RETURN,    // go to the end of the game
    MOKU_MATCH_WHY,
    MOKU_MATCH_BETTER,
    MOKU_MATCH_KEEP,
    MOKU_MATCH_REVIEW
} moku_match_action;

// start with { 0 }
typedef struct moku_match {
    // set these before drawing
    const char* katago; // why there can't be a game, or NULL when katago is running
    bool human;         // whether it has the network that plays like people

    const moku_node* resigning; // where the button was clicked once, so the next click there means it
} moku_match;

// draws the tab in area; changes o and what p shows right away, and returns the rest
moku_match_action moku_match_draw(moku_match* m, Rectangle area, moku_play* p, moku_play_options* o, const moku_tree* t);

#endif
