#define _XOPEN_SOURCE 700 // for access
#include "files.h"
#include "sgf.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

// the part of path after the last folder
static const char* base_name(const char* path) {
    const char* slash = strrchr(path, '/');
    return (slash != NULL) ? slash + 1 : path;
}

static void say(moku_files* f, const char* format, ...) {
    va_list args;
    va_start(args, format);
    vsnprintf(f->message, sizeof(f->message), format, args);
    va_end(args);
    f->n_messages++;
}

const char* moku_files_name(const moku_files* f) {
    return (f->path[0] != '\0') ? base_name(f->path) : "Untitled";
}

bool moku_files_busy(const moku_files* f) {
    return f->asking || f->dialog.state == MOKU_DIALOG_OPEN;
}

// has an action wait for an answer when there are changes, unless another one is waiting already
static void request(moku_files* f, const moku_tree* t, moku_action action) {
    if (f->pending == MOKU_NOTHING && !moku_files_busy(f)) {
        f->pending = action;
        f->asking = t->changed;
    }
}

void moku_files_new(moku_files* f, const moku_tree* t) {
    request(f, t, MOKU_NEW);
}

void moku_files_quit(moku_files* f, const moku_tree* t) {
    request(f, t, MOKU_QUIT);
}

void moku_files_open(moku_files* f, const moku_tree* t, const char* path) {
    if (f->pending != MOKU_NOTHING || path == NULL) {
        request(f, t, MOKU_CHOOSE); // which does nothing in the first case
        return;
    }
    if (strlen(path) >= sizeof(f->next)) {
        say(f, "Can't open a file with a name that long");
        return;
    }
    strcpy(f->next, path);
    request(f, t, MOKU_OPEN);
}

// writes t to path and makes that its file; on failure nothing else happens either
static void write_game(moku_files* f, moku_tree* t, const char* path) {
    if (!moku_sgf_save(t, path)) {
        say(f, "Can't save %s", base_name(path));
        f->pending = MOKU_NOTHING;
        return;
    }
    if (path != f->path) strcpy(f->path, path);
    f->partial = false;
    t->changed = false;
    say(f, "Saved %s", base_name(path));
}

void moku_files_save(moku_files* f, moku_tree* t, bool choose) {
    if (moku_files_busy(f)) {
        return;
    }
    if (!choose && f->path[0] != '\0' && !f->partial) {
        write_game(f, t, f->path);
        return;
    }
    if (f->partial && !choose) say(f, "%s has other games, so this one needs a file of its own", moku_files_name(f));
    f->saving = true;
    moku_dialog_save(&f->dialog, (f->path[0] != '\0') ? f->path : "game.sgf");
}

void moku_files_answer(moku_files* f, moku_tree* t, moku_answer answer) {
    f->asking = false;
    if (answer == MOKU_SAVE) {
        moku_files_save(f, t, false);
    }
    else if (answer == MOKU_CANCEL) {
        f->pending = MOKU_NOTHING;
    }
}

// handles the file chosen in the dialog
static void take_choice(moku_files* f, moku_tree* t) {
    char* path = f->dialog.path;
    f->dialog.state = MOKU_DIALOG_CLOSED;
    if (!f->saving) {
        strcpy(f->next, path);
        f->pending = MOKU_OPEN;
        return;
    }

    f->saving = false;
    size_t length = strlen(path);
    if (strchr(base_name(path), '.') == NULL && length + 4 < sizeof(f->dialog.path)) {
        strcpy(path + length, ".sgf");
        if (access(path, F_OK) == 0) { // the dialog asked about the name without the ending
            say(f, "%s already exists, so nothing was saved", base_name(path));
            f->pending = MOKU_NOTHING;
            return;
        }
    }
    write_game(f, t, path);
}

// opens the file in next
static moku_action open_next(moku_files* f, moku_tree* loaded) {
    moku_sgf_error error;
    if (!moku_sgf_load(loaded, f->next, &error)) {
        if (error.line > 0) say(f, "Can't open %s: line %d: %s", base_name(f->next), error.line, error.message);
        else say(f, "Can't open %s: %s", base_name(f->next), error.message);
        return MOKU_NOTHING;
    }
    strcpy(f->path, f->next);
    f->partial = error.message != NULL;
    if (f->partial) say(f, "%s has more than one game, and this is the first", moku_files_name(f));

    return MOKU_OPEN;
}

moku_action moku_files_update(moku_files* f, moku_tree* t, const moku_settings* s, moku_tree* loaded) {
    moku_dialog_poll(&f->dialog);
    if (f->dialog.state == MOKU_DIALOG_CHOSEN) {
        take_choice(f, t);
    }
    else if (f->dialog.state == MOKU_DIALOG_FAILED) {
        say(f, "Install zenity or kdialog to choose files, or drag one onto the window");
        f->dialog.state = MOKU_DIALOG_CLOSED;
        f->saving = false;
        f->pending = MOKU_NOTHING;
    }
    else if (f->dialog.state == MOKU_DIALOG_CLOSED && f->saving) {
        f->saving = false; // cancelled, so whatever waited for the save is too
        f->pending = MOKU_NOTHING;
    }
    if (f->pending == MOKU_NOTHING || moku_files_busy(f)) {
        return MOKU_NOTHING;
    }

    moku_action action = f->pending;
    f->pending = MOKU_NOTHING;
    if (action == MOKU_CHOOSE) {
        moku_dialog_open(&f->dialog);
        return MOKU_NOTHING;
    }
    if (action == MOKU_OPEN) {
        return open_next(f, loaded);
    }
    if (action == MOKU_NEW) {
        if (!moku_settings_new_game(s, loaded)) {
            say(f, "Out of memory");
            return MOKU_NOTHING;
        }
        f->path[0] = '\0';
        f->partial = false;
    }

    return action;
}
