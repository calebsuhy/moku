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

// how many games there are in text; fills starts with where the first max of them begin
size_t moku_sgf_games(const char* text, size_t* starts, size_t max);

// writes the whole tree to file as one game
void moku_sgf_write(const moku_tree* t, FILE* file);

// moku_sgf_write to a new file at path, replacing what was there; returns false when the file cannot be written
bool moku_sgf_save(const moku_tree* t, const char* path);

// copies the text of a property, such as a comment, to out without its escapes, cut short when size bytes can't hold
// it; returns the length of the whole text
size_t moku_sgf_text(char* out, size_t size, const char* value);

// moku_sgf_text on one line, for a property of the whole game such as PB, or "" when the file doesn't have it
size_t moku_sgf_info(char* out, size_t size, const moku_tree* t, const char* id);

// the cell for two letters such as "pd", or MOKU_NO_POINT when they are off the board
int moku_sgf_point(const moku_board* b, const char* text);

// makes text the only value of node's property id, or removes the property when text is empty; id must stay valid as
// long as t does; returns false and changes nothing when out of memory
bool moku_sgf_set_text(moku_tree* t, moku_node* node, const char* id, const char* text);

#endif
