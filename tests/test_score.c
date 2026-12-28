// score tests
#include "../src/score.h"
#include "../src/sgf.h"
#include "miniunit.h"

#include <stdlib.h>
#include <string.h>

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

// what katago would say when every point of row is as good as owner, and so on down the board
static void set_owner(moku_node* node, moku_analysis* a, const float* rows) {
    *a = (moku_analysis){ 0 };
    const moku_board* b = &node->board;
    for (int p = 0; p < b->stride * b->stride; p++) {
        if (b->cells[p] != MOKU_BORDER) a->owner[p] = rows[p / b->stride - 1];
    }
    node->analysis = a;
}

static bool counts(moku_score* s, const moku_tree* t, const char* expected) {
    moku_score_update(s, t);
    bool ok = s->node != NULL && strcmp(moku_score_result(s), expected) == 0;
    if (!ok) printf("%s instead of %s\n", moku_score_result(s), expected);
    return ok;
}

// 5x5 with a black wall on row 2, a white one on row 4, and rows 1, 3, and 5 empty
#define WALLS "AB[ab][bb][cb][db][eb]AW[ad][bd][cd][dd][ed]"

// tests

static int test_territory(void) {
    mu_start();
    moku_tree t = parsed("(;SZ[5]KM[0.5]RU[Japanese]" WALLS ")");
    moku_score s;
    moku_score_start(&s, &t);
    mu_check(counts(&s, &t, "W+0.5")); // territory without katago
    mu_check(s.territory[MOKU_BLACK] == 5 && s.territory[MOKU_WHITE] == 5 && s.stones[MOKU_BLACK] == 5); // numbers
    mu_check(s.owner[moku_board_point(&t.root->board, 2, 2)] == MOKU_EMPTY); // the row both touch is nobody's

    // a dead stone is worth its point and a capture
    int dead = moku_board_point(&t.root->board, 1, 0);
    moku_tree_free(&t);
    t = parsed("(;SZ[5]KM[0]RU[Japanese]" WALLS "AW[ba])");
    moku_score_start(&s, &t);
    mu_check(counts(&s, &t, "W+5")); // alive, it spoils the area
    moku_score_switch(&s, dead);
    mu_check(counts(&s, &t, "B+1")); // dead, it is two points
    mu_check(s.captures[MOKU_BLACK] == 1 && s.stones[MOKU_WHITE] == 5); // captured
    moku_score_switch(&s, dead);
    mu_check(counts(&s, &t, "W+5")); // alive again
    moku_tree_free(&t);
    mu_end();
}

static int test_area(void) {
    mu_start();
    moku_tree t = parsed("(;SZ[5]KM[0]RU[Chinese]" WALLS "AW[ba])");
    moku_score s;
    moku_score_start(&s, &t);
    moku_score_update(&s, &t);
    moku_score_switch(&s, moku_board_point(&t.root->board, 1, 0));
    mu_check(counts(&s, &t, "0")); // captures don't count, so it is even
    moku_tree_free(&t);

    // a stone that was captured in the game
    t = parsed("(;SZ[5]KM[0]RU[Japanese]AW[aa]AB[ba];B[ab])");
    moku_tree_end(&t);
    moku_score_start(&s, &t);
    mu_check(counts(&s, &t, "B+24")); // the whole board and a capture
    moku_tree_free(&t);
    t = parsed("(;SZ[5]KM[0]RU[Chinese]AW[aa]AB[ba];B[ab])");
    moku_tree_end(&t);
    moku_score_start(&s, &t);
    mu_check(counts(&s, &t, "B+25")); // only the board
    moku_tree_free(&t);
    mu_end();
}

static int test_handicap(void) {
    mu_start();
    static const char* const rules[] = { "Japanese", "Chinese", "Korean", "AGA", "New Zealand", "Tromp-Taylor" };
    static const double bonus[] = { 0.5, 3.5, 0.5, 2.5, 0.5, 0.5 };
    for (int i = 0; i < 6; i++) {
        char text[128];
        snprintf(text, sizeof(text), "(;SZ[9]KM[0.5]RU[%s]AB[cc][gg][gc];W[cg])", rules[i]);
        moku_tree t = parsed(text);
        moku_tree_end(&t);
        moku_score s;
        moku_score_start(&s, &t);
        moku_score_update(&s, &t);
        mu_check(s.bonus == bonus[i]); // three stones
        moku_tree_free(&t);
    }

    moku_tree t = parsed("(;SZ[5]KM[0]RU[Chinese]" WALLS ")");
    moku_score s;
    moku_score_start(&s, &t);
    moku_score_update(&s, &t);
    mu_check(s.bonus == 0.0); // a position with white stones is no handicap
    moku_tree_free(&t);
    mu_end();
}

static int test_katago(void) {
    mu_start();
    moku_tree t = parsed("(;SZ[5]KM[0]RU[Japanese]" WALLS "AW[ba])");
    moku_analysis a;
    moku_score s;
    moku_score_start(&s, &t);
    set_owner(t.root, &a, (float[]){ 0.9f, 0.9f, 0.1f, -0.9f, -0.9f });
    mu_check(counts(&s, &t, "B+1")); // finds the dead stone
    set_owner(t.root, &a, (float[]){ 0.9f, 0.9f, 0.8f, -0.9f, -0.9f });
    mu_check(counts(&s, &t, "B+6")); // gives a point both touch to one
    s.final = true;
    mu_check(counts(&s, &t, "B+1")); // but not in the end
    s.final = false;
    set_owner(t.root, &a, (float[]){ 0.2f, 0.9f, 0.1f, -0.9f, -0.9f });
    mu_check(counts(&s, &t, "W+5")); // an unclear stone lives, and its area is nobody's
    set_owner(t.root, &a, (float[]){ 0.9f, 0.9f, 0.1f, -0.9f, -0.2f });
    mu_check(counts(&s, &t, "B+6")); // an area with one color can be nobody's too

    moku_score_switch(&s, moku_board_point(&t.root->board, 0, 4));
    mu_check(counts(&s, &t, "B+1")); // until it is clicked
    set_owner(t.root, &a, (float[]){ -0.9f, -0.9f, -0.9f, -0.9f, -0.9f });
    mu_check(counts(&s, &t, "B+1")); // and then katago leaves it alone
    moku_score_switch(&s, moku_board_point(&t.root->board, 0, 0));
    mu_check(counts(&s, &t, "W+4")); // the whole area goes, but the stone in it is still a capture
    moku_score_switch(&s, moku_board_point(&t.root->board, 4, 0));
    mu_check(counts(&s, &t, "B+1")); // and comes back from its other end

    moku_score_start(&s, &t);
    set_owner(t.root, &a, (float[]){ 0.9f, 0.9f, 0.1f, -0.9f, -0.9f });
    mu_check(counts(&s, &t, "B+1"));
    moku_score_switch(&s, moku_board_point(&t.root->board, 1, 0));
    mu_check(counts(&s, &t, "W+5")); // katago's word on the area goes with the group it was wrong about

    set_owner(t.root, &a, (float[]){ -0.9f, -0.9f, -0.9f, -0.9f, -0.9f });
    moku_score_start(&s, &t);
    mu_check(counts(&s, &t, "W+24")); // starting again asks katago
    moku_tree_free(&t);
    mu_end();
}

static int test_position(void) {
    mu_start();
    moku_tree t = parsed("(;SZ[5]KM[0]RU[Japanese]" WALLS "AW[ba])");
    moku_analysis a;
    set_owner(t.root, &a, (float[]){ 0.9f, 0.9f, 0.1f, -0.9f, -0.9f });
    moku_tree_pass(&t);
    moku_tree_pass(&t);
    moku_score s;
    moku_score_start(&s, &t);
    mu_check(counts(&s, &t, "B+1")); // uses what katago said before the passes
    moku_tree_back(&t);
    moku_score_update(&s, &t);
    mu_check(s.node == NULL); // stops on another move
    moku_score_update(&s, &t);
    mu_check(s.node == NULL); // and stays stopped

    moku_score_start(&s, &t);
    mu_check(counts(&s, &t, "B+1")); // counts here too
    moku_tree_forward(&t);
    moku_tree_delete(&t);
    moku_score_update(&s, &t);
    mu_check(s.node == NULL); // stops when the game changes
    moku_tree_free(&t);
    mu_end();
}

static int test_final(void) {
    mu_start();
    static const struct {
        const char* text;
        bool end; // whether to count at the end instead of the start
        bool final;
    } games[] = {
        { "(;SZ[5];B[aa];W[bb])", true, false },
        { "(;SZ[5];B[aa];W[bb];B[])", true, false },
        { "(;SZ[5];B[aa];W[bb];B[];W[])", true, true },
        { "(;SZ[5]RE[W+0.5];B[aa];W[bb])", true, true },
        { "(;SZ[5]RE[W+0.5];B[aa];W[bb])", false, false },
        { "(;SZ[5]RE[B+12];B[aa];W[bb])", true, true },
        { "(;SZ[5]RE[0];B[aa];W[bb])", true, true },
        { "(;SZ[5]RE[Draw];B[aa];W[bb])", true, true },
        { "(;SZ[5]RE[B+R];B[aa];W[bb])", true, false },
        { "(;SZ[5]RE[W+Time];B[aa];W[bb])", true, false },
        { "(;SZ[5]RE[B+];B[aa];W[bb])", true, false },
        { "(;SZ[5]RE[B];B[aa];W[bb])", true, false },
        { "(;SZ[5]RE[?];B[aa];W[bb])", true, false },
        { "(;SZ[5]RE[];B[aa];W[bb])", true, false }
    };
    for (size_t i = 0; i < sizeof(games) / sizeof(games[0]); i++) {
        moku_tree t = parsed(games[i].text);
        if (games[i].end) moku_tree_end(&t);
        moku_score s;
        moku_score_start(&s, &t);
        mu_check(s.final == games[i].final);
        moku_tree_free(&t);
    }
    mu_end();
}

static int test_recorded(void) {
    mu_start();
    static const char* const games[][2] = {
        { "(;SZ[5]RE[W+82.5])", "W+82.5" }, { "(;SZ[5]RE[B+12])", "B+12" }, { "(;SZ[5]RE[W+3.50 (counted)])", "W+3.5" },
        { "(;SZ[5]RE[0])", "Draw" }, { "(;SZ[5]RE[Draw])", "Draw" }, { "(;SZ[5]RE[B+R])", NULL }, { "(;SZ[5]RE[B+])", NULL },
        { "(;SZ[5]RE[])", NULL }, { "(;SZ[5])", NULL }
    };
    for (size_t i = 0; i < sizeof(games) / sizeof(games[0]); i++) {
        moku_tree t = parsed(games[i][0]);
        const char* recorded = moku_score_recorded(&t);
        mu_check((recorded == NULL) == (games[i][1] == NULL));
        mu_check(recorded == NULL || strcmp(recorded, games[i][1]) == 0);
        moku_tree_free(&t);
    }
    mu_end();
}

int main(void) {
    int failed = 0;
    failed += mu_run(test_territory);
    failed += mu_run(test_area);
    failed += mu_run(test_handicap);
    failed += mu_run(test_katago);
    failed += mu_run(test_position);
    failed += mu_run(test_final);
    failed += mu_run(test_recorded);
    return failed != 0;
}
