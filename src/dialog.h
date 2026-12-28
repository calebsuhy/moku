// the system's window for choosing a file
#ifndef MOKU_DIALOG_H
#define MOKU_DIALOG_H

#include <stddef.h>

#include "process.h"

#define MOKU_PATH_MAX 4096

typedef enum moku_dialog_state {
    MOKU_DIALOG_CLOSED, // not opened, or closed without choosing
    MOKU_DIALOG_OPEN,
    MOKU_DIALOG_CHOSEN, // path has the file
    MOKU_DIALOG_FAILED  // there is no way to show one
} moku_dialog_state;

// start with { 0 }
typedef struct moku_dialog {
    moku_dialog_state state;
    char path[MOKU_PATH_MAX];
    size_t length;        // of the part of path read so far
    moku_process process; // the program showing the window, where the system needs one
} moku_dialog;

// opens a window for choosing a file to read
void moku_dialog_open(moku_dialog* d);

// opens a window for choosing where to save, starting with the file at path, or at a name without a folder; it asks
// before a file is replaced
void moku_dialog_save(moku_dialog* d, const char* path);

// updates the state of an open window; call once per frame
void moku_dialog_poll(moku_dialog* d);

// closes the window if it is open
void moku_dialog_stop(moku_dialog* d);

#endif
