// what moku remembers between runs
#ifndef MOKU_SETTINGS_H
#define MOKU_SETTINGS_H

#include <stdbool.h>

#include "dialog.h"
#include "play.h"
#include "review.h"
#include "study.h"
#include "tree.h"

// what to draw on the board
typedef struct moku_view {
    bool suggestions;
    bool lines;       // how play is expected to go, while the mouse is on a suggestion
    bool territory;
    bool coordinates;
} moku_view;

typedef struct moku_settings {
    // katago's files, or "" to look for them where homebrew puts them
    char katago[MOKU_PATH_MAX];
    char model[MOKU_PATH_MAX];
    char config[MOKU_PATH_MAX];
    char human[MOKU_PATH_MAX]; // or "" to look for it next to the settings
    int visits;       // when katago stops thinking about a position

    // for new games
    int size;
    int rules;        // index into moku_rules
    double komi;      // a whole or half number

    moku_view view;
    moku_review_options review;
    moku_play_options play;
    moku_study_options study;
    bool animate;     // whether stones, passes, and the win rate move on screen
    bool sound;       // of a stone when a move is played
    int speed;        // positions katago looked at in a minute, as it was last measured, or 0
} moku_settings;

// the settings of someone who never changed any
moku_settings moku_settings_default(void);

// finds where this system keeps a program's settings; false when it can't tell
bool moku_settings_path(char out[MOKU_PATH_MAX]);

// reads the settings at path into s, with the default for everything missing or invalid; returns false when there is
// a file but it is damaged
bool moku_settings_load(moku_settings* s, const char* path);

// writes s to path, making its folder when needed; returns false when that fails
bool moku_settings_save(const moku_settings* s, const char* path);

// starts a new game with the size, rules, and komi of s in t; false when out of memory
bool moku_settings_new_game(const moku_settings* s, moku_tree* t);

#endif
