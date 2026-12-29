// tests for playing a puzzle
#include "../src/puzzle.h"
#include "../src/sgf.h"
#include "miniunit.h"

#include <string.h>

// black to play in a corner: bb is right, and then white has two answers; ec is wrong and gets punished
#define LINES "(;SZ[5]AW[ba][ab]AB[ca][cb][ac]C[Black to play](;B[bb];W[de](;B[dd]C[Correct.])(;B[ee]))(;B[ec];W[bb]C[Incorrect, and not correct either]))"

// helpers

static int at(const moku_puzzle* p, const char* text) {
    return moku_sgf_point(&p->start->board, text);
}

// makes every move that is due
static void wait(moku_puzzle* p, double* now) {
    for (int i = 0; i < 50; i++) moku_puzzle_update(p, *now += 1.0);
}

// tests

static int test_solve(void) {
    mu_start();
    moku_puzzle p;
    double now = 0.0;
    mu_check(moku_puzzle_open(&p, LINES) && p.marked && p.color == MOKU_BLACK && p.state == MOKU_PUZZLE_ASKING);
    mu_check(!moku_puzzle_play(&p, at(&p, "ba"), now)); // there is a stone
    mu_check(moku_puzzle_play(&p, at(&p, "bb"), now) && p.state == MOKU_PUZZLE_ASKING);
    mu_check(!moku_puzzle_can_play(&p, at(&p, "dd"))); // it is white's turn
    mu_check(!moku_puzzle_update(&p, now) && moku_puzzle_update(&p, now + 1.0) && p.tree.cursor->point == at(&p, "de"));
    mu_check(moku_puzzle_play(&p, at(&p, "dd"), now) && p.state == MOKU_PUZZLE_SOLVED && !p.missed);
    wait(&p, &now);
    mu_check(p.state == MOKU_PUZZLE_SOLVED);
    moku_puzzle_retry(&p);
    mu_check(p.tree.cursor == p.start && p.state == MOKU_PUZZLE_ASKING);
    moku_puzzle_close(&p);
    mu_end();
}

static int test_wrong(void) {
    mu_start();
    moku_puzzle p;
    double now = 0.0;
    mu_check(moku_puzzle_open(&p, LINES));
    mu_check(moku_puzzle_play(&p, at(&p, "ec"), now) && p.state == MOKU_PUZZLE_WRONG && p.missed);
    wait(&p, &now);
    mu_check(p.tree.cursor->point == at(&p, "bb") && p.tree.cursor->color == MOKU_WHITE && p.state == MOKU_PUZZLE_WRONG);
    moku_puzzle_retry(&p);
    mu_check(p.tree.cursor == p.start && p.state == MOKU_PUZZLE_ASKING);

    // one that the file doesn't have, twice, and one after a right move, which only that is taken back
    for (int i = 0; i < 2; i++) {
        mu_check(moku_puzzle_play(&p, at(&p, "ed"), now) && p.state == MOKU_PUZZLE_WRONG && p.next == 0.0);
        moku_puzzle_retry(&p);
    }
    mu_check(moku_puzzle_play(&p, at(&p, "bb"), now));
    wait(&p, &now);
    mu_check(moku_puzzle_play(&p, at(&p, "ee"), now) && p.state == MOKU_PUZZLE_WRONG);
    moku_puzzle_retry(&p);
    mu_check(p.tree.cursor->point == at(&p, "de") && p.state == MOKU_PUZZLE_ASKING);
    moku_puzzle_close(&p);
    mu_end();
}

static int test_show(void) {
    mu_start();
    moku_puzzle p;
    double now = 0.0;
    mu_check(moku_puzzle_open(&p, LINES));
    mu_check(moku_puzzle_play(&p, at(&p, "ee"), now));
    moku_puzzle_show(&p, now);
    mu_check(p.tree.cursor == p.start && p.state == MOKU_PUZZLE_SHOWING && !moku_puzzle_can_play(&p, at(&p, "bb")));
    wait(&p, &now);
    mu_check(p.state == MOKU_PUZZLE_SHOWN && p.tree.cursor->point == at(&p, "dd") && p.missed);

    // while a move is about to be answered
    moku_puzzle_retry(&p);
    mu_check(moku_puzzle_play(&p, at(&p, "bb"), now));
    moku_puzzle_show(&p, now);
    wait(&p, &now);
    mu_check(p.state == MOKU_PUZZLE_SHOWN && p.tree.cursor->point == at(&p, "dd"));
    moku_puzzle_close(&p);
    mu_end();
}

// ways to mark the solution, and files that don't
static int test_marks(void) {
    mu_start();
    const struct {
        const char* text;
        bool opens;
        bool marked;
        bool right; // whether bb is
    } files[] = {
        { "(;SZ[5](;B[aa])(;B[bb]C[RIGHT]))", true, true, true },
        { "(;SZ[5](;B[aa])(;B[bb]TE[1]))", true, true, true },
        { "(;SZ[5](;B[aa])(;B[bb]C[That is correct!]))", true, true, true },
        { "(;SZ[5](;B[aa]C[correct])(;B[bb]C[not correct]))", true, true, false },
        { "(;SZ[5](;B[aa]C[Correct])(;B[bb]C[BRIGHT, incorrectly]))", true, true, false },
        { "(;SZ[5]C[Which is correct?](;B[bb])(;B[aa]))", true, false, true },
        { "(;SZ[5](;B[aa])(;B[bb]))", true, false, false },
        { "(;SZ[5];AB[aa];W[bb])", true, false, true },
        { "(;SZ[5]AB[aa])", false, false, false },
        { "(;SZ[5]AB[zz];B[aa])", false, false, false },
        { "", false, false, false },
    };
    for (size_t i = 0; i < sizeof(files) / sizeof(files[0]); i++) {
        moku_puzzle p;
        mu_check(moku_puzzle_open(&p, files[i].text) == files[i].opens);
        if (!files[i].opens) {
            mu_check(p.start == NULL);
            continue;
        }
        mu_check(p.marked == files[i].marked && moku_puzzle_play(&p, at(&p, "bb"), 0.0));
        mu_check((p.state == MOKU_PUZZLE_SOLVED) == files[i].right);
        moku_puzzle_close(&p);
    }
    mu_end();
}

// the same puzzle in all 8 ways
static int test_turned(void) {
    mu_start();
    const char* text = "(;SZ[5]C[Black at [aa\\] is AB[aa\\]]AB[aa][ba]\n[ab]AW[ca]LB[ca:aa][ea:x]TR[cb];B[bb];W[];B[dc]TE[1];W[tt])(;SZ[9]AB[aa])";
    moku_puzzle p, q;
    mu_check(moku_puzzle_open(&p, text));
    for (int way = 0; way < 8; way++) {
        mu_check(moku_puzzle_open_turned(&q, text, way) && q.start->board.n == 5);
        const moku_node* a = p.start;
        const moku_node* b = q.start;
        for (; a != NULL && b != NULL; a = a->first_child, b = b->first_child) {
            for (int i = 0; i < 25; i++) {
                int col = (way & 1) ? 4 - i % 5 : i % 5;
                int row = (way & 2) ? 4 - i / 5 : i / 5;
                int to = (way & 4) ? moku_board_point(&b->board, row, col) : moku_board_point(&b->board, col, row);
                mu_check(a->board.cells[moku_board_point(&a->board, i % 5, i / 5)] == b->board.cells[to]);
            }
        }
        mu_check(a == NULL && b == NULL && strcmp(moku_tree_prop(q.start, "C")->values->text, moku_tree_prop(p.start, "C")->values->text) == 0);
        mu_check(strcmp(moku_tree_prop(q.start, "LB")->values->text + 2, ":aa") == 0);
        mu_check((moku_puzzle_key(&q) == moku_puzzle_key(&p)) == (way == 0));
        moku_puzzle_close(&q);
    }
    moku_puzzle_close(&p);

    // these stay as they are
    mu_check(moku_puzzle_open_turned(&q, "(;SZ[5]AB[aa:bb];W[cc])", 3) && q.start->board.cells[moku_board_point(&q.start->board, 0, 0)] == MOKU_BLACK);
    moku_puzzle_close(&q);
    mu_check(!moku_puzzle_open_turned(&q, "(;SZ[5])", 3) && !moku_puzzle_open_turned(&q, "", 1));
    mu_end();
}

int main(void) {
    int failed = 0;
    failed += mu_run(test_solve);
    failed += mu_run(test_wrong);
    failed += mu_run(test_show);
    failed += mu_run(test_marks);
    failed += mu_run(test_turned);
    return failed != 0;
}
