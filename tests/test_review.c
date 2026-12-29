// review tests
#include "../src/review.h"
#include "../src/sgf.h"
#include "miniunit.h"

#include <math.h>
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

// puts an answer in node, as if katago had finished with this many visits; best is its favorite move
static void answer(moku_tree* t, moku_node* node, int visits, float lead, int best) {
    if (node->analysis == NULL) node->analysis = moku_arena_push(&t->arena, sizeof(moku_analysis));
    *node->analysis = (moku_analysis){ .visits = visits, .enough = visits, .done = true, .lead = lead, .n_moves = 1 };
    node->analysis->moves[0].point = best;
}

// gives every position of the line a lead
static void answer_all(moku_tree* t, const moku_review* r, int visits, const float* leads) {
    for (int i = 0; i < r->n_line; i++) answer(t, r->line[i], visits, leads[i], 0);
}

static bool near(float a, float b) {
    return fabsf(a - b) < 0.001f;
}

// six moves on a 9x9 board, with a variation after the second one
#define GAME "(;SZ[9];B[aa];W[bb](;B[cc];W[dd];B[ee];W[ff])(;B[gg];W[hh]))"

// tests

static int test_line(void) {
    mu_start();
    moku_tree t = parsed(GAME);
    moku_review r = { 0 };
    mu_check(moku_review_update(&r, &t));
    mu_check(r.n_line == 7 && r.line[0] == t.root && r.line[6]->first_child == NULL);
    for (int i = 1; i < r.n_line; i++) mu_check(r.line[i]->parent == r.line[i - 1]);

    // looking at another variation changes nothing until the review is started there
    moku_node* fork = r.line[2];
    t.cursor = fork->last_child;
    mu_check(moku_review_update(&r, &t) && r.n_line == 7 && moku_review_find(&r, t.cursor) == -1);
    moku_review_start(&r, &t);
    mu_check(r.running && r.n_line == 5 && r.line[3] == t.cursor);
    t.cursor = t.root;
    moku_review_start(&r, &t);
    mu_check(r.n_line == 5); // it is on both

    // new moves at the end are a variation until the review is started there, and deleted ones are gone
    moku_tree_end(&t);
    t.cursor = r.line[4];
    mu_check(moku_tree_play(&t, MOKU_BLACK, moku_board_point(&t.root->board, 0, 8)));
    mu_check(moku_review_update(&r, &t) && r.n_line == 5 && moku_review_find(&r, t.cursor) == -1);
    moku_review_start(&r, &t);
    mu_check(r.running && r.n_line == 6 && r.line[5] == t.cursor);
    t.cursor = r.line[3];
    mu_check(moku_tree_delete(&t));
    mu_check(moku_review_update(&r, &t) && r.n_line == 7 && r.line[2] == fork && r.line[3] == fork->first_child);
    mu_check(moku_tree_undo(&t));
    mu_check(moku_review_update(&r, &t) && r.n_line == 7);
    moku_review_reset(&r);
    mu_check(r.line == NULL && r.n_line == 0 && !r.running);
    moku_tree_free(&t);
    mu_end();
}

static int test_mistakes(void) {
    mu_start();
    moku_tree t = parsed(GAME);
    moku_review r = { 0 };
    moku_review_update(&r, &t);
    moku_node* out[MOKU_MISTAKES_MAX];
    mu_check(moku_analysis_lost(r.line[1]) < 0.0f && moku_review_mistakes(&r, &(moku_review_options){ .mistakes = 5 }, MOKU_EMPTY, out) == 0);

    // black loses 3, white 1.5, black gains, white loses 4, black loses 0.9, and white 1
    answer_all(&t, &r, 100, (float[]){ 6, 3, 4.5f, 5, 9, 8.1f, 9.1f });
    mu_check(moku_analysis_lost(r.line[0]) < 0.0f && near(moku_analysis_lost(r.line[1]), 3.0f) && near(moku_analysis_lost(r.line[2]), 1.5f));
    mu_check(moku_analysis_lost(r.line[3]) == 0.0f && near(moku_analysis_lost(r.line[5]), 0.9f));
    mu_check(moku_review_mistakes(&r, &(moku_review_options){ .mistakes = 5 }, MOKU_EMPTY, out) == 4 && out[0] == r.line[4] && out[1] == r.line[1] && out[2] == r.line[2] && out[3] == r.line[6]);
    mu_check(moku_review_mistakes(&r, &(moku_review_options){ .mistakes = 2 }, MOKU_EMPTY, out) == 2 && out[0] == r.line[4] && out[1] == r.line[1]);
    mu_check(moku_review_mistakes(&r, &(moku_review_options){ .mistakes = 0 }, MOKU_EMPTY, out) == 0);
    mu_check(moku_review_mistakes(&r, &(moku_review_options){ .mistakes = 5 }, MOKU_BLACK, out) == 1 && out[0] == r.line[1]);
    mu_check(moku_review_mistakes(&r, &(moku_review_options){ .mistakes = 1 }, MOKU_WHITE, out) == 1 && out[0] == r.line[4]);
    mu_check(near(moku_review_total(&r, MOKU_BLACK), 3.0f) && near(moku_review_total(&r, MOKU_WHITE), 6.5f));

    // the best move loses nothing, whatever the numbers say
    answer(&t, r.line[3], 100, 5.0f, r.line[4]->point);
    mu_check(moku_analysis_lost(r.line[4]) == 0.0f);
    moku_review_reset(&r);
    moku_tree_free(&t);
    mu_end();
}

static int test_order(void) {
    mu_start();
    moku_tree t = parsed(GAME);
    moku_review r = { 0 };
    moku_review_options o = { .visits = 100, .mistakes = 1, .check = true };
    int visits;
    moku_review_update(&r, &t);
    mu_check(moku_review_next(&r, &t, &o, &visits) == NULL); // not started
    moku_tree_start(&t);
    moku_review_start(&r, &t);

    // what is known already is skipped, and so is what katago refuses
    static const float leads[] = { 6, 3, 4.5f, 5, 9, 8.1f, 9.1f };
    answer(&t, r.line[0], 300, leads[0], 0);
    r.line[1]->refused = true;
    mu_check(moku_review_next(&r, &t, &o, &visits) == r.line[2] && visits == 100);
    moku_progress p = moku_review_progress(&r, &o);
    mu_check(p.done == 2 && p.total == 7 && !p.checking && p.visits == 5 * 100 + 6 * 1000);

    // the position on screen goes first, in another variation too
    t.cursor = r.line[2]->last_child;
    mu_check(moku_review_next(&r, &t, &o, &visits) == t.cursor && visits == 100);
    answer(&t, t.cursor, 100, 0.0f, 0);
    t.cursor = r.line[5];
    mu_check(moku_review_next(&r, &t, &o, &visits) == r.line[5]);

    // then the worst mistake of each player is looked at again, with the position before it
    r.line[1]->refused = false;
    answer_all(&t, &r, 100, leads);
    p = moku_review_progress(&r, &o);
    mu_check(p.checking && p.done == 0 && p.total == 2 && p.visits == 4 * 1000);
    int expected[] = { 0, 1, 3, 4 };
    for (int i = 0; i < 4; i++) {
        mu_check(moku_review_next(&r, &t, &o, &visits) == r.line[expected[i]] && visits == MOKU_REVIEW_CHECK);
        mu_check(moku_review_next(&r, &t, &o, &visits) == r.line[expected[i]]); // until it is done
        answer(&t, r.line[expected[i]], 1000, leads[expected[i]], 0);
    }
    mu_check(moku_review_exact(r.line[1]) && moku_review_exact(r.line[4]) && !moku_review_exact(r.line[2]));
    mu_check(moku_review_next(&r, &t, &o, &visits) == NULL && !r.running);
    p = moku_review_progress(&r, &o);
    mu_check(p.done == 2 && p.total == 2 && p.visits == 0);

    // more mistakes or more visits leave something to do
    o.mistakes = 2;
    mu_check(moku_review_progress(&r, &o).visits == 1000); // white's second one is move 2, and move 1 is exact already
    o.visits = 400;
    mu_check(moku_review_progress(&r, &o).done == 4);
    o.check = false;
    mu_check(moku_review_progress(&r, &o).visits == 3 * 400);
    moku_review_reset(&r);
    moku_tree_free(&t);
    mu_end();
}

// moves that were taken back after moku stopped the player
static int test_taken(void) {
    mu_start();
    moku_tree t = parsed("(;SZ[9];B[aa](;W[bb];B[cc])(;W[dd]BM[1])(;W[ee])(;W[ff]BM[1];B[gg]BM[1]))");
    moku_review r = { 0 };
    mu_check(moku_review_update(&r, &t) && r.n_line == 4 && r.n_all == 6); // not what comes after one
    moku_node* bad = r.line[4];
    mu_check(bad == r.line[2]->next_sibling && moku_review_find(&r, bad) == -1);

    // a mark in the line itself is an ordinary move, and one that comes later is found too
    moku_sgf_set_text(&t, r.line[3], "BM", "1");
    moku_sgf_set_text(&t, bad->next_sibling, "BM", "1");
    mu_check(moku_review_update(&r, &t) && r.n_line == 4 && r.n_all == 7);
    moku_sgf_set_text(&t, bad->next_sibling, "BM", "");
    mu_check(moku_review_update(&r, &t) && r.n_all == 6);

    // only counted when asked for, and never in the total
    answer_all(&t, &r, 100, (float[]){ 0, 0, 2, 2 });
    moku_review_options o = { .visits = 100, .mistakes = 5 };
    moku_node* out[MOKU_MISTAKES_MAX];
    mu_check(moku_review_mistakes(&r, &o, MOKU_EMPTY, out) == 1 && moku_review_progress(&r, &o).done == 4);
    o.taken = true;
    mu_check(moku_review_progress(&r, &o).done == 4 && moku_review_progress(&r, &o).total == 6);
    moku_review_start(&r, &t);
    int visits;
    mu_check(moku_review_next(&r, &t, &o, &visits) == bad);
    answer(&t, bad, 100, 9.0f, 0);
    mu_check(moku_review_next(&r, &t, &o, &visits) == r.line[5]);
    answer(&t, r.line[5], 100, 5.0f, 0);
    mu_check(moku_review_next(&r, &t, &o, &visits) == NULL);
    mu_check(moku_review_mistakes(&r, &o, MOKU_WHITE, out) == 3 && out[0] == bad && out[1] == r.line[5] && out[2] == r.line[2]);
    mu_check(near(moku_review_total(&r, MOKU_WHITE), 2.0f));
    moku_review_reset(&r);
    moku_tree_free(&t);
    mu_end();
}

// looking again changes every number, so there are always other mistakes to look at
static int test_limit(void) {
    mu_start();
    char text[4096] = "(;SZ[19]";
    for (int i = 0; i < 300; i++) snprintf(text + strlen(text), sizeof(text) - strlen(text), ";%c[%c%c]", (i % 2 == 0) ? 'B' : 'W', 'a' + i % 18, 'a' + i / 18);
    strcat(text, ")");
    moku_tree t = parsed(text);
    moku_review r = { 0 };
    moku_review_update(&r, &t);
    moku_tree_start(&t);
    moku_review_options o = { .visits = 50, .mistakes = 3, .check = true };
    moku_review_start(&r, &t);
    int asked = 0;
    int visits;
    moku_node* node;
    while ((node = moku_review_next(&r, &t, &o, &visits)) != NULL && asked < 1000) {
        asked++;
        // black loses ten points with every move, and gets them back, until a position is looked at closely
        answer(&t, node, visits, (visits == MOKU_REVIEW_CHECK) ? 5.0f : (node->color == MOKU_BLACK) ? 0.0f : 10.0f, 0);
    }
    mu_check(asked == r.n_line + 8 * o.mistakes && !r.running);
    moku_review_reset(&r);
    moku_tree_free(&t);
    mu_end();
}

int main(void) {
    int failed = 0;
    failed += mu_run(test_line);
    failed += mu_run(test_mistakes);
    failed += mu_run(test_order);
    failed += mu_run(test_taken);
    failed += mu_run(test_limit);
    return failed != 0;
}
