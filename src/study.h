// remembers which puzzles were solved, and when missed ones come back
#ifndef MOKU_STUDY_H
#define MOKU_STUDY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "books.h"
#include "dialog.h"

#define MOKU_WAITS 5
#define MOKU_WAIT_MAX 365

typedef enum moku_kind {
    MOKU_KIND_BOTH,
    MOKU_KIND_MISSED, // and due
    MOKU_KIND_NEW
} moku_kind;

typedef struct moku_study_options {
    int puzzles;           // in one practice, or 0 for all that are due
    int kind;              // a moku_kind
    bool turn;             // whether to turn the board
    bool again;            // whether missed puzzles come back
    int waits[MOKU_WAITS]; // days until they do, each time they are right
    int speed;             // of replies and solutions: 0 is slow, 1 normal, and 2 fast
} moku_study_options;

typedef struct moku_record {
    uint64_t key; // of the puzzle, or of a set
    bool solved;  // whether it was ever solved without being shown, or whether to practice the set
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

// takes the first try at a puzzle, and saves it; false when that fails, as for the ones below
bool moku_study_try(moku_study* s, uint64_t key, bool right, int today, const int waits[MOKU_WAITS]);

// notes that a puzzle was solved after all
bool moku_study_solve(moku_study* s, uint64_t key);

// notes that a puzzle was taken out of its set
bool moku_study_drop(moku_study* s, uint64_t key);

// whether that was the last thing that happened to it
bool moku_study_dropped(const moku_study* s, uint64_t key);

// forgets that it was
bool moku_study_return(moku_study* s, uint64_t key);

// whether to practice a set: what was chosen for it, or else whether it was started
bool moku_study_uses(const moku_study* s, const moku_book* book);

// chooses that
bool moku_study_use(moku_study* s, const moku_book* book, bool use);

// forgets everything about the puzzles in a set, or about all there are when it is NULL
bool moku_study_reset(moku_study* s, const moku_book* book);

// what there is to practice in the sets that are used for it
typedef struct moku_waiting {
    int sets;
    int due;
    int new;
} moku_waiting;

moku_waiting moku_study_waiting(const moku_study* s, const moku_books* b, int today);

// chooses puzzles to practice, the ones that are due first and then new ones; returns how many, and the caller frees out
int moku_study_pick(const moku_study* s, const moku_books* b, const moku_study_options* o, int today, moku_pick** out);

// frees everything
void moku_study_free(moku_study* s);

#endif
