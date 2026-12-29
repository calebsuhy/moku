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

// the puzzle as the text of a file, which the caller frees, or NULL when out of memory; leaves out what is about the game
// that start is from, and the end of long lines
char* moku_author_write(const moku_node* start);

#endif
