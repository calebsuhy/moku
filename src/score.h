// counts the points of a finished game, or estimates them before that
#ifndef MOKU_SCORE_H
#define MOKU_SCORE_H

#include <stdbool.h>

#include "analysis.h"
#include "board.h"
#include "tree.h"

// a count of the position on screen; start with { 0 }
typedef struct moku_score {
    const moku_node* node;       // the position, or NULL when nothing is being counted
    int version;                 // of the tree when it started
    bool final;                  // whether only enclosed areas count, instead of katago's guess for the others too
    bool chosen;                 // whether the player has corrected it, so katago no longer changes it
    bool dead[MOKU_BOARD_CELLS];   // stones that are
    bool nobody[MOKU_BOARD_CELLS]; // points that don't count, whoever is around them
    int likely[MOKU_BOARD_CELLS]; // who katago would give each point to, or MOKU_EMPTY without katago

    // the count, indexed by MOKU_BLACK and MOKU_WHITE
    int owner[MOKU_BOARD_CELLS]; // whose territory a point is, or MOKU_EMPTY
    int territory[3];
    int stones[3];               // living ones
    int captures[3];             // taken during the game, and dead ones of the opponent
    double bonus;                // komi, and what white gets for handicap stones
    double lead;                 // points black is ahead by
} moku_score;

// the result that the game has on record when it is in points, such as W+3.5 or Draw, or NULL; good until the next call
const char* moku_score_recorded(const moku_tree* t);

// starts counting the position on screen; the count is final when both players have passed, or at the end of a line in a
// game with a result in points, since many files leave the passes out
void moku_score_start(moku_score* s, const moku_tree* t);

// counts again, with what katago thinks by now unless the player has corrected it, and stops when the position on screen
// is another one; call once per frame
void moku_score_update(moku_score* s, const moku_tree* t);

// the position with the dead stones taken away
moku_board moku_score_live(const moku_score* s);

// switches the group at p between dead and alive, or the area around p, dead stones and all, between someone's and nobody's
void moku_score_switch(moku_score* s, int p);

// the result as game files have it, such as B+3.5, or 0 for a draw; good until the next call
const char* moku_score_result(const moku_score* s);

#endif
