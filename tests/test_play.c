// play tests
#include "../src/play.h"
#include "../src/score.h"
#include "../src/settings.h"
#include "../src/sgf.h"
#include "miniunit.h"

#include <stdlib.h>

// helpers

// puts an answer in node, as if katago had finished with this many visits; best is its favorite move
static void answer(moku_tree* t, moku_node* node, int visits, float lead, int best) {
    if (node->analysis == NULL) node->analysis = moku_arena_push(&t->arena, sizeof(moku_analysis));
    *node->analysis = (moku_analysis){ .visits = visits, .enough = visits, .done = true, .lead = lead, .n_moves = 1 };
    node->analysis->moves[0].point = best;
}

static int at(const moku_tree* t, int col, int row) {
    return moku_board_point(&t->root->board, col, row);
}

// the player's move
static void play(moku_play* p, moku_tree* t, int col, int row, double now) {
    if (!moku_play_can_move(p, t) || !moku_tree_play(t, t->cursor->board.to_move, at(t, col, row))) {
        printf("couldn't play\n");
        abort();
    }
    moku_play_moved(p, t, now);
}

// tests

static int test_ranks(void) {
    mu_start();
    mu_check(strcmp(moku_play_rank(0), "20 kyu") == 0 && strcmp(moku_play_rank(19), "1 kyu") == 0);
    mu_check(strcmp(moku_play_rank(20), "1 dan") == 0 && strcmp(moku_play_rank(28), "9 dan") == 0);
    mu_check(strcmp(moku_play_rank(MOKU_FULL_STRENGTH), "full strength") == 0 && moku_play_profile(MOKU_FULL_STRENGTH) == NULL);
    mu_check(strcmp(moku_play_profile(8), "rank_12k") == 0 && strcmp(moku_play_profile(28), "rank_9d") == 0);
    mu_end();
}

static int test_handicap(void) {
    mu_start();
    static const int sizes[] = { 9, 13, 19 };
    for (int i = 0; i < 3; i++) {
        for (int stones = 2; stones <= 9; stones++) {
            moku_settings s = moku_settings_default();
            s.size = sizes[i];
            s.rules = 1; // chinese, where white gets a point for each
            moku_tree t;
            mu_check(moku_settings_new_game(&s, &t));
            mu_check(moku_play_handicap(&t, stones) && t.cursor == t.root && t.root->board.to_move == MOKU_WHITE);
            int n = 0;
            for (int p = 0; p < MOKU_BOARD_CELLS; p++) n += t.root->board.cells[p] == MOKU_BLACK;
            mu_check(n == stones);
            mu_check((t.root->board.cells[at(&t, sizes[i] / 2, sizes[i] / 2)] == MOKU_BLACK) == (stones >= 5 && stones % 2 == 1));
            moku_score score;
            moku_score_start(&score, &t);
            moku_score_update(&score, &t);
            mu_check(score.bonus == 0.5 + stones);
            moku_tree_free(&t);
        }
    }
    mu_end();
}

static int test_turns(void) {
    mu_start();
    moku_tree t;
    mu_check(moku_tree_init(&t, 9));
    moku_play_options o = { .color = MOKU_BLACK, .rank = MOKU_FULL_STRENGTH };
    static moku_analyst a;
    moku_play p = { 0 };
    int visits;
    mu_check(moku_play_can_move(&p, &t) && moku_play_next(&p, &t, &o, 1000, &visits) == t.cursor && visits == 1000);
    moku_play_start(&p, &t, &o, true, 0.0, 7);
    mu_check(p.on && moku_play_can_move(&p, &t));

    // on the player's turn, katago only thinks when it shows, or to teach
    mu_check(moku_play_next(&p, &t, &o, 1000, &visits) == t.root && visits == 0);
    p.show = true;
    mu_check(moku_play_next(&p, &t, &o, 1000, &visits) == t.root && visits == 1000);
    p.show = false;
    play(&p, &t, 4, 4, 1.0);
    mu_check(!moku_play_can_move(&p, &t) && moku_play_next(&p, &t, &o, 1000, &visits) == t.cursor && visits == 200);

    // it needs its visits, and a moment
    answer(&t, t.cursor, 100, 0.0f, at(&t, 2, 2));
    moku_play_update(&p, &t, &a, &o, 5.0);
    mu_check(moku_tree_depth(&t) == 1);
    answer(&t, t.cursor, 200, 0.0f, at(&t, 2, 2));
    moku_play_update(&p, &t, &a, &o, 1.1);
    mu_check(moku_tree_depth(&t) == 1);
    moku_play_update(&p, &t, &a, &o, 2.0);
    mu_check(moku_tree_depth(&t) == 2 && t.cursor->point == at(&t, 2, 2) && t.cursor == p.at && moku_play_can_move(&p, &t));

    // looking at an earlier move, katago waits, and playing there continues from it
    moku_tree_back(&t);
    moku_play_update(&p, &t, &a, &o, 9.0);
    mu_check(t.cursor != p.at && !moku_play_can_move(&p, &t) && t.cursor->first_child->next_sibling == NULL);
    moku_tree_back(&t);
    play(&p, &t, 6, 6, 10.0);
    mu_check(p.at == t.cursor && t.root->first_child == t.cursor && t.root->last_child->point == at(&t, 4, 4)); // now the main line

    // taking back goes to the player's turn
    answer(&t, t.cursor, 200, 0.0f, at(&t, 2, 6));
    moku_play_update(&p, &t, &a, &o, 11.0);
    mu_check(moku_tree_depth(&t) == 2);
    moku_play_take_back(&p, &t);
    mu_check(t.cursor == t.root && p.at == t.root);
    moku_play_take_back(&p, &t);
    mu_check(t.cursor == t.root && p.on);
    moku_tree_free(&t);
    mu_end();
}

static int test_teaching(void) {
    mu_start();
    moku_tree t;
    mu_check(moku_tree_init(&t, 9));
    moku_play_options o = { .color = MOKU_WHITE, .rank = MOKU_FULL_STRENGTH, .teach = true, .limit = 3 };
    static moku_analyst a;
    moku_play p = { 0 };
    int visits;
    moku_play_start(&p, &t, &o, true, 0.0, 7);
    answer(&t, t.root, 200, 0.5f, at(&t, 4, 4));
    moku_play_update(&p, &t, &a, &o, 1.0);
    mu_check(moku_tree_depth(&t) == 1);

    // the position before the move is judged first, when the player was faster than katago
    moku_node* before = t.cursor;
    play(&p, &t, 0, 0, 2.0);
    moku_node* bad = t.cursor;
    mu_check(moku_play_next(&p, &t, &o, 1000, &visits) == before && visits == 200);
    answer(&t, before, 300, 0.5f, at(&t, 2, 2));
    mu_check(moku_play_next(&p, &t, &o, 1000, &visits) == bad && visits == 200);
    moku_play_update(&p, &t, &a, &o, 5.0);
    mu_check(!p.bad && t.cursor == bad);
    answer(&t, bad, 200, 6.5f, at(&t, 6, 6));
    moku_play_update(&p, &t, &a, &o, 5.0);
    mu_check(p.bad && t.cursor == bad && !moku_play_can_move(&p, &t));
    mu_check(moku_tree_prop(bad, "BM") != NULL && moku_tree_prop(before, "BM") == NULL);

    // looking doesn't end it, and stepping away hides what was shown
    moku_play_look(&p, &t, MOKU_LOOK_BETTER);
    moku_play_update(&p, &t, &a, &o, 6.0);
    mu_check(t.cursor == before && p.look == MOKU_LOOK_BETTER && p.bad);
    moku_play_look(&p, &t, MOKU_LOOK_WHY);
    moku_play_update(&p, &t, &a, &o, 6.0);
    mu_check(t.cursor == bad && p.look == MOKU_LOOK_WHY);
    moku_tree_start(&t);
    moku_play_update(&p, &t, &a, &o, 6.0);
    mu_check(p.look == MOKU_LOOK_NONE && p.bad);

    // trying again stops at the next bad move too, and keeping it goes on
    moku_play_take_back(&p, &t);
    mu_check(!p.bad && t.cursor == before && moku_play_can_move(&p, &t));
    play(&p, &t, 0, 0, 7.0);
    moku_play_update(&p, &t, &a, &o, 8.0);
    mu_check(p.bad && t.cursor == bad);
    moku_play_keep(&p, &t);
    moku_play_update(&p, &t, &a, &o, 8.0);
    mu_check(!p.bad && t.cursor->parent == bad && t.cursor->point == at(&t, 6, 6));

    // a smaller loss, and the best move whatever the numbers say, are fine
    answer(&t, t.cursor, 200, 6.5f, at(&t, 7, 7));
    play(&p, &t, 1, 1, 9.0);
    answer(&t, t.cursor, 200, 9.4f, at(&t, 5, 5));
    moku_play_update(&p, &t, &a, &o, 10.0);
    mu_check(!p.bad && moku_tree_depth(&t) == 5);
    answer(&t, t.cursor, 200, 9.0f, at(&t, 3, 3));
    play(&p, &t, 3, 3, 11.0);
    answer(&t, t.cursor, 200, 30.0f, at(&t, 5, 6));
    moku_play_update(&p, &t, &a, &o, 12.0);
    mu_check(!p.bad);

    // when katago has to forget what it thought, there is nothing left to show
    answer(&t, t.cursor, 200, 9.0f, at(&t, 7, 1));
    play(&p, &t, 8, 8, 13.0);
    answer(&t, t.cursor, 200, 30.0f, at(&t, 5, 7));
    moku_play_update(&p, &t, &a, &o, 14.0);
    mu_check(p.bad);
    moku_tree_forget_analysis(&t);
    moku_play_update(&p, &t, &a, &o, 14.0);
    mu_check(!p.bad && p.on);
    moku_tree_free(&t);
    mu_end();
}

// in a game from the middle of another one, the moves that count go before the ones that were taken back
static int test_order(void) {
    mu_start();
    moku_tree t;
    moku_sgf_error error;
    mu_check(moku_sgf_parse(&t, "(;SZ[9];B[aa];W[bb];B[cc])", &error));
    moku_tree_start(&t);
    moku_tree_forward(&t);
    moku_tree_forward(&t);
    moku_node* start = t.cursor;
    moku_node* old = start->first_child;
    moku_play_options o = { .color = MOKU_BLACK, .rank = MOKU_FULL_STRENGTH };
    static moku_analyst a;
    moku_play p = { 0 };
    moku_play_start(&p, &t, &o, false, 0.0, 7);
    play(&p, &t, 4, 4, 1.0);
    moku_node* first = t.cursor;
    mu_check(start->first_child == old && old->next_sibling == first); // the game that was there stays the main line
    answer(&t, t.cursor, 200, 0.0f, at(&t, 6, 6));
    moku_play_update(&p, &t, &a, &o, 2.0);
    mu_check(t.cursor->parent == first);
    moku_play_take_back(&p, &t);
    play(&p, &t, 5, 5, 3.0);
    moku_node* second = t.cursor;
    mu_check(start->first_child == old && old->next_sibling == second && second->next_sibling == first);
    moku_play_take_back(&p, &t);
    play(&p, &t, 3, 3, 4.0);
    mu_check(old->next_sibling == t.cursor && t.cursor->next_sibling == second && second->next_sibling == first);

    // the same move again stays where it is
    moku_play_take_back(&p, &t);
    play(&p, &t, 3, 3, 5.0);
    mu_check(old->next_sibling == t.cursor && t.cursor->next_sibling == second && start->last_child == first);
    moku_tree_free(&t);
    mu_end();
}

// a rank plays what its players would, and leaves passing to the strong network
static int test_choice(void) {
    mu_start();
    moku_tree t;
    mu_check(moku_tree_init(&t, 9));
    moku_play_options o = { .color = MOKU_WHITE, .rank = 8 };
    static moku_analyst a;
    int seen[3] = { 0 };
    for (unsigned seed = 1; seed <= 2000; seed++) {
        moku_play p = { 0 };
        moku_tree_start(&t);
        moku_play_start(&p, &t, &o, false, 0.0, seed * 2654435761u);
        answer(&t, t.root, 100, 0.5f, at(&t, 8, 8));
        a.guessed = NULL;
        moku_play_update(&p, &t, &a, &o, 1.0);
        mu_check(t.cursor == t.root); // it has to wait for the guess
        a.guessed = t.root;
        a.likely[at(&t, 4, 4)] = 0.7f;
        a.likely[at(&t, 2, 2)] = 0.299f;
        a.likely[at(&t, 0, 0)] = 0.001f;
        a.likely[at(&t, 1, 1)] = -1.0f;
        moku_play_update(&p, &t, &a, &o, 1.0);
        int point = t.cursor->point;
        mu_check(point == at(&t, 4, 4) || point == at(&t, 2, 2) || point == at(&t, 0, 0));
        seen[(point == at(&t, 4, 4)) ? 0 : (point == at(&t, 2, 2)) ? 1 : 2]++;
    }
    mu_check(seen[0] > 1300 && seen[0] < 1500 && seen[1] > 500 && seen[1] < 700 && seen[2] < 10);

    // only taken points are likely, so it falls back on the strong network's move, and then on a pass
    moku_play p = { 0 };
    moku_tree_start(&t);
    moku_play_start(&p, &t, &o, false, 0.0, 1);
    memset(a.likely, 0, sizeof(a.likely));
    moku_play_update(&p, &t, &a, &o, 1.0);
    mu_check(t.cursor->point == at(&t, 8, 8));
    moku_tree_start(&t);
    moku_play_start(&p, &t, &o, false, 0.0, 1);
    a.likely[at(&t, 4, 4)] = 1.0f;
    answer(&t, t.root, 100, 0.5f, MOKU_NO_POINT);
    moku_play_update(&p, &t, &a, &o, 1.0);
    mu_check(t.cursor->color == MOKU_BLACK && t.cursor->point == MOKU_NO_POINT);
    moku_tree_free(&t);
    mu_end();
}

static int test_end(void) {
    mu_start();
    moku_tree t;
    mu_check(moku_tree_init(&t, 9));
    moku_play_options o = { .color = MOKU_BLACK, .rank = MOKU_FULL_STRENGTH };
    static moku_analyst a;
    moku_play p = { 0 };
    moku_play_start(&p, &t, &o, true, 0.0, 7);
    moku_tree_pass(&t);
    moku_play_moved(&p, &t, 1.0);
    mu_check(p.on);
    answer(&t, t.cursor, 200, 0.0f, MOKU_NO_POINT);
    moku_play_update(&p, &t, &a, &o, 2.0);
    mu_check(!p.on && p.over && moku_tree_passes(&t) == 2);
    moku_play_resume(&p, &t);
    mu_check(p.on && !p.over && moku_play_can_move(&p, &t));
    play(&p, &t, 4, 4, 3.0);
    mu_check(p.on);
    moku_play_resign(&p, &t);
    char result[8];
    moku_sgf_info(result, sizeof(result), &t, "RE");
    mu_check(!p.on && p.over && strcmp(result, "W+R") == 0);

    // the moves under it can go away
    moku_play_resume(&p, &t);
    mu_check(moku_tree_undo(&t));
    moku_play_update(&p, &t, &a, &o, 4.0);
    mu_check(p.at == t.cursor && moku_tree_passes(&t) == 2);
    moku_tree_free(&t);
    mu_end();
}

int main(void) {
    int failed = 0;
    failed += mu_run(test_ranks);
    failed += mu_run(test_handicap);
    failed += mu_run(test_turns);
    failed += mu_run(test_teaching);
    failed += mu_run(test_order);
    failed += mu_run(test_choice);
    failed += mu_run(test_end);
    return failed != 0;
}
