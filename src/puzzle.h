// one puzzle: plays the other side from the lines in its file, and tells right moves from wrong ones
#ifndef MOKU_PUZZLE_H
#define MOKU_PUZZLE_H

#include <stdbool.h>
#include <stdint.h>

#include "tree.h"

#define MOKU_CLOSE "MOKUCLOSE" // the property of a move that isn't right, but too good to count as wrong

typedef enum moku_puzzle_state {
    MOKU_PUZZLE_ASKING,  // waits for a move, or is about to answer one
    MOKU_PUZZLE_WRONG,   // the last move doesn't work
    MOKU_PUZZLE_SOLVED,
    MOKU_PUZZLE_SHOWING, // plays the line by itself
    MOKU_PUZZLE_SHOWN
} moku_puzzle_state;

typedef struct moku_puzzle {
    moku_tree tree;     // with the position on screen at its cursor
    moku_puzzle_state state;
    moku_node* start;   // where the first move is to be found
    moku_node* back;    // the position before a wrong move
    int color;          // who has to find the moves
    bool marked;        // whether the file says which moves are right; if not, its main line is
    bool close;         // whether the wrong move is one of those
    bool missed;        // whether there was a wrong move, or the line was shown
    double next;        // when the next move is made without the player, or 0
    double pace;        // 1, or more to wait longer for each of those
} moku_puzzle;

// whether the file says that a puzzle is solved with the move to node
bool moku_puzzle_is_correct(const moku_node* node);

// reads the first game in text; false when it can't be read or has no moves, and p is empty then
bool moku_puzzle_open(moku_puzzle* p, const char* text);

// the same, with the board turned or mirrored in one of 8 ways, where 0 leaves it as it is; one with
// rectangles or lines isn't turned
bool moku_puzzle_open_turned(moku_puzzle* p, const char* text, int way);

// a number for the position and whose turn it is, to know the puzzle again wherever it is
uint64_t moku_puzzle_key(const moku_puzzle* p);

// the same for a position where color plays first
uint64_t moku_puzzle_key_of(const moku_board* b, int color);

// frees everything and leaves p empty
void moku_puzzle_close(moku_puzzle* p);

// whether the player can move at point now
bool moku_puzzle_can_play(const moku_puzzle* p, int point);

// plays there for the player; false when that isn't possible
bool moku_puzzle_play(moku_puzzle* p, int point, double now);

// takes back a wrong move, or starts over at the end
void moku_puzzle_retry(moku_puzzle* p);

// plays the rest of the right line, without a wrong move, or all of it at the end, and how the file goes on after it
void moku_puzzle_show(moku_puzzle* p, double now);

// makes the next move when it is time; returns whether it did
bool moku_puzzle_update(moku_puzzle* p, double now);

#endif
