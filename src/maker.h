// makes puzzles out of the mistakes in a review, after katago looked closely at every move that may be right
#ifndef MOKU_MAKER_H
#define MOKU_MAKER_H

#include <stdbool.h>

#include "books.h"
#include "review.h"
#include "study.h"
#include "tree.h"

#define MOKU_MISTAKES "My mistakes" // the set they go in

// a mistake to make one from
typedef struct moku_source {
    moku_node* before; // the position before it, whose first child is the mistake; the moves that may be better come after
    bool ready;        // whether they were added, which waits until katago has double-checked the first two
    int number;        // of the move in the game
    int last;          // where the move before it was played, or MOKU_NO_POINT
} moku_source;

// start with { 0 }
typedef struct moku_maker {
    bool running;
    moku_tree tree;  // of its own, since these moves aren't part of the game
    moku_source sources[MOKU_MISTAKES_MAX];
    int n;
    int at;          // the one katago is looking at
    char game[256];  // what to call the game
    int answers[MOKU_MISTAKES_MAX]; // the best moves so far, below 0 for white, as players often miss one again and again
    int n_answers;
    int known;       // how many were left out because there is a puzzle already, or one was taken out
    int unclear;     // because too many moves are right, or it wasn't that much of a mistake
    int repeated;    // because the same move is best in another one
    char message[128]; // how it went
} moku_maker;

// whether a mistake lost enough points for a puzzle
bool moku_maker_takes(const moku_node* mistake);

// starts with these mistakes in t; b and s say which puzzles there are already
void moku_maker_start(moku_maker* m, moku_node* const* mistakes, int n, const moku_tree* t, const moku_books* b, const moku_study* s);

// the position katago should look at next, for MOKU_REVIEW_CHECK visits, or NULL when it has seen all of them
moku_node* moku_maker_next(moku_maker* m);

// ends it and adds the puzzles to their set; returns whether there were any
bool moku_maker_finish(moku_maker* m, moku_books* b);

// ends it without that; message can be ""; katago must have stopped thinking about its positions before either of these
void moku_maker_stop(moku_maker* m, const char* message);

#endif
