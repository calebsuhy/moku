// setup and mark tests
#define _XOPEN_SOURCE 700 // for strdup
#include "../src/setup.h"
#include "../src/sgf.h"
#include "miniunit.h"

#include <stdlib.h>

// helpers

static moku_tree parsed(const char* text) {
    moku_tree t;
    moku_sgf_error error;
    if (!moku_sgf_parse(&t, text, &error)) {
        printf("%s\n", error.message);
        abort();
    }
    return t;
}

// the tree as sgf text without line breaks; good until the next call
static const char* written(const moku_tree* t) {
    static char text[100000];
    FILE* file = tmpfile();
    moku_sgf_write(t, file);
    rewind(file);
    size_t n = fread(text, 1, sizeof text - 1, file);
    fclose(file);
    size_t length = 0;
    for (size_t i = 0; i < n; i++) {
        if (text[i] != '\n') text[length++] = text[i];
    }
    text[length] = '\0';
    return text;
}

static bool is(const moku_tree* t, const char* expected) {
    bool ok = strcmp(written(t), expected) == 0;
    if (!ok) printf("%s\n", written(t));
    return ok;
}

// whether the file moku writes gives back the same positions, at the end of every line
static bool survives(const moku_tree* t) {
    char* text = strdup(written(t));
    moku_tree copy = parsed(text);
    free(text);
    bool ok = copy.n_nodes == t->n_nodes;
    const moku_node* a = t->root;
    const moku_node* b = copy.root;
    while (ok && a != NULL && b != NULL) {
        ok = memcmp(a->board.cells, b->board.cells, sizeof a->board.cells) == 0 && a->board.hash == b->board.hash
            && a->board.to_move == b->board.to_move;
        a = a->last_child;
        b = b->last_child;
    }
    ok = ok && a == NULL && b == NULL;
    moku_tree_free(&copy);
    return ok;
}

static int at(const moku_tree* t, const char* point) {
    return moku_board_point(&t->cursor->board, point[0] - 'a', point[1] - 'a');
}

// tests

static int test_stones(void) {
    mu_start();
    moku_tree t = parsed("(;SZ[9])");
    mu_check(moku_setup_stone(&t, at(&t, "cc"), MOKU_BLACK));
    mu_check(moku_setup_stone(&t, at(&t, "dd"), MOKU_WHITE));
    mu_check(moku_setup_stone(&t, at(&t, "ee"), MOKU_BLACK));
    mu_check(!moku_setup_stone(&t, at(&t, "ee"), MOKU_BLACK)); // it is there already
    mu_check(moku_setup_stone(&t, at(&t, "cc"), MOKU_EMPTY));
    mu_check(!moku_setup_stone(&t, at(&t, "aa"), MOKU_EMPTY));
    mu_check(moku_setup_stone(&t, at(&t, "dd"), MOKU_BLACK)); // over the other color
    mu_check(is(&t, "(;GM[1]FF[4]SZ[9]AB[dd][ee])") && survives(&t));
    while (moku_tree_undo(&t)) {}
    mu_check(is(&t, "(;GM[1]FF[4]SZ[9])") && t.root->board.hash == 0);
    while (moku_tree_redo(&t)) {}
    mu_check(is(&t, "(;GM[1]FF[4]SZ[9]AB[dd][ee])") && survives(&t));
    moku_tree_free(&t);
    mu_end();
}

// after a move, and with moves that follow, the game itself stays as it is
static int test_new_node(void) {
    mu_start();
    moku_tree t = parsed("(;SZ[9];B[aa];W[bb];B[cc])");
    moku_tree_forward(&t);
    const moku_node* move = t.cursor;
    mu_check(moku_setup_stone(&t, at(&t, "aa"), MOKU_EMPTY));
    mu_check(t.cursor->parent == move && t.cursor->color == MOKU_EMPTY && move->board.cells[at(&t, "aa")] == MOKU_BLACK);
    mu_check(t.cursor->board.to_move == MOKU_WHITE);
    mu_check(moku_setup_stone(&t, at(&t, "ee"), MOKU_WHITE)); // the same node now
    mu_check(t.cursor->parent == move);
    mu_check(is(&t, "(;GM[1]FF[4]SZ[9];B[aa](;W[bb];B[cc])(;AE[aa]AW[ee]))") && survives(&t));
    mu_check(moku_setup_stone(&t, at(&t, "aa"), MOKU_BLACK)); // back to how it was before
    mu_check(is(&t, "(;GM[1]FF[4]SZ[9];B[aa](;W[bb];B[cc])(;AW[ee]))") && survives(&t));

    moku_tree_play(&t, MOKU_WHITE, at(&t, "gg"));
    moku_tree_back(&t);
    mu_check(moku_setup_stone(&t, at(&t, "hh"), MOKU_BLACK)); // it has a move after it now
    mu_check(t.cursor->parent->parent == move && survives(&t));

    mu_check(moku_tree_undo(&t) && t.cursor->parent == move);
    mu_check(moku_tree_undo(&t) && moku_tree_undo(&t) && moku_tree_undo(&t) && moku_tree_undo(&t));
    mu_check(t.cursor == move && !moku_tree_undo(&t));
    mu_check(is(&t, "(;GM[1]FF[4]SZ[9];B[aa];W[bb];B[cc])"));
    moku_tree_free(&t);
    mu_end();
}

static int test_turn(void) {
    mu_start();
    moku_tree t = parsed("(;SZ[9];B[aa])");
    mu_check(!moku_setup_turn(&t, MOKU_BLACK));
    mu_check(moku_setup_turn(&t, MOKU_WHITE) && t.cursor != t.root); // the root has a move after it
    mu_check(is(&t, "(;GM[1]FF[4]SZ[9](;B[aa])(;PL[W]))") && survives(&t));
    mu_check(moku_setup_turn(&t, MOKU_BLACK));
    mu_check(moku_setup_stone(&t, at(&t, "bb"), MOKU_BLACK));
    mu_check(is(&t, "(;GM[1]FF[4]SZ[9](;B[aa])(;PL[B]AB[bb]))") && survives(&t));
    moku_tree_free(&t);

    // a point that was forbidden by ko is open for a new turn
    t = parsed("(;SZ[9]AB[ba][ab][bc]AW[ca][db][cc][bb];B[cb])");
    moku_tree_end(&t);
    mu_check(t.cursor->board.ko_point != MOKU_NO_POINT);
    mu_check(moku_setup_turn(&t, MOKU_BLACK) && t.cursor->board.ko_point == MOKU_NO_POINT);
    moku_tree_free(&t);
    mu_end();
}

static int test_read_marks(void) {
    mu_start();
    moku_tree t = parsed("(;SZ[9]TR[aa][bb:cc]TR[ii]SQ[dd]CR[ee]MA[ff]LB[gg:A][hh:long \\] label][ii:])");
    moku_marks m;
    moku_marks_read(&m, t.root);
    mu_check(m.shape[at(&t, "aa")] == MOKU_TRIANGLE && m.shape[at(&t, "ii")] == MOKU_TRIANGLE);
    mu_check(m.shape[at(&t, "bb")] == MOKU_TRIANGLE && m.shape[at(&t, "cb")] == MOKU_TRIANGLE);
    mu_check(m.shape[at(&t, "bc")] == MOKU_TRIANGLE && m.shape[at(&t, "ab")] == MOKU_NO_MARK);
    mu_check(m.shape[at(&t, "dd")] == MOKU_SQUARE && m.shape[at(&t, "ee")] == MOKU_CIRCLE);
    mu_check(m.shape[at(&t, "ff")] == MOKU_CROSS);
    mu_check(m.label[at(&t, "gg")] != NULL && strcmp(m.label[at(&t, "gg")], "A") == 0);
    mu_check(m.label[at(&t, "hh")] != NULL && m.label[at(&t, "ii")] == NULL);
    moku_tree_free(&t);

    // nonsense is left out
    t = parsed("(;SZ[9]TR[][a][zz][aj][AA][bb:][bb:zz][cc:aa]LB[][aa][aa:][zz:A][a:B])");
    moku_marks_read(&m, t.root);
    for (int p = 0; p < MOKU_BOARD_CELLS; p++) {
        mu_check(m.shape[p] == MOKU_NO_MARK && m.label[p] == NULL);
    }
    moku_tree_free(&t);
    mu_end();
}

static int test_marks(void) {
    mu_start();
    moku_tree t = parsed("(;SZ[9];B[aa]TR[bb:cb]C[hi])");
    moku_tree_end(&t);
    const moku_node* node = t.cursor;
    mu_check(moku_setup_mark(&t, at(&t, "bb"), MOKU_SQUARE)); // in place of the triangle
    mu_check(t.cursor == node && is(&t, "(;GM[1]FF[4]SZ[9];B[aa]TR[cb]C[hi]SQ[bb])"));
    mu_check(moku_setup_mark(&t, at(&t, "bb"), MOKU_SQUARE)); // twice removes it
    mu_check(is(&t, "(;GM[1]FF[4]SZ[9];B[aa]TR[cb]C[hi])"));
    mu_check(moku_setup_label(&t, at(&t, "cb"), false));
    mu_check(moku_setup_label(&t, at(&t, "dd"), false) && moku_setup_label(&t, at(&t, "ee"), true));
    mu_check(is(&t, "(;GM[1]FF[4]SZ[9];B[aa]C[hi]LB[cb:A][dd:B][ee:1])"));
    mu_check(moku_setup_label(&t, at(&t, "cb"), true)); // removes the letter that is there
    mu_check(moku_setup_label(&t, at(&t, "ff"), false)); // and A is free again
    mu_check(moku_setup_mark(&t, at(&t, "dd"), MOKU_CROSS));
    mu_check(is(&t, "(;GM[1]FF[4]SZ[9];B[aa]C[hi]LB[ee:1][ff:A]MA[dd])") && survives(&t));

    // undo leaves a comment written in between alone
    mu_check(moku_sgf_set_text(&t, t.cursor, "C", "new"));
    while (moku_tree_undo(&t)) {}
    mu_check(is(&t, "(;GM[1]FF[4]SZ[9];B[aa]TR[bb:cb]C[new])"));
    while (moku_tree_redo(&t)) {}
    mu_check(survives(&t) && strstr(written(&t), "LB[ee:1][ff:A]") != NULL && strstr(written(&t), "C[new]") != NULL);
    moku_tree_free(&t);

    // every letter in turn
    t = parsed("(;SZ[9])");
    int cells[81];
    for (int i = 0; i < 81; i++) cells[i] = moku_board_point(&t.root->board, i % 9, i / 9);
    for (int i = 0; i < 52; i++) mu_check(moku_setup_label(&t, cells[i], false));
    mu_check(!moku_setup_label(&t, cells[52], false) && moku_setup_label(&t, cells[52], true));
    moku_marks m;
    moku_marks_read(&m, t.root);
    mu_check(strcmp(m.label[cells[25]], "Z") == 0 && strcmp(m.label[cells[26]], "a") == 0 && strcmp(m.label[cells[51]], "z") == 0);
    moku_tree_free(&t);
    mu_end();
}

static int test_variations(void) {
    mu_start();
    moku_tree t = parsed("(;SZ[9];B[aa](;W[bb];B[cc](;W[dd])(;W[ee]))(;W[ff])(;W[gg]))");
    int version = t.version;
    mu_check(!moku_tree_reorder(&t, 1) && !moku_tree_promote(&t) && !moku_tree_delete(&t)); // nothing to do at the root
    mu_check(t.version == version && !moku_tree_undo(&t) && !moku_tree_redo(&t));

    // the second variation, down and up
    moku_tree_forward(&t);
    moku_node* first = t.cursor;
    t.cursor = first->first_child->next_sibling;
    moku_node* node = t.cursor;
    mu_check(moku_tree_reorder(&t, 1) && t.cursor == node && first->last_child == node && t.version != version);
    mu_check(is(&t, "(;GM[1]FF[4]SZ[9];B[aa](;W[bb];B[cc](;W[dd])(;W[ee]))(;W[gg])(;W[ff]))"));
    mu_check(!moku_tree_reorder(&t, 1)); // it is the last one
    mu_check(moku_tree_reorder(&t, -1) && moku_tree_reorder(&t, -1) && !moku_tree_reorder(&t, -1));
    mu_check(is(&t, "(;GM[1]FF[4]SZ[9];B[aa](;W[ff])(;W[bb];B[cc](;W[dd])(;W[ee]))(;W[gg]))"));

    // from the middle of a line, its nearest branch is what moves
    t.cursor = first->first_child->next_sibling->first_child;
    mu_check(moku_tree_reorder(&t, -1));
    mu_check(is(&t, "(;GM[1]FF[4]SZ[9];B[aa](;W[bb];B[cc](;W[dd])(;W[ee]))(;W[ff])(;W[gg]))"));
    mu_check(moku_tree_reorder(&t, 1));

    // the main line goes through every branch on the way, as one change
    t.cursor = t.cursor->last_child;
    mu_check(moku_tree_promote(&t) && !moku_tree_promote(&t));
    mu_check(is(&t, "(;GM[1]FF[4]SZ[9];B[aa](;W[bb];B[cc](;W[ee])(;W[dd]))(;W[ff])(;W[gg]))"));
    mu_check(moku_tree_undo(&t));
    mu_check(is(&t, "(;GM[1]FF[4]SZ[9];B[aa](;W[ff])(;W[bb];B[cc](;W[dd])(;W[ee]))(;W[gg]))"));
    mu_check(moku_tree_redo(&t) && !moku_tree_redo(&t));

    // deleting takes everything that follows along, and undo brings it all back
    t.cursor = first->first_child;
    mu_check(t.n_nodes == 8 && moku_tree_delete(&t) && t.n_nodes == 4 && t.cursor == first);
    mu_check(is(&t, "(;GM[1]FF[4]SZ[9];B[aa](;W[ff])(;W[gg]))"));
    mu_check(moku_tree_undo(&t) && t.n_nodes == 8 && t.cursor == first->first_child);
    mu_check(moku_tree_redo(&t) && t.cursor == first);

    // a new change after undo takes the place of what was undone
    mu_check(moku_tree_undo(&t) && moku_setup_mark(&t, at(&t, "ii"), MOKU_CIRCLE) && !moku_tree_redo(&t));

    // going to a move that is there already is not a change
    t.cursor = t.root;
    t.changed = false;
    mu_check(moku_tree_play(&t, MOKU_BLACK, at(&t, "aa")) && !t.changed);
    mu_check(moku_tree_undo(&t) && strstr(written(&t), "CR[ii]") == NULL && t.changed);
    moku_tree_free(&t);
    mu_check(t.root == NULL && t.changes == NULL && !moku_tree_undo(&t));
    mu_end();
}

// a property that a file repeats is read as one
static int test_repeated(void) {
    mu_start();
    moku_tree t = parsed("(;SZ[9]AB[aa]AB[bb]TR[aa]AB[cc][dd]TR[bb])");
    mu_check(is(&t, "(;GM[1]FF[4]SZ[9]AB[aa][bb][cc][dd]TR[aa][bb])"));
    mu_check(moku_setup_stone(&t, at(&t, "bb"), MOKU_EMPTY) && moku_setup_mark(&t, at(&t, "bb"), MOKU_TRIANGLE));
    mu_check(is(&t, "(;GM[1]FF[4]SZ[9]AB[aa][cc][dd]TR[aa])") && survives(&t));
    moku_tree_free(&t);
    mu_end();
}

// what katago said is dropped where it no longer holds
static int test_analysis(void) {
    mu_start();
    moku_tree t = parsed("(;SZ[9](;B[aa])(;B[bb]))");
    moku_analysis* said = (moku_analysis*)&t; // only compared, never read
    t.root->analysis = said;
    moku_node* a = t.root->first_child;
    a->analysis = said;
    a->next_sibling->analysis = said;
    t.cursor = a;
    mu_check(moku_setup_mark(&t, at(&t, "cc"), MOKU_CROSS) && a->analysis == said); // a mark changes nothing
    mu_check(moku_setup_stone(&t, at(&t, "cc"), MOKU_BLACK) && a->analysis == said && t.cursor->analysis == NULL);
    t.cursor->analysis = said;
    mu_check(moku_setup_stone(&t, at(&t, "dd"), MOKU_BLACK) && t.cursor->analysis == NULL);
    t.cursor->analysis = said;
    mu_check(moku_tree_undo(&t) && t.cursor->analysis == NULL);

    // every position, with the ones that were deleted
    t.cursor = a;
    mu_check(moku_tree_delete(&t));
    int version = t.version;
    moku_tree_forget_analysis(&t);
    mu_check(t.root->analysis == NULL && a->analysis == NULL && t.root->first_child->analysis == NULL && t.version != version);
    moku_tree_free(&t);
    mu_end();
}

// random edits, where undoing everything has to give back the start and redoing it the end
static int test_random(void) {
    mu_start();
    unsigned int seed = 5;
    for (int round = 0; round < 150; round++) {
        moku_tree t = parsed("(;SZ[5]AB[aa]TR[ab](;B[bb];W[cc](;B[dd])(;B[de];AW[ee]))(;B[ca]C[x]))");
        char* start = strdup(written(&t));
        char* states[60];
        int n = 0;
        for (int i = 0; i < 60; i++) {
            seed = seed * 1103515245u + 12345u;
            unsigned int r = seed >> 16;
            int p = moku_board_point(&t.root->board, (int)(r >> 4) % 5, (int)(r >> 7) % 5);
            bool done = false;
            switch (r % 13) {
                case 0: done = moku_setup_stone(&t, p, (int)(r >> 10) % 3); break;
                case 1: done = moku_setup_turn(&t, 1 + (int)(r >> 10) % 2); break;
                case 2: done = moku_setup_mark(&t, p, 1 + (int)(r >> 10) % 4); break;
                case 3: done = moku_setup_label(&t, p, r & 0x400); break;
                case 4: { int before = t.n_nodes; moku_tree_play(&t, t.cursor->board.to_move, p); done = t.n_nodes != before; break; }
                case 5: { int before = t.n_nodes; moku_tree_pass(&t); done = t.n_nodes != before; break; }
                case 6: done = moku_tree_reorder(&t, (r & 0x400) ? 1 : -1); break;
                case 7: done = moku_tree_promote(&t); break;
                case 8: done = moku_tree_delete(&t); break;
                case 9: moku_tree_back(&t); break;
                case 10: moku_tree_next(&t); break;
                default: moku_tree_forward(&t); break;
            }
            if (done) states[n++] = strdup(written(&t));
        }
        mu_check(survives(&t));
        // each step back and forward goes through the same states
        for (int i = n - 1; i >= 0; i--) {
            mu_check(moku_tree_undo(&t));
            mu_check(strcmp(written(&t), (i > 0) ? states[i - 1] : start) == 0);
        }
        mu_check(!moku_tree_undo(&t));
        for (int i = 0; i < n; i++) {
            mu_check(moku_tree_redo(&t));
            mu_check(strcmp(written(&t), states[i]) == 0);
        }
        mu_check(!moku_tree_redo(&t) && survives(&t));
        for (int i = 0; i < n; i++) free(states[i]);
        free(start);
        moku_tree_free(&t);
    }
    mu_end();
}

int main(void) {
    int failed = 0;
    failed += mu_run(test_stones);
    failed += mu_run(test_new_node);
    failed += mu_run(test_turn);
    failed += mu_run(test_read_marks);
    failed += mu_run(test_marks);
    failed += mu_run(test_variations);
    failed += mu_run(test_repeated);
    failed += mu_run(test_analysis);
    failed += mu_run(test_random);
    return failed != 0;
}
