// the file on screen: opening, saving, and asking before changes are lost
#ifndef MOKU_FILES_H
#define MOKU_FILES_H

#include <stdbool.h>

#include "dialog.h"
#include "settings.h"
#include "tree.h"

// what happens once the game on screen may go
typedef enum moku_action {
    MOKU_NOTHING,
    MOKU_NEW,
    MOKU_CHOOSE, // let the user choose a file to open
    MOKU_OPEN,   // open the file in next
    MOKU_QUIT
} moku_action;

typedef enum moku_answer { MOKU_SAVE, MOKU_DISCARD, MOKU_CANCEL } moku_answer;

// start with { 0 }
typedef struct moku_files {
    char path[MOKU_PATH_MAX]; // of the game on screen, or "" when it has no file
    bool partial;             // whether that file has more games, which saving over it would lose
    moku_action pending;
    bool asking;              // whether pending waits for an answer about saving
    bool saving;              // whether the dialog is for saving
    char next[MOKU_PATH_MAX];
    moku_dialog dialog;
    char message[256];        // the last thing to tell the user
    int n_messages;           // goes up with every message, so a repeated one can be shown again
} moku_files;

// each does its action in the next update, or asks first when t has unsaved changes; ignored while another waits
void moku_files_new(moku_files* f, const moku_tree* t);
void moku_files_open(moku_files* f, const moku_tree* t, const char* path); // NULL lets the user choose
void moku_files_quit(moku_files* f, const moku_tree* t);

// the answer to whether t should be saved first; call only while f->asking
void moku_files_answer(moku_files* f, moku_tree* t, moku_answer answer);

// saves t to its file, or lets the user choose one when there is none, it can't be used, or choose is true
void moku_files_save(moku_files* f, moku_tree* t, bool choose);

// moves things along; call once per frame. returns MOKU_OPEN or MOKU_NEW when loaded holds a game that should replace
// t, MOKU_QUIT when it is time to quit, and MOKU_NOTHING otherwise
moku_action moku_files_update(moku_files* f, moku_tree* t, const moku_settings* s, moku_tree* loaded);

// whether the user is busy with a question or a dialog
bool moku_files_busy(const moku_files* f);

// the file's name without its folders, or "Untitled"
const char* moku_files_name(const moku_files* f);

#endif
