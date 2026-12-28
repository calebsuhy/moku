// file handling tests, with a dialog that answers whatever the test wants
#define _XOPEN_SOURCE 700 // for access
#include "../src/files.h"
#include "../src/sgf.h"
#include "miniunit.h"

#include <stdlib.h>
#include <unistd.h>

#define A "build/files_a.sgf"
#define B "build/files_b.sgf"

// the fake dialog

static int opened;              // how many were shown
static bool for_saving;
static char suggested[MOKU_PATH_MAX];
static moku_dialog_state reply; // what the user does with it: OPEN means nothing yet
static const char* choice;

static void show(moku_dialog* d) {
    opened++;
    d->state = reply;
    if (reply == MOKU_DIALOG_CHOSEN) strcpy(d->path, choice);
}
void moku_dialog_open(moku_dialog* d) { for_saving = false; show(d); }
void moku_dialog_save(moku_dialog* d, const char* path) { for_saving = true; strcpy(suggested, path); show(d); }
void moku_dialog_poll(moku_dialog* d) { if (d->state == MOKU_DIALOG_OPEN) { d->state = reply; if (reply == MOKU_DIALOG_CHOSEN) strcpy(d->path, choice); } }
void moku_dialog_stop(moku_dialog* d) { d->state = MOKU_DIALOG_CLOSED; }

// helpers

static moku_files f; // static since it is large
static moku_tree t;
static moku_settings s;

static void write_file(const char* path, const char* text) {
    FILE* file = fopen(path, "wb");
    fputs(text, file);
    fclose(file);
}

// whether the first line of a file is this text
static bool file_is(const char* path, const char* text) {
    static char got[1000];
    FILE* file = fopen(path, "rb");
    if (file == NULL) return false;
    got[fread(got, 1, sizeof got - 1, file)] = '\0';
    fclose(file);
    got[strcspn(got, "\n")] = '\0';
    bool ok = strcmp(got, text) == 0;
    if (!ok) printf("%s\n", got);
    return ok;
}

// a few frames of the program: a new game replaces the old one
static moku_action frames(void) {
    moku_action result = MOKU_NOTHING;
    for (int i = 0; i < 5 && result != MOKU_QUIT; i++) {
        moku_tree loaded;
        moku_action action = moku_files_update(&f, &t, &s, &loaded);
        if (action == MOKU_NOTHING) continue;
        result = action;
        if (action != MOKU_QUIT) {
            moku_tree_free(&t);
            t = loaded;
        }
    }
    return result;
}

static void begin(void) {
    f = (moku_files){ 0 };
    s = moku_settings_default();
    s.size = 9;
    opened = 0;
    reply = MOKU_DIALOG_CLOSED;
    moku_settings_new_game(&s, &t);
    write_file(A, "(;SZ[9];B[aa])");
    write_file(B, "(;SZ[9];B[bb])(;SZ[9];B[cc])");
}

static void end(void) {
    moku_tree_free(&t);
    remove(A);
    remove(B);
}

static bool said(const char* part) { return strstr(f.message, part) != NULL; }

// tests

static int test_open(void) {
    mu_start();
    begin();
    mu_check_strings_equal(moku_files_name(&f), "Untitled");
    moku_files_open(&f, &t, A);
    mu_check(frames() == MOKU_OPEN && t.n_nodes == 2 && !t.changed);
    mu_check_strings_equal(moku_files_name(&f), "files_a.sgf");

    // the game on screen stays when a file can't be opened
    moku_files_open(&f, &t, "build/no_such_file.sgf");
    mu_check(frames() == MOKU_NOTHING && t.n_nodes == 2 && said("Can't open no_such_file.sgf"));
    moku_files_open(&f, &t, "build"); // a folder
    mu_check(frames() == MOKU_NOTHING && t.n_nodes == 2 && said("Can't open build"));
    write_file(B, "(;SZ[9];B[zz]");
    moku_files_open(&f, &t, B);
    mu_check(frames() == MOKU_NOTHING && t.n_nodes == 2 && said("line 1"));
    mu_check_strings_equal(f.path, A);

    // chosen in the dialog, or not
    reply = MOKU_DIALOG_CLOSED;
    moku_files_open(&f, &t, NULL);
    mu_check(frames() == MOKU_NOTHING && opened == 1 && !for_saving && f.pending == MOKU_NOTHING);
    reply = MOKU_DIALOG_CHOSEN;
    choice = A;
    moku_files_open(&f, &t, NULL);
    mu_check(frames() == MOKU_OPEN && opened == 2);

    static char big[MOKU_PATH_MAX + 1];
    memset(big, 'x', MOKU_PATH_MAX);
    moku_files_open(&f, &t, big);
    mu_check(frames() == MOKU_NOTHING && said("that long"));
    end();
    mu_end();
}

static int test_save(void) {
    mu_start();
    begin();
    moku_files_open(&f, &t, A);
    frames();
    moku_tree_pass(&t);
    mu_check(t.changed);
    moku_files_save(&f, &t, false);
    mu_check(!t.changed && opened == 0 && said("Saved files_a.sgf"));
    moku_files_open(&f, &t, A);
    mu_check(frames() == MOKU_OPEN && t.n_nodes == 3 && t.root->last_child->point == MOKU_NO_POINT);

    // under another name, which becomes the game's file
    reply = MOKU_DIALOG_CHOSEN;
    choice = "build/files_c.sgf";
    moku_files_save(&f, &t, true);
    frames();
    mu_check(for_saving && !f.saving && access(choice, F_OK) == 0);
    mu_check_strings_equal(suggested, A);
    mu_check_strings_equal(f.path, choice);
    remove(choice);

    // somewhere that can't be written
    moku_tree_end(&t);
    moku_tree_pass(&t);
    choice = "build/no/such/folder.sgf";
    moku_files_save(&f, &t, true);
    mu_check(frames() == MOKU_NOTHING && t.changed && said("Can't save folder.sgf"));
    mu_check_strings_equal(f.path, "build/files_c.sgf");
    reply = MOKU_DIALOG_CLOSED;
    moku_files_save(&f, &t, true);
    mu_check(frames() == MOKU_NOTHING && t.changed && !f.saving);
    end();
    mu_end();
}

// a new game has no file, and a name without an ending gets one
static int test_first_save(void) {
    mu_start();
    begin();
    remove("build/files_new.sgf");
    moku_tree_pass(&t);
    reply = MOKU_DIALOG_OPEN; // still choosing
    choice = "build/files_new";
    moku_files_save(&f, &t, false);
    mu_check(frames() == MOKU_NOTHING && moku_files_busy(&f) && t.changed);
    mu_check_strings_equal(suggested, "game.sgf");
    moku_files_save(&f, &t, false); // ignored until then
    moku_files_new(&f, &t);
    moku_files_open(&f, &t, A);
    moku_files_quit(&f, &t);
    mu_check(opened == 1 && f.pending == MOKU_NOTHING);
    reply = MOKU_DIALOG_CHOSEN;
    frames();
    mu_check(!t.changed && access("build/files_new.sgf", F_OK) == 0);
    mu_check_strings_equal(moku_files_name(&f), "files_new.sgf");

    // the dialog didn't ask about the name with the ending, so that file is left alone
    write_file("build/files_new.sgf", "mine");
    moku_tree_pass(&t);
    moku_files_save(&f, &t, true);
    frames();
    mu_check(t.changed && said("already exists") && file_is("build/files_new.sgf", "mine"));
    remove("build/files_new.sgf");
    end();
    mu_end();
}

// a file with several games is never saved over
static int test_partial(void) {
    mu_start();
    begin();
    moku_files_open(&f, &t, B);
    mu_check(frames() == MOKU_OPEN && f.partial && said("more than one game"));
    moku_tree_pass(&t);
    reply = MOKU_DIALOG_CLOSED;
    moku_files_save(&f, &t, false);
    frames();
    mu_check(opened == 1 && t.changed && file_is(B, "(;SZ[9];B[bb])(;SZ[9];B[cc])"));
    reply = MOKU_DIALOG_CHOSEN;
    choice = A;
    moku_files_save(&f, &t, false);
    frames();
    mu_check(!f.partial && !t.changed);
    moku_files_save(&f, &t, false);
    mu_check(opened == 2); // it has a file of its own now
    end();
    mu_end();
}

static int test_ask(void) {
    mu_start();
    begin();

    // nothing to lose, so nothing is asked
    moku_files_new(&f, &t);
    mu_check(!f.asking && frames() == MOKU_NEW && t.root->board.n == 9);
    moku_files_quit(&f, &t);
    mu_check(!f.asking && frames() == MOKU_QUIT);

    moku_files_open(&f, &t, A);
    frames();
    moku_tree_pass(&t);
    moku_files_new(&f, &t);
    mu_check(f.asking && moku_files_busy(&f) && frames() == MOKU_NOTHING);
    moku_files_answer(&f, &t, MOKU_CANCEL);
    mu_check(!f.asking && frames() == MOKU_NOTHING && t.changed && t.n_nodes == 3);

    // open asks before it shows the dialog, and keeps the changes when nothing is chosen
    moku_files_open(&f, &t, NULL);
    mu_check(f.asking && frames() == MOKU_NOTHING && opened == 0);
    moku_files_answer(&f, &t, MOKU_DISCARD);
    mu_check(frames() == MOKU_NOTHING && opened == 1 && t.changed && t.n_nodes == 3);
    mu_check(file_is(A, "(;SZ[9];B[aa])"));

    moku_files_quit(&f, &t);
    moku_files_answer(&f, &t, MOKU_SAVE);
    mu_check(!t.changed && frames() == MOKU_QUIT && opened == 1);
    moku_tree_pass(&t);
    moku_files_new(&f, &t);
    moku_files_answer(&f, &t, MOKU_DISCARD);
    mu_check(frames() == MOKU_NEW && t.n_nodes == 1 && f.path[0] == '\0');
    end();
    mu_end();
}

// closing with a game that has no file yet, where saving needs the dialog first
static int test_quit_and_choose(void) {
    mu_start();
    begin();
    moku_tree_pass(&t);
    reply = MOKU_DIALOG_CLOSED;
    moku_files_quit(&f, &t);
    moku_files_answer(&f, &t, MOKU_SAVE);
    mu_check(frames() == MOKU_NOTHING && opened == 1 && t.changed); // no file was chosen, so it doesn't close
    reply = MOKU_DIALOG_FAILED;
    moku_files_quit(&f, &t);
    moku_files_answer(&f, &t, MOKU_SAVE);
    mu_check(frames() == MOKU_NOTHING && t.changed && said("zenity"));
    reply = MOKU_DIALOG_CHOSEN;
    choice = "build/no/such/folder.sgf";
    moku_files_quit(&f, &t);
    moku_files_answer(&f, &t, MOKU_SAVE);
    mu_check(frames() == MOKU_NOTHING && t.changed); // nor when it can't be saved
    choice = A;
    moku_files_quit(&f, &t);
    moku_files_answer(&f, &t, MOKU_SAVE);
    mu_check(frames() == MOKU_QUIT && !t.changed);
    end();
    mu_end();
}

int main(void) {
    int failed = 0;
    failed += mu_run(test_open);
    failed += mu_run(test_save);
    failed += mu_run(test_first_save);
    failed += mu_run(test_partial);
    failed += mu_run(test_ask);
    failed += mu_run(test_quit_and_choose);
    return failed != 0;
}
