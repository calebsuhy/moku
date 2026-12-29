// editing a position by hand: stones, whose turn it is, and marks on the board
#ifndef MOKU_SETUP_H
#define MOKU_SETUP_H

#include <stdbool.h>
#include <stdint.h>

#include "tree.h"

enum { MOKU_NO_MARK, MOKU_TRIANGLE, MOKU_SQUARE, MOKU_CIRCLE, MOKU_CROSS, MOKU_N_MARKS };

// the marks on a node, by cell
typedef struct moku_marks {
    uint8_t shape[MOKU_BOARD_CELLS];
    const char* label[MOKU_BOARD_CELLS]; // as in the file, or NULL; belongs to the tree
} moku_marks;

void moku_marks_read(moku_marks* m, const moku_node* node);

// each of these can be undone, and returns false when there is nothing to change or no memory

// puts color, or MOKU_EMPTY, on p; this changes the cursor when it is a node without a move and nothing follows it, and
// adds one after it otherwise, so the moves of a game are never changed
bool moku_setup_stone(moku_tree* t, int p, int color);

// makes it color's turn, in the same way
bool moku_setup_turn(moku_tree* t, int color);

// puts a shape on p in place of any other mark, or removes it when it is already there
bool moku_setup_mark(moku_tree* t, int p, int shape);

// what a move is in a puzzle
typedef enum moku_answer_kind {
    MOKU_ANSWER_NONE, // wrong, or on the way to one of the others
    MOKU_ANSWER_CORRECT,
    MOKU_ANSWER_CLOSE
} moku_answer_kind;

moku_answer_kind moku_setup_answer(const moku_node* node);

// makes the move to the cursor that
bool moku_setup_set_answer(moku_tree* t, moku_answer_kind kind);

// puts the first unused letter or number on p in place of any other mark, or removes the label that is there
bool moku_setup_label(moku_tree* t, int p, bool number);

#endif
