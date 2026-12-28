// smart game format (sgf) files
#ifndef MOKU_SGF_H
#define MOKU_SGF_H

#include <stdbool.h>
#include <stdio.h>

#include "tree.h"

// why a file could not be read
typedef struct moku_sgf_error {
    int line;            // line of the problem counted from 1, or 0 when it is the file itself
    const char* message; // what is wrong; a string constant, so it never needs freeing
} moku_sgf_error;

// reads the first game in text into a new tree with the cursor on the root; t must be uninitialized or freed
// returns false, fills error, and leaves t empty when text is not a go game this program can hold
// error->message is NULL on success, unless there are more games after the first, which saving t would lose
bool moku_sgf_parse(moku_tree* t, const char* text, moku_sgf_error* error);

// moku_sgf_parse on the contents of the file at path
bool moku_sgf_load(moku_tree* t, const char* path, moku_sgf_error* error);

// writes the whole tree to file as one game
void moku_sgf_write(const moku_tree* t, FILE* file);

// moku_sgf_write to a new file at path, replacing what was there; returns false when the file cannot be written
bool moku_sgf_save(const moku_tree* t, const char* path);

#endif
