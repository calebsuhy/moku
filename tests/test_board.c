// --- board model tests ---
#include "../src/board.h"
#include "miniunit.h"

// --- helpers ---

// sets up an n x n board from a diagram, row 0 at the top: X black, O white, . empty
// every group in the diagram must have a liberty, so loading captures nothing
static void load(moku_board* b, int n, const char* rows[]) {
    moku_board_init(b, n);
    for (int row = 0; row < n; row++) {
        for (int col = 0; col < n; col++) {
            int p = moku_board_point(b, col, row);
            if (rows[row][col] == 'X') moku_board_play(b, MOKU_BLACK, p);
            if (rows[row][col] == 'O') moku_board_play(b, MOKU_WHITE, p);
        }
    }
    b->to_move = MOKU_BLACK; // loading leaves whoever moved last; tests start from black
}

// whether every point of b matches the diagram
static int matches(const moku_board* b, const char* rows[]) {
    for (int row = 0; row < b->n; row++) {
        for (int col = 0; col < b->n; col++) {
            int cell = b->cells[moku_board_point(b, col, row)];
            char want = rows[row][col];
            int expected = (want == 'X') ? MOKU_BLACK : (want == 'O') ? MOKU_WHITE : MOKU_EMPTY;
            if (cell != expected) return 0;
        }
    }
    return 1;
}

// short name for a point
static int at(const moku_board* b, int col, int row) { 
    return moku_board_point(b, col, row);
}

// --- setup ---
static int test_init(void) {
    mu_start();
    moku_board b;
    moku_board_init(&b, 5);
    mu_check(b.n == 5 && b.stride == 7);
    mu_check(b.to_move == MOKU_BLACK);
    mu_check(b.ko_point == MOKU_NO_POINT);
    mu_check(b.captures[MOKU_BLACK] == 0 && b.captures[MOKU_WHITE] == 0);
    mu_check(b.hash == 0); // no stones
    for (int row = 0; row < 5; row++) {
        for (int col = 0; col < 5; col++) {
            mu_check(b.cells[at(&b, col, row)] == MOKU_EMPTY);
        }
    }
    for (int i = 0; i < 7; i++) {
        mu_check(b.cells[i] == MOKU_BORDER);         // top ring row
        mu_check(b.cells[6 * 7 + i] == MOKU_BORDER); // bottom ring row
        mu_check(b.cells[i * 7] == MOKU_BORDER);     // left ring column
        mu_check(b.cells[i * 7 + 6] == MOKU_BORDER); // right ring column
    }
    mu_end();
}

static int test_point(void) {
    mu_start();
    moku_board b;
    moku_board_init(&b, 5);
    mu_check(moku_board_point(&b, 0, 0) == 8);  // one ring row of 7, then one ring cell
    mu_check(moku_board_point(&b, 4, 0) == 12);
    mu_check(moku_board_point(&b, 0, 1) == 15); // one stride further down
    mu_check(moku_board_point(&b, 4, 4) == 40);
    moku_board_init(&b, 19);
    mu_check(moku_board_point(&b, 18, 18) == 19 * 21 + 19); // last cell before the bottom ring
    mu_end();
}

// --- groups and liberties ---
static int test_group(void) {
    mu_start();
    const char* pos[] = {
        "XX...",
        "XO...",
        "O....",
        ".....",
        ".....",
    };
    moku_board b;
    load(&b, 5, pos);
    int stones[MOKU_BOARD_CELLS];
    int n_stones = 0;
    mu_check(moku_board_group(&b, at(&b, 0, 0), stones, &n_stones) == 1); // only (2,0) is free
    mu_check(n_stones == 3);
    mu_check(moku_board_group(&b, at(&b, 1, 1), stones, &n_stones) == 2); // (2,1) and (1,2)
    mu_check(n_stones == 1);

    const char* shared[] = {
        "XX...",
        "X....",
        ".....",
        ".....",
        ".....",
    };
    load(&b, 5, shared);
    mu_check(moku_board_group(&b, at(&b, 1, 0), stones, &n_stones) == 3); // (1,1) touches two stones, counted once
    mu_check(n_stones == 3);
    mu_end();
}

// --- legal and illegal points ---
static int test_occupied_and_off_board(void) {
    mu_start();
    moku_board b;
    moku_board_init(&b, 5);
    int p = at(&b, 2, 2);
    mu_check(moku_board_play(&b, MOKU_BLACK, p));
    mu_check(b.to_move == MOKU_WHITE);
    mu_check(b.hash != 0);
    mu_check(!moku_board_play(&b, MOKU_WHITE, p)); // occupied
    mu_check(!moku_board_play(&b, MOKU_WHITE, 0)); // border cell
    mu_check(!moku_board_play(&b, MOKU_WHITE, -1));
    mu_check(!moku_board_play(&b, MOKU_WHITE, b.stride * b.stride)); // past the ring
    mu_check(b.to_move == MOKU_WHITE); // rejected moves change nothing
    mu_end();
}

// --- captures ---
static int test_corner_capture(void) {
    mu_start();
    const char* before[] = {
        "OX...",
        ".....",
        ".....",
        ".....",
        ".....",
    };
    const char* after[] = {
        ".X...",
        "X....",
        ".....",
        ".....",
        ".....",
    };
    moku_board b, expect;
    load(&b, 5, before);
    mu_check(moku_board_play(&b, MOKU_BLACK, at(&b, 0, 1)));
    mu_check(matches(&b, after));
    mu_check(b.captures[MOKU_BLACK] == 1);
    mu_check(b.ko_point == MOKU_NO_POINT); // the capturing stone has three liberties
    load(&expect, 5, after);
    mu_check(b.hash == expect.hash); // same stones, same hash, however they got there
    mu_end();
}

static int test_two_groups_at_once(void) {
    mu_start();
    const char* before[] = {
        "O.OX.",
        "X.X..",
        ".....",
        ".....",
        ".....",
    };
    const char* after[] = {
        ".X.X.",
        "X.X..",
        ".....",
        ".....",
        ".....",
    };
    moku_board b;
    load(&b, 5, before);
    mu_check(moku_board_play(&b, MOKU_BLACK, at(&b, 1, 0)));
    mu_check(matches(&b, after));
    mu_check(b.captures[MOKU_BLACK] == 2);
    mu_check(b.ko_point == MOKU_NO_POINT); // two stones taken is never a ko
    mu_end();
}

// --- suicide ---
static int test_suicide(void) {
    mu_start();
    const char* single[] = {
        ".X...",
        "X....",
        ".....",
        ".....",
        ".....",
    };
    moku_board b;
    load(&b, 5, single);
    b.to_move = MOKU_WHITE;
    uint64_t hash = b.hash;
    mu_check(!moku_board_play(&b, MOKU_WHITE, at(&b, 0, 0))); // no liberties, captures nothing
    mu_check(matches(&b, single));
    mu_check(b.hash == hash);
    mu_check(b.to_move == MOKU_WHITE);

    const char* group[] = {
        ".OX..",
        "OX...",
        "X....",
        ".....",
        ".....",
    };
    load(&b, 5, group);
    mu_check(!moku_board_play(&b, MOKU_WHITE, at(&b, 0, 0))); // joins two stones and fills their last liberty
    mu_check(matches(&b, group));
    mu_check(b.captures[MOKU_BLACK] == 0 && b.captures[MOKU_WHITE] == 0);
    mu_end();
}

static int test_capture_beats_suicide(void) {
    mu_start();
    const char* before[] = {
        ".OX..",
        "OX...",
        "X....",
        ".....",
        ".....",
    };
    const char* after[] = {
        "X.X..",
        ".X...",
        "X....",
        ".....",
        ".....",
    };
    moku_board b;
    load(&b, 5, before);
    mu_check(moku_board_play(&b, MOKU_BLACK, at(&b, 0, 0))); // no liberty of its own until the captures
    mu_check(matches(&b, after));
    mu_check(b.captures[MOKU_BLACK] == 2);
    mu_end();
}

// --- ko ---
static int test_ko(void) {
    mu_start();
    const char* start[] = {
        ".XO..",
        "X.XO.",
        ".XO..",
        ".....",
        ".....",
    };
    const char* taken[] = {
        ".XO..",
        "XO.O.",
        ".XO..",
        ".....",
        ".....",
    };
    moku_board b;
    load(&b, 5, start);
    int ko = at(&b, 2, 1);
    mu_check(moku_board_play(&b, MOKU_WHITE, at(&b, 1, 1))); // white takes one stone
    mu_check(matches(&b, taken));
    mu_check(b.captures[MOKU_WHITE] == 1);
    mu_check(b.ko_point == ko);
    mu_check(b.to_move == MOKU_BLACK);

    mu_check(!moku_board_legal(&b, MOKU_BLACK, ko));
    mu_check(!moku_board_play(&b, MOKU_BLACK, ko)); // immediate retake refused
    mu_check(matches(&b, taken));

    mu_check(moku_board_play(&b, MOKU_BLACK, at(&b, 4, 4))); // ko threat elsewhere
    mu_check(b.ko_point == MOKU_NO_POINT);
    mu_check(moku_board_play(&b, MOKU_WHITE, at(&b, 4, 3))); // white answers it
    mu_check(moku_board_legal(&b, MOKU_BLACK, ko));
    mu_check(moku_board_play(&b, MOKU_BLACK, ko)); // now the retake is fine
    mu_check(b.captures[MOKU_BLACK] == 1);
    mu_check(b.ko_point == at(&b, 1, 1)); // and white cannot retake at once

    const char* back[] = {
        ".XO..",
        "X.XO.",
        ".XO..",
        "....O",
        "....X",
    };
    moku_board expect;
    load(&expect, 5, back);
    mu_check(matches(&b, back));
    mu_check(b.hash == expect.hash);
    mu_end();
}

static int test_pass_clears_ko(void) {
    mu_start();
    const char* start[] = {
        ".XO..",
        "X.XO.",
        ".XO..",
        ".....",
        ".....",
    };
    moku_board b;
    load(&b, 5, start);
    mu_check(moku_board_play(&b, MOKU_WHITE, at(&b, 1, 1)));
    mu_check(b.ko_point != MOKU_NO_POINT);
    moku_board_pass(&b); // black passes
    mu_check(b.ko_point == MOKU_NO_POINT);
    mu_check(b.to_move == MOKU_WHITE);
    mu_end();
}

// --- snapback ---
static int test_snapback(void) {
    mu_start();
    const char* start[] = {
        "..XO.",
        "XXXO.",
        "OOO..",
        ".....",
        ".....",
    };
    const char* end[] = {
        ".O.O.",
        "...O.",
        "OOO..",
        ".....",
        ".....",
    };
    moku_board b;
    load(&b, 5, start);
    b.to_move = MOKU_WHITE;
    mu_check(moku_board_play(&b, MOKU_WHITE, at(&b, 1, 0))); // throw-in, in atari at once
    mu_check(moku_board_play(&b, MOKU_BLACK, at(&b, 0, 0))); // black takes it
    mu_check(b.captures[MOKU_BLACK] == 1);
    mu_check(b.ko_point == MOKU_NO_POINT); // the capturing stone joined a group, so no ko
    mu_check(moku_board_play(&b, MOKU_WHITE, at(&b, 1, 0))); // white takes back five
    mu_check(b.captures[MOKU_WHITE] == 5);
    mu_check(matches(&b, end));
    mu_end();
}

// --- legal leaves the board alone ---
static int test_legal_is_read_only(void) {
    mu_start();
    const char* pos[] = {
        "OX...",
        ".....",
        ".....",
        ".....",
        ".....",
    };
    moku_board b;
    load(&b, 5, pos);
    uint64_t hash = b.hash;
    mu_check(moku_board_legal(&b, MOKU_BLACK, at(&b, 0, 1))); // would capture
    mu_check(matches(&b, pos));
    mu_check(b.hash == hash);
    mu_check(b.captures[MOKU_BLACK] == 0);
    mu_check(b.to_move == MOKU_BLACK);
    mu_end();
}

// --- setting cells ---
static int test_set(void) {
    mu_start();
    moku_board played;
    moku_board_init(&played, 5);
    moku_board_play(&played, MOKU_BLACK, at(&played, 1, 1));
    moku_board_play(&played, MOKU_WHITE, at(&played, 3, 3));

    moku_board b;
    moku_board_init(&b, 5);
    moku_board_set(&b, at(&b, 1, 1), MOKU_BLACK);
    moku_board_set(&b, at(&b, 3, 3), MOKU_WHITE);
    mu_check(b.hash == played.hash); // the same stones, however they got there
    mu_check(b.to_move == MOKU_BLACK);

    moku_board_set(&b, at(&b, 1, 1), MOKU_WHITE); // replace a stone
    mu_check(b.cells[at(&b, 1, 1)] == MOKU_WHITE);
    moku_board_set(&b, at(&b, 1, 1), MOKU_EMPTY);
    moku_board_set(&b, at(&b, 1, 1), MOKU_EMPTY); // clearing an empty point changes nothing
    moku_board_set(&b, at(&b, 3, 3), MOKU_EMPTY);
    mu_check(b.cells[at(&b, 1, 1)] == MOKU_EMPTY && b.hash == 0);

    // no liberties, but setting never captures
    moku_board_set(&b, at(&b, 0, 0), MOKU_WHITE);
    moku_board_set(&b, at(&b, 1, 0), MOKU_BLACK);
    moku_board_set(&b, at(&b, 0, 1), MOKU_BLACK);
    mu_check(b.cells[at(&b, 0, 0)] == MOKU_WHITE && b.captures[MOKU_BLACK] == 0);

    b.ko_point = at(&b, 4, 4);
    moku_board_set(&b, at(&b, 2, 2), MOKU_BLACK);
    mu_check(b.ko_point == MOKU_NO_POINT);
    mu_end();
}

// --- hash ---
static int test_every_point_changes_the_hash(void) {
    mu_start();
    moku_board empty;
    moku_board_init(&empty, MOKU_BOARD_MAX);
    for (int row = 0; row < MOKU_BOARD_MAX; row++) {
        for (int col = 0; col < MOKU_BOARD_MAX; col++) {
            moku_board b = empty;
            mu_check(moku_board_play(&b, MOKU_BLACK, at(&b, col, row)));
            mu_check(b.hash != empty.hash);
        }
    }
    mu_end();
}

int main(void) {
    int failed = 0;
    failed += mu_run(test_init);
    failed += mu_run(test_point);
    failed += mu_run(test_group);
    failed += mu_run(test_occupied_and_off_board);
    failed += mu_run(test_corner_capture);
    failed += mu_run(test_two_groups_at_once);
    failed += mu_run(test_suicide);
    failed += mu_run(test_capture_beats_suicide);
    failed += mu_run(test_ko);
    failed += mu_run(test_pass_clears_ko);
    failed += mu_run(test_snapback);
    failed += mu_run(test_legal_is_read_only);
    failed += mu_run(test_set);
    failed += mu_run(test_every_point_changes_the_hash);
    return failed != 0;
}
