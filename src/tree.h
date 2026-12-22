// --- game tree ---
#ifndef MOKU_TREE_H
#define MOKU_TREE_H

#include <stdbool.h>

#include "arena.h"
#include "board.h"

typedef struct moku_node moku_node;

// one move and the position after it; the root holds the starting position and no move
struct moku_node {
    moku_node* parent;       // the move before, or NULL for the root
    moku_node* first_child;  // the main continuation, or NULL at the end of a line
    moku_node* next_sibling; // the next alternative to this move, or NULL for the last one
    int color;               // who moved: MOKU_BLACK or MOKU_WHITE, or MOKU_EMPTY for the root
    int point;               // cell played, or MOKU_NO_POINT for a pass and for the root
    moku_board board;        // the position after the move
};

// a game with all its variations, and the node on screen
typedef struct moku_tree {
    moku_arena arena;  // owns every node
    moku_node* root;
    moku_node* cursor; // the current node; never NULL after moku_tree_init succeeds
} moku_tree;

// new tree holding only an empty n x n board, with the cursor on it; t must be uninitialized, or freed with
// moku_tree_free; returns false when out of memory
bool moku_tree_init(moku_tree* t, int n);

// frees every node and leaves t empty
void moku_tree_free(moku_tree* t);

// plays color at p after the cursor and moves the cursor there; a move that is already a child of the cursor is
// reused, a new one becomes the last child; returns false and changes nothing when the board refuses the move, it
// repeats a position between the root and the cursor (superko), or memory runs out
bool moku_tree_play(moku_tree* t, int color, int p);

// whether moku_tree_play would accept the move, without changing t
bool moku_tree_can_play(const moku_tree* t, int color, int p);

// the side to move passes: like moku_tree_play with a pass, which is never refused; returns false only when out of memory
bool moku_tree_pass(moku_tree* t);

// each moves the cursor one step and returns true, or returns false and leaves it when there is nothing that way
bool moku_tree_back(moku_tree* t);    // to the parent
bool moku_tree_forward(moku_tree* t); // to the first child
bool moku_tree_prev(moku_tree* t);    // to the previous sibling
bool moku_tree_next(moku_tree* t);    // to the next sibling

// moves the cursor to the root
void moku_tree_start(moku_tree* t);

// moves the cursor to the end of its line, following first children
void moku_tree_end(moku_tree* t);

// moves from the root to the cursor, passes included; 0 at the root
int moku_tree_depth(const moku_tree* t);

// passes in a row that end at the cursor; 0 when the last move was a stone
int moku_tree_passes(const moku_tree* t);

#endif
