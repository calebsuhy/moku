// remembers which puzzles were solved, and when missed ones come back
#ifndef MOKU_STUDY_H
#define MOKU_STUDY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "books.h"
#include "dialog.h"

#define MOKU_PRACTICE 10 // puzzles in one

typedef struct moku_record {
    uint64_t key; // of the puzzle
    bool solved;  // whether it was ever solved without being shown
    int step;     // how often it was right since it was missed, counted from 1, or 0 when it doesn't come back
    int due;      // the day it does
} moku_record;

// start with { 0 }
typedef struct moku_study {
    char path[MOKU_PATH_MAX]; // or "" when nothing can be saved
    moku_record* list;        // sorted by key
    size_t n;
} moku_study;

// a puzzle to practice
typedef struct moku_pick {
    int book;
    size_t at;
    int due; // or 0 for a new one
} moku_pick;

// a number for the day it is here, which goes up by one at midnight
int moku_study_today(void);

// reads what was saved next to the settings file at path, which may be "" when there is none
void moku_study_load(moku_study* s, const char* settings);

// what is known about a puzzle, or NULL when it was never tried
const moku_record* moku_study_find(const moku_study* s, uint64_t key);

// takes the first try at a puzzle, and saves it; false when that fails
bool moku_study_try(moku_study* s, uint64_t key, bool right, int today);

// notes that a puzzle was solved after all
bool moku_study_solve(moku_study* s, uint64_t key);

// chooses puzzles to practice, the ones that are due first and then new ones from sets that were started; returns how many
int moku_study_pick(const moku_study* s, const moku_books* b, int today, moku_pick out[MOKU_PRACTICE]);

// frees everything
void moku_study_free(moku_study* s);

#endif
