// goes over a whole game with katago and finds the moves that lost the most points
#ifndef MOKU_REVIEW_H
#define MOKU_REVIEW_H

#include <stdbool.h>

#include "analysis.h"
#include "tree.h"

#define MOKU_REVIEW_CHECK 1000 // visits that make a number exact enough to show without a ~
#define MOKU_MISTAKES_MAX 50

// how to do it
typedef struct moku_review_options {
    int visits;   // for each position
    int mistakes; // how many to show, at most MOKU_MISTAKES_MAX
    bool check;   // whether to look at that many of each player's again, with MOKU_REVIEW_CHECK visits
    bool taken;   // whether to include moves that were taken back after moku stopped the player
    int least;    // points a mistake has to lose for a puzzle, when all of them are added at once
    int most;     // puzzles from one game then
} moku_review_options;

// start with { 0 }
typedef struct moku_review {
    bool running;
    moku_node** line;           // the positions of the game it is about, from the root to the last one
    int n_line;
    int n_all;                  // with the moves after them that are marked as bad and next to the line, not on it
    int max_line;
    moku_node* through;         // the position that decides which variation that is
    const moku_node* last;      // where the line ends once a review was started, so moves tried after it aren't on it
    int version;                // of the tree when the line was found
    int checks;                 // positions looked at again since it started
    const moku_node* checking;  // the last of them
} moku_review;

// how far a review is
typedef struct moku_progress {
    int done;     // positions, or mistakes in the second step
    int total;
    bool checking; // whether it is in the second step
    double visits; // about how many are left
} moku_progress;

// finds the line again when the tree has changed; call once per frame before the others; false when out of memory
bool moku_review_update(moku_review* r, const moku_tree* t);

// forgets the game and frees the line; call before its tree is freed
void moku_review_reset(moku_review* r);

// picks up a review that was saved with the game; call after a reset, when a game was opened
void moku_review_restore(moku_review* r, const moku_tree* t);

// starts or continues, with the variation on screen when that is another one
void moku_review_start(moku_review* r, const moku_tree* t);

// the position katago should think about now, and for how many visits, or NULL when there is none; the one on screen
// goes first, and after the last one running ends and the tree has changes to save
moku_node* moku_review_next(moku_review* r, moku_tree* t, const moku_review_options* o, int* visits);

moku_progress moku_review_progress(const moku_review* r, const moku_review_options* o);

// where node is in the line, or -1
int moku_review_find(const moku_review* r, const moku_node* node);

// whether katago still has to look at node to get to this many visits
bool moku_review_lacks(const moku_node* node, int visits);

// whether katago has looked at the move to node for long enough
bool moku_review_exact(const moku_node* node);

// fills out with the biggest mistakes of color, or of both players for MOKU_EMPTY, the worst first; returns how many there
// are, at most o->mistakes; a mistake loses a point or more
int moku_review_mistakes(const moku_review* r, const moku_review_options* o, int color, moku_node* out[]);

// points color lost to mistakes that were played
float moku_review_total(const moku_review* r, int color);

#endif
