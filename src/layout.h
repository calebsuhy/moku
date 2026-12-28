// where each node goes when a tree is drawn as rows of moves
#ifndef MOKU_LAYOUT_H
#define MOKU_LAYOUT_H

#include <stdbool.h>

#include "tree.h"

// a variation and everything that follows it by first children, drawn as one row
typedef struct moku_chain {
    int start;    // index of its first node in the layout's nodes
    int n;
    int col;      // column of the first node, which is its number of steps from the root
    int row;
    int from_row; // row of the move it branches from, in the column before; -1 for the main line
} moku_chain;

// start with { 0 }
typedef struct moku_layout {
    moku_node** nodes; // chain by chain
    moku_chain* chains;
    int* bottom;       // lowest row used so far in each column
    int n_nodes;
    int version;       // of the tree when it was laid out
    int n_chains;
    int n_cols;
    int n_rows;
} moku_layout;

// lays out t, replacing what l held; returns false and leaves l empty when out of memory
bool moku_layout_make(moku_layout* l, const moku_tree* t);

// frees everything and leaves l empty
void moku_layout_free(moku_layout* l);

// the node at a column and row, or NULL
moku_node* moku_layout_at(const moku_layout* l, int col, int row);

// finds the column and row of node; false when it is not in l
bool moku_layout_find(const moku_layout* l, const moku_node* node, int* col, int* row);

#endif
