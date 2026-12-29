// makes a puzzle from a position and the moves after it
#ifndef MOKU_AUTHOR_H
#define MOKU_AUTHOR_H

#include "tree.h"

// how many of the lines after a position end in what
typedef struct moku_lines {
    int correct;
    int close;
    int wrong;
} moku_lines;

// where a puzzle at node starts, which is after any stones that were put on the board there
const moku_node* moku_author_start(const moku_node* node);

moku_lines moku_author_count(const moku_node* start);

// what a move does in the lines it is part of
typedef enum moku_role {
    MOKU_ROLE_START,   // it isn't a move
    MOKU_ROLE_CORRECT,
    MOKU_ROLE_CLOSE,
    MOKU_ROLE_LEADS,   // a correct move comes after it
    MOKU_ROLE_AFTER,   // it comes after a correct move
    MOKU_ROLE_MISS,    // it leaves the solution
    MOKU_ROLE_WHY,     // it comes after one of those, or after a close one
    MOKU_ROLE_OPEN     // none of these, so it is wrong as long as nothing after it is correct
} moku_role;

moku_role moku_author_role(const moku_node* node);

// the puzzle as the text of a file, which the caller frees, or NULL when out of memory; leaves out what is about the game
// that start is from, and the end of long lines
char* moku_author_write(const moku_node* start);

#endif
