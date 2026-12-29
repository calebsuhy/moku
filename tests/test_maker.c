// tests for making puzzles from mistakes
#include "../src/maker.h"
#include "../src/puzzle.h"
#include "../src/sgf.h"
#include "miniunit.h"

#include <stdlib.h>
#include <string.h>

static const char settings[] = "build/test/maker/settings.json";

// helpers

static int at(const moku_board* b, const char* text) {
    return moku_sgf_point(b, text);
}

// puts an answer in node, as if katago had looked at it
static moku_analysis* answer(moku_tree* t, moku_node* node, int visits, float lead) {
    if (node->analysis == NULL) node->analysis = moku_arena_push(&t->arena, sizeof(moku_analysis));
    *node->analysis = (moku_analysis){ .visits = visits, .enough = visits, .done = true, .lead = lead };
    return node->analysis;
}

// adds a move to an answer, with a line of up to 3 moves
static void suggest(moku_analysis* a, const moku_board* b, float lost, const char* line) {
    moku_suggestion* move = &a->moves[a->n_moves++];
    *move = (moku_suggestion){ .visits = 100, .lost = lost };
    for (const char* point = line; *point != '\0'; point += 2) {
        move->line[move->n_line++] = (*point == '-') ? MOKU_NO_POINT : at(b, (char[]){ point[0], point[1], '\0' });
    }
    move->point = move->line[0];
}

// a game where white takes a stone, and black then makes a mistake at gg
static moku_node* play(moku_tree* t) {
    moku_sgf_error error;
    const char* text = "(;SZ[9]KM[6.5]RU[Japanese]PB[A\\]b\\\\]PW[Lee]DT[2027-01-02];B[aa];W[ba];B[ee];W[ab];B[gg];W[cc];B[dd])";
    if (!moku_sgf_parse(t, text, &error)) abort();
    moku_tree_start(t);
    for (int i = 0; i < 5; i++) moku_tree_forward(t);
    moku_node* mistake = t->cursor;
    moku_analysis* a = answer(t, mistake->parent, 1000, 2.0f);
    const moku_board* b = &mistake->board;
    suggest(a, b, 0.0f, "ccgcdd");
    suggest(a, b, 0.5f, "gceg");
    suggest(a, b, 2.0f, "cg");
    suggest(a, b, 7.0f, "hhii--");
    suggest(a, b, 9.0f, "gg");
    suggest(a, b, 1.0f, "--");
    suggest(answer(t, mistake, 1000, -8.0f), b, 0.0f, "ccdc");

    return mistake;
}

// gives every position the maker asks about these leads for black, in order; returns how many it asked about
static int think(moku_maker* m, const float* leads) {
    int n = 0;
    for (moku_node* node; (node = moku_maker_next(m)) != NULL; n++) suggest(answer(&m->tree, node, 1000, leads[n]), &node->board, 0.0f, "ghhg");
    return n;
}

// tests

static int test_make(void) {
    mu_start();
    moku_tree t;
    moku_node* mistake = play(&t);
    moku_books b = { 0 };
    moku_study s = { 0 };
    moku_books_find(&b, settings);
    moku_maker m = { 0 };
    mu_check(moku_maker_takes(mistake, 5.0f) && !moku_maker_takes(t.root, 5.0f));

    // the mistake twice, as the list can have two moves of one position
    moku_maker_start(&m, (moku_node*[]){ mistake, mistake }, 2, 5.0f, 5, &t, &b, &s);
    mu_check(m.running && m.n == 1);

    // the second one turns out to be better than the first, and the last one to be close
    mu_check(think(&m, (float[]){ 2.0f, 2.6f, 0.0f }) == 3 && m.at == 1);
    mu_check(moku_maker_finish(&m, &b) && !m.running && strcmp(m.message, "Added 1") == 0);
    moku_books_find(&b, settings);
    mu_check(b.n == 1 && strcmp(b.list[0].name, MOKU_MISTAKES) == 0 && b.list[0].n == 1 && moku_books_open(&b, 0));
    mu_check(b.list[0].keys[0] == moku_puzzle_key_of(&mistake->parent->board, MOKU_BLACK));

    moku_puzzle p;
    mu_check(moku_puzzle_open(&p, moku_books_puzzle(&b, 0)) && p.marked && p.color == MOKU_BLACK);
    char comment[256];
    moku_sgf_text(comment, sizeof(comment), moku_tree_prop(p.start, "C")->values->text);
    mu_check(strcmp(comment, "Black to play. This is move 5 of A]b\\ vs. Lee, 2027-01-02.") == 0);
    mu_check(strcmp(moku_tree_prop(p.start, "CR")->values->text, "ab") == 0);
    for (int i = 0; i < 81; i++) {
        int point = moku_board_point(&p.start->board, i % 9, i / 9);
        mu_check(p.start->board.cells[point] == mistake->parent->board.cells[point]);
    }

    // best first, and then by how much each loses
    const char* points[] = { "gc", "cc", "cg", "hh", "gg" };
    const moku_node* node = p.start->first_child;
    for (int i = 0; i < 5; i++, node = node->next_sibling) {
        mu_check(node != NULL && node->point == at(&p.start->board, points[i]));
        mu_check((moku_tree_prop(node, "TE") != NULL) == (i < 2) && (moku_tree_prop(node, MOKU_CLOSE) != NULL) == (i == 2));
    }
    mu_check(node == NULL && strstr(moku_tree_prop(p.start->last_child, "C")->values->text, "game, and lost 10.6 points") != NULL);
    node = p.start->first_child->next_sibling->next_sibling->next_sibling;
    mu_check(node->first_child->color == MOKU_WHITE && node->first_child->point == at(&p.start->board, "ii") && node->first_child->first_child == NULL);

    // a close move doesn't count, unless the solution is shown after it
    mu_check(moku_puzzle_play(&p, at(&p.start->board, "cg"), 1.0) && p.state == MOKU_PUZZLE_WRONG && p.close && !p.missed);
    moku_puzzle_retry(&p);
    mu_check(moku_puzzle_play(&p, at(&p.start->board, "cc"), 1.0) && p.state == MOKU_PUZZLE_SOLVED && !p.missed);
    moku_puzzle_show(&p, 1.0);
    for (int i = 0; i < 9; i++) moku_puzzle_update(&p, 2.0 + i);
    mu_check(p.state == MOKU_PUZZLE_SHOWN && !p.missed && moku_tree_depth(&p.tree) == 3); // with the moves after it
    moku_puzzle_retry(&p);
    mu_check(moku_puzzle_play(&p, at(&p.start->board, "gg"), 1.0) && !p.close && p.missed);
    moku_puzzle_close(&p);
    mu_check(moku_puzzle_open(&p, moku_books_puzzle(&b, 0)) && moku_puzzle_play(&p, at(&p.start->board, "cg"), 1.0));
    moku_puzzle_show(&p, 1.0);
    mu_check(p.missed);
    moku_puzzle_close(&p);

    // not again
    moku_maker_start(&m, &mistake, 1, 5.0f, 5, &t, &b, &s);
    mu_check(m.running && moku_maker_next(&m) == NULL && !moku_maker_finish(&m, &b) && strcmp(m.message, "Added 0, skipped 1 you have") == 0);

    // and not after it was removed, which also removes the empty set
    mu_check(moku_study_drop(&s, b.list[0].keys[0]) || s.n == 1);
    mu_check(moku_books_open(&b, 0) && moku_books_cut(&b, 0) && b.n == 0);
    moku_maker_start(&m, &mistake, 1, 5.0f, 5, &t, &b, &s);
    mu_check(moku_maker_next(&m) == NULL && m.known == 1);

    // but it is when the whole set was removed, even if it was played
    moku_study_free(&s);
    moku_study_try(&s, moku_puzzle_key_of(&mistake->parent->board, MOKU_BLACK), false, 5, (int[MOKU_WAITS]){ 1, 3, 7, 14, 30 });
    moku_maker_start(&m, &mistake, 1, 5.0f, 5, &t, &b, &s);
    mu_check(moku_maker_next(&m) != NULL && m.known == 0);
    moku_maker_stop(&m, "");
    moku_study_free(&s);

    // two moves later the best move is still the same, so that only makes one puzzle, also the second time
    moku_tree_forward(&t);
    moku_tree_forward(&t);
    moku_node* both[] = { t.cursor, mistake };
    suggest(answer(&t, t.cursor->parent, 1000, 2.0f), &mistake->board, 0.0f, "gc");
    answer(&t, t.cursor, 1000, -9.0f);
    moku_maker_start(&m, both, 2, 5.0f, 5, &t, &b, &s);
    mu_check(think(&m, (float[]){ 2.0f, 2.0f, 2.6f, 0.0f }) == 4 && moku_maker_finish(&m, &b) && strcmp(m.message, "Added 1, skipped 1 repeated") == 0);
    moku_books_find(&b, settings);
    moku_maker_start(&m, both, 2, 5.0f, 5, &t, &b, &s);
    mu_check(think(&m, (float[]){ 2.0f, 2.6f, 0.0f }) == 3 && !moku_maker_finish(&m, &b) && strcmp(m.message, "Added 0, skipped 1 repeated, 1 you have") == 0);
    moku_books_free(&b);
    moku_tree_free(&t);
    mu_end();
}

static int test_skip(void) {
    mu_start();
    moku_tree t;
    moku_node* mistake = play(&t);
    moku_books b = { 0 };
    moku_study s = { 0 };
    moku_maker m = { 0 };
    moku_books_find(&b, "");

    // too many right moves, or it wasn't a mistake after all
    moku_analysis* before = mistake->parent->analysis;
    suggest(before, &mistake->board, 0.1f, "ce");
    suggest(before, &mistake->board, 0.1f, "ec");
    moku_maker_start(&m, &mistake, 1, 5.0f, 5, &t, &b, &s);
    mu_check(think(&m, (float[]){ 2.0f, 2.0f, 2.0f, 2.0f, 2.0f }) == 5 && !moku_maker_finish(&m, &b) && strcmp(m.message, "Added 0, skipped 1 unclear") == 0);
    moku_maker_start(&m, &mistake, 1, 5.0f, 5, &t, &b, &s);
    mu_check(think(&m, (float[]){ -7.0f, -7.0f, -7.0f, -7.0f, -7.0f }) == 5 && !moku_maker_finish(&m, &b) && m.unclear == 1);

    // there is nowhere to save it
    moku_maker_start(&m, &mistake, 1, 5.0f, 5, &t, &b, &s);
    think(&m, (float[]){ 2.0f, 0.0f, 0.0f, 0.0f, 0.0f });
    mu_check(!moku_maker_finish(&m, &b) && strcmp(m.message, "Can't save the puzzles") == 0);

    // katago refuses all of the moves, so the one that was played is the best there is
    moku_maker_start(&m, &mistake, 1, 5.0f, 5, &t, &b, &s);
    for (moku_node* node; (node = moku_maker_next(&m)) != NULL;) node->refused = true;
    mu_check(!moku_maker_finish(&m, &b) && m.unclear == 1);

    // the game changes in the meantime
    moku_maker_start(&m, &mistake, 1, 5.0f, 5, &t, &b, &s);
    moku_tree_forget_analysis(&t);
    think(&m, (float[]){ 2.0f, 0.0f, 0.0f, 0.0f, 0.0f });
    mu_check(!moku_maker_finish(&m, &b) && m.unclear == 0);
    moku_tree_free(&t);

    // rough numbers are looked at again, after which it isn't a mistake
    mistake = play(&t);
    mistake->analysis->enough = 100;
    mistake->parent->analysis->enough = 100;
    moku_maker_start(&m, &mistake, 1, 5.0f, 5, &t, &b, &s);
    mu_check(moku_maker_next(&m) == m.sources[0].before);
    suggest(answer(&m.tree, m.sources[0].before, 1000, 1.0f), &mistake->board, 0.0f, "cc");
    mu_check(moku_maker_next(&m) == m.sources[0].before->first_child);
    answer(&m.tree, m.sources[0].before->first_child, 1000, 0.0f);
    mu_check(moku_maker_next(&m) == NULL && !moku_maker_finish(&m, &b) && m.unclear == 1 && mistake->analysis->enough == 100);

    // or it is, with another best move than before
    moku_maker_start(&m, &mistake, 1, 5.0f, 5, &t, &b, &s);
    suggest(answer(&m.tree, moku_maker_next(&m), 1000, 1.0f), &mistake->board, 0.0f, "fc");
    answer(&m.tree, moku_maker_next(&m), 1000, -9.0f);
    mu_check(moku_maker_next(&m)->point == at(&mistake->board, "fc") && m.n == 1);
    moku_maker_stop(&m, "");

    // a small loss, and a pass as the best move
    mistake->analysis->lead = -2.9f;
    mu_check(!moku_maker_takes(mistake, 5.0f));
    mistake->analysis->lead = -8.0f;
    mistake->parent->analysis->moves[0].point = MOKU_NO_POINT;
    mu_check(!moku_maker_takes(mistake, 5.0f));
    moku_tree_free(&t);
    moku_books_free(&b);
    mu_end();
}

// one that the player chose, without the limits
static int test_one(void) {
    mu_start();
    moku_tree t;
    moku_node* mistake = play(&t);
    moku_books b = { 0 };
    moku_maker m = { 0 };
    moku_books_find(&b, settings);
    while (b.n > 0) moku_books_remove(&b, 0);

    // it lost 2 points, and 4 moves are right
    moku_analysis* before = mistake->parent->analysis;
    suggest(before, &mistake->board, 0.1f, "ce");
    suggest(before, &mistake->board, 0.1f, "ec");
    mistake->analysis->lead = 0.0f;
    mu_check(!moku_maker_takes(mistake, 5.0f));
    moku_maker_start_one(&m, mistake, &t);
    mu_check(think(&m, (float[]){ 2.0f, 2.0f, 0.5f, 2.0f, 2.0f }) == 5 && moku_maker_finish(&m, &b) && strcmp(m.message, "Added it to My mistakes") == 0);
    moku_books_find(&b, settings);
    mu_check(moku_maker_has(mistake, &b) && moku_books_open(&b, 0));

    // the move from the game is wrong, even when another one that lost as much is close
    moku_puzzle p;
    mu_check(moku_puzzle_open(&p, moku_books_puzzle(&b, 0)) && moku_puzzle_play(&p, at(&p.start->board, "cg"), 1.0) && p.close && !p.missed);
    moku_puzzle_retry(&p);
    mu_check(moku_puzzle_play(&p, at(&p.start->board, "gg"), 1.0) && !p.close && p.missed);
    moku_puzzle_close(&p);

    // it was as good as the best one
    moku_maker_start_one(&m, mistake, &t);
    mu_check(think(&m, (float[]){ 0.5f, 0.5f, 0.5f, 0.5f, 0.5f }) == 5 && !moku_maker_finish(&m, &b) && strncmp(m.message, "Not added", 9) == 0);
    moku_books_free(&b);
    moku_tree_free(&t);
    mu_end();
}

static int test_limit(void) {
    mu_start();
    moku_tree t;
    moku_node* mistake = play(&t);
    moku_books b = { 0 };
    moku_study s = { 0 };
    moku_maker m = { 0 };
    moku_books_find(&b, settings);
    while (b.n > 0) moku_books_remove(&b, 0);
    moku_tree_forward(&t);
    moku_node* reply = t.cursor;
    suggest(answer(&t, mistake, 1000, -8.0f), &mistake->board, 0.0f, "dc");
    answer(&t, reply, 1000, 9.0f);
    moku_node* both[] = { reply, mistake };

    // the worst one uses up the only place
    moku_maker_start(&m, both, 2, 5.0f, 1, &t, &b, &s);
    mu_check(m.n == 2 && think(&m, (float[]){ -8.0f }) == 1 && moku_maker_finish(&m, &b) && strcmp(m.message, "Added 1, skipped 1 over the limit") == 0);
    moku_books_find(&b, settings);
    moku_review r = { 0 };
    moku_review_start(&r, &t);
    moku_review_options o = { .least = 5, .most = 3 };
    mu_check(moku_review_update(&r, &t) && moku_maker_room(&r, &o, &b) == 2);
    o.most = 1;
    mu_check(moku_maker_room(&r, &o, &b) == 0);
    moku_maker_start(&m, both, 2, 5.0f, 0, &t, &b, &s);
    mu_check(moku_maker_next(&m) == NULL && !moku_maker_finish(&m, &b) && strcmp(m.message, "Added 0, skipped 1 you have, 1 over the limit") == 0);
    moku_review_reset(&r);
    moku_books_free(&b);
    moku_tree_free(&t);
    mu_end();
}

int main(void) {
    if (system("rm -rf build/test/maker") != 0) return 1; // from the last time
    int failed = 0;
    failed += mu_run(test_make);
    failed += mu_run(test_skip);
    failed += mu_run(test_one);
    failed += mu_run(test_limit);
    return failed != 0;
}
