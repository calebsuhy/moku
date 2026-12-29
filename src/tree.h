// game tree
#ifndef MOKU_TREE_H
#define MOKU_TREE_H

#include <stdbool.h>

#include "arena.h"
#include "board.h"

typedef struct moku_node moku_node;
typedef struct moku_prop moku_prop;
typedef struct moku_value moku_value;
typedef struct moku_analysis moku_analysis; // defined in analysis.h
typedef struct moku_change moku_change;     // defined in tree.c

// one bracketed value of a property
struct moku_value {
    moku_value* next;
    const char* text; // exactly as in the file, without the brackets
};

// a property read from a file, such as C (a comment) or PB (black's name)
struct moku_prop {
    moku_prop* next;
    const char* id;
    moku_value* values; // at least one
};

// one step of a game and the position after it; the root holds the starting position
struct moku_node {
    moku_node* parent;       // the move before, or NULL for the root
    moku_node* first_child;  // the main continuation, or NULL at the end of a line
    moku_node* last_child;   // where the next variation is added
    moku_node* next_sibling; // the next alternative to this move, or NULL for the last one
    int color;               // who moved: MOKU_BLACK or MOKU_WHITE, or MOKU_EMPTY for a node without a move
    int point;               // cell played, or MOKU_NO_POINT for a pass and for a node without a move
    moku_board board;        // the position after the move
    moku_prop* props;        // everything else the file said about this node, or NULL
    moku_analysis* analysis; // what katago thinks of the position, or NULL
    bool refused;            // whether katago said it can't analyze it
};

// a game with all its variations, and the node on screen
typedef struct moku_tree {
    moku_arena arena;  // owns every node
    moku_node* root;
    moku_node* cursor; // the current node; never NULL after moku_tree_init succeeds
    int n_nodes;
    bool changed;      // set when a move or a property changes, and cleared by whoever saves the tree
    int version;       // goes up when nodes are added, removed, or moved, or a position changes

    // what can be undone, from the first change to the last, and after n_done what can be done again
    moku_change* changes;
    int n_changes;
    int n_done;
    int max_changes;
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

// a property to change, for moku_tree_change; no values removes it
typedef struct moku_new_prop {
    const char* id; // must stay valid as long as the tree does
    moku_value* values;
} moku_new_prop;

// each of these changes the tree in a way that moku_tree_undo takes back, as moku_tree_play and moku_tree_pass do, and
// returns false and changes nothing when there is nothing to do or no memory

// changes the cursor's position to after, unless that is NULL, and n of its properties, at most 8; with add, it does so
// in a new node after the cursor and moves there
bool moku_tree_change(moku_tree* t, bool add, const moku_board* after, const moku_new_prop* props, int n);

// removes the cursor and everything after it, and moves the cursor to its parent; the root can't be removed
bool moku_tree_delete(moku_tree* t);

// moves the variation the cursor is in one place earlier when step is -1, or later when it is 1
bool moku_tree_reorder(moku_tree* t, int step);

// makes the line to the cursor the main line
bool moku_tree_promote(moku_tree* t);

// takes back the last change, or makes it again, and moves the cursor to where it was; false when there is none
bool moku_tree_undo(moku_tree* t);
bool moku_tree_redo(moku_tree* t);

// drops what katago thinks of every position, for when the rules or komi change
void moku_tree_forget_analysis(moku_tree* t);

// adds a last child under the cursor and moves the cursor to it, without checking any rules, and without a way to
// undo it; color is MOKU_EMPTY and point is MOKU_NO_POINT for a node without a move; returns false and changes nothing when out of memory
bool moku_tree_append(moku_tree* t, int color, int point, const moku_board* after);

// the node after this one when going through everything under top, starting with top itself; NULL at the end
moku_node* moku_tree_walk(const moku_node* node, const moku_node* top);

// the same, but past everything after node
moku_node* moku_tree_skip(const moku_node* node, const moku_node* top);

// whether node is still in the tree under its parent, and wasn't deleted or undone; not for the root
bool moku_tree_linked(const moku_node* node);

// the property of node with this id, or NULL
moku_prop* moku_tree_prop(const moku_node* node, const char* id);

// moves from the root to the cursor, passes included; nodes without a move do not count
int moku_tree_depth(const moku_tree* t);

// passes in a row that end at the cursor; 0 when the last move was a stone
int moku_tree_passes(const moku_tree* t);

#endif
