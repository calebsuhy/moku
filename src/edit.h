// a text being edited, without any drawing
#ifndef MOKU_EDIT_H
#define MOKU_EDIT_H

#include <stdbool.h>

#define MOKU_EDIT_MAX 32768 // bytes of text, counting the '\0'

// start with { 0 }; positions are byte offsets that never split a character
typedef struct moku_edit {
    char text[MOKU_EDIT_MAX]; // utf-8, but bytes that are not are kept as they are
    int length;
    int cursor;
    int anchor;               // other end of the selection; the same as the cursor when nothing is selected
    bool changed;             // set when the text changes
} moku_edit;

// how wide a character is drawn
typedef float (*moku_edit_width)(int codepoint);

// reads the character at i, which must not be the end, into codepoint, and returns where the next one starts;
// a byte that is not valid utf-8 counts as a '?'
int moku_edit_next(const char* text, int i, int* codepoint);

// start of the character before i, or 0
int moku_edit_prev(const char* text, int i);

// replaces the selection with n bytes; returns false and changes nothing when they don't fit
bool moku_edit_insert(moku_edit* e, const char* bytes, int n);

// moves the cursor, and drops the selection unless select is true
void moku_edit_move(moku_edit* e, int to, bool select);

// both ends of the selection, in order
void moku_edit_selection(const moku_edit* e, int* from, int* to);

// lines break at each '\n', and after a space or inside a long word when they get wider than max
// returns where the line after the one at start begins, or -1 when that is the last line
int moku_edit_line_after(const moku_edit* e, int start, float max, moku_edit_width width);

// finds the line that i is on: its start, its number counted from 0, and how far right i is
int moku_edit_find(const moku_edit* e, int i, float max, moku_edit_width width, int* line, float* x);

// the position nearest to x on a line; lines past either end count as the first or last one
int moku_edit_at(const moku_edit* e, int line, float x, float max, moku_edit_width width);

#endif
