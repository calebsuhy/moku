// the sets of puzzles: files with one game for each, in a folder next to the settings
#ifndef MOKU_BOOKS_H
#define MOKU_BOOKS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "dialog.h"

#define MOKU_NAME_MAX 256

typedef struct moku_book {
    char name[MOKU_NAME_MAX]; // of its file, without the ending
    size_t n;                 // puzzles in it
    uint64_t* keys;           // of each, from moku_puzzle_key, or 0 for one that can't be read
} moku_book;

// start with { 0 }
typedef struct moku_books {
    char folder[MOKU_PATH_MAX];
    moku_book* list; // sorted by name
    int n;

    int open;        // the one below, or -1
    char* text;      // of its file
    size_t* starts;  // where each puzzle begins in it

    char message[MOKU_NAME_MAX + 64]; // about the last thing that was done
} moku_books;

// finds the sets next to the settings file at path, which may be "" when there is none; call again after a change
void moku_books_find(moku_books* b, const char* settings);

// copies the file at path, or all files in the folder there as one set; false when it can't, which message explains
bool moku_books_add(moku_books* b, const char* path);

// deletes the file of set i and takes it out of the list; false when it can't be deleted
bool moku_books_remove(moku_books* b, int i);

// adds the puzzles in text to the set called name, and makes that when there is none; false when it can't, or when that
// can't be the name of a file; call moku_books_find after it
bool moku_books_append(moku_books* b, const char* name, const char* text);

// takes puzzle i out of the open set, and removes the set when it was the last one
bool moku_books_cut(moku_books* b, size_t i);

// makes set i the open one, closing the other; false when it can't be read
bool moku_books_open(moku_books* b, int i);

// the set called name, or -1; capitals don't matter
int moku_books_named(const moku_books* b, const char* name);

// whether any of the sets has the puzzle with this key
bool moku_books_has(const moku_books* b, uint64_t key);

// the text that puzzle i of the open set starts at
const char* moku_books_puzzle(const moku_books* b, size_t i);

// frees everything
void moku_books_free(moku_books* b);

#endif
