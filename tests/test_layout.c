// layout tests
#include "../src/layout.h"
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

// draws a layout with one letter per move, the column it was played in, so the rows can be compared as text
static bool looks_like(const char* game, const char* expected) {
    moku_tree t = parsed(game);
    moku_layout l = { 0 };
    char text[1000] = "";
    size_t n = 0;
    if (moku_layout_make(&l, &t)) {
        for (int row = 0; row < l.n_rows; row++) {
            for (int col = 0; col < l.n_cols; col++) {
                const moku_node* node = moku_layout_at(&l, col, row);
                text[n++] = (node == NULL) ? ' ' : (node->point == MOKU_NO_POINT) ? '.' : (char)('a' + node->point % node->board.stride - 1);
            }
            while (n > 0 && text[n - 1] == ' ') n--;
            text[n++] = '/';
        }
        text[n] = '\0';
    }
    bool ok = strcmp(text, expected) == 0;
    if (!ok) printf("%s\n", text);
    moku_layout_free(&l);
    moku_tree_free(&t);
    return ok;
}

// whether every node is where it should be: once, after its parent, and with a clear line down from the parent
static bool sound(const moku_layout* l, const moku_tree* t) {
    if (l->n_nodes != t->n_nodes) return false;
    char* taken = calloc((size_t)(l->n_rows * l->n_cols), 1);
    bool ok = true;
    for (int i = 0; i < l->n_chains; i++) {
        const moku_chain* chain = &l->chains[i];
        for (int j = 0; j < chain->n; j++) {
            int cell = chain->row * l->n_cols + chain->col + j;
            ok = ok && chain->row < l->n_rows && chain->col + j < l->n_cols && !taken[cell];
            if (ok) taken[cell] = 1;
            const moku_node* before = moku_layout_at(l, chain->col + j - 1, (j == 0) ? chain->from_row : chain->row);
            ok = ok && before == l->nodes[chain->start + j]->parent;
        }
    }
    for (int i = 0; ok && i < l->n_chains; i++) {
        const moku_chain* chain = &l->chains[i];
        for (int row = chain->from_row + 1; chain->from_row >= 0 && row < chain->row; row++) {
            ok = ok && !taken[row * l->n_cols + chain->col - 1];
        }
    }
    free(taken);
    return ok;
}

// tests

static int test_rows(void) {
    mu_start();
    mu_check(looks_like("(;SZ[9])", "./"));
    mu_check(looks_like("(;SZ[9];B[aa];W[bb];B[cc])", ".abc/"));
    mu_check(looks_like("(;SZ[9];B[aa](;W[bb];B[cc])(;W[dd]))", ".abc/  d/"));
    mu_check(looks_like("(;SZ[9];B[aa](;W[bb];B[cc])(;W[dd])(;W[ee];B[ff];W[gg]))", ".abc/  d/  efg/"));

    // a later variation goes higher, and an earlier one below it when they would meet
    mu_check(looks_like("(;SZ[9];B[aa](;W[bb](;B[cc])(;B[dd]))(;W[ee];B[ff]))", ".abc/   d/  ef/"));
    // a short one fits before a later one on the same row
    mu_check(looks_like("(;SZ[9](;B[aa];W[bb];B[cc];W[dd](;B[ee])(;B[ff]))(;B[gg]))", ".abcde/ g   f/"));
    // a variation inside a variation
    mu_check(looks_like("(;SZ[9](;B[aa])(;B[bb](;W[cc])(;W[dd])))", ".a/ bc/  d/"));
    mu_end();
}

static int test_find(void) {
    mu_start();
    moku_tree t = parsed("(;SZ[9];B[aa](;W[bb];B[cc])(;W[dd];B[ee]))");
    moku_layout l = { 0 };
    mu_check(moku_layout_at(&l, 0, 0) == NULL);
    mu_check(moku_layout_make(&l, &t));
    int col;
    int row;
    const moku_node* last = t.root->first_child->last_child->first_child;
    mu_check(moku_layout_find(&l, last, &col, &row) && col == 3 && row == 1);
    mu_check(moku_layout_at(&l, 3, 1) == last && moku_layout_at(&l, 0, 0) == t.root);
    mu_check(moku_layout_at(&l, 1, 1) == NULL && moku_layout_at(&l, 4, 0) == NULL);
    mu_check(moku_layout_at(&l, -1, 0) == NULL && moku_layout_at(&l, 0, -1) == NULL && moku_layout_at(&l, 0, 2) == NULL);
    mu_check(!moku_layout_find(&l, NULL, &col, &row));

    // a new move needs a new layout
    moku_tree_end(&t);
    moku_tree_pass(&t);
    mu_check(l.n_nodes != t.n_nodes && moku_layout_make(&l, &t) && l.n_nodes == t.n_nodes && l.n_cols == 5);
    moku_layout_free(&l);
    mu_check(l.nodes == NULL && l.n_nodes == 0);
    moku_tree_free(&t);
    mu_end();
}

// random trees, where every rule has to hold
static int test_random(void) {
    mu_start();
    unsigned int seed = 1;
    for (int i = 0; i < 300; i++) {
        moku_tree t = parsed("(;SZ[9])");
        moku_board empty = t.root->board;
        for (int j = 0; j < i; j++) {
            seed = seed * 1103515245u + 12345u;
            unsigned int steps = (seed >> 16) % 8;
            if ((seed >> 20) % 4 == 0) {
                while (steps-- > 0) moku_tree_back(&t);
            }
            moku_tree_append(&t, MOKU_BLACK, moku_board_point(&empty, j % 9, 0), &empty);
        }
        moku_layout l = { 0 };
        mu_check(moku_layout_make(&l, &t) && sound(&l, &t));
        moku_layout_free(&l);
        moku_tree_free(&t);
    }
    mu_end();
}

int main(void) {
    int failed = 0;
    failed += mu_run(test_rows);
    failed += mu_run(test_find);
    failed += mu_run(test_random);
    return failed != 0;
}
