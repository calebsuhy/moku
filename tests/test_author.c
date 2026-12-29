// tests for making a puzzle from a position
#include "../src/author.h"
#include "../src/books.h"
#include "../src/puzzle.h"
#include "../src/setup.h"
#include "../src/sgf.h"
#include "miniunit.h"

#include <stdlib.h>
#include <string.h>

// helpers

static moku_tree parsed(const char* text) {
    moku_tree t;
    moku_sgf_error error;
    if (!moku_sgf_parse(&t, text, &error)) abort();
    return t;
}

static int at(const moku_puzzle* p, const char* text) {
    return moku_sgf_point(&p->start->board, text);
}

static const char* comment(const moku_node* node) {
    const moku_prop* prop = moku_tree_prop(node, "C");
    return (prop != NULL) ? prop->values->text : "";
}

// tests

static int test_answer(void) {
    mu_start();
    moku_tree t = parsed("(;SZ[5];B[aa];W[bb])");
    mu_check(!moku_setup_set_answer(&t, MOKU_ANSWER_CORRECT)); // the start is no move
    moku_tree_forward(&t);
    mu_check(moku_setup_answer(t.cursor) == MOKU_ANSWER_NONE && !moku_setup_set_answer(&t, MOKU_ANSWER_NONE));
    mu_check(moku_setup_set_answer(&t, MOKU_ANSWER_CORRECT) && moku_setup_answer(t.cursor) == MOKU_ANSWER_CORRECT && moku_puzzle_is_correct(t.cursor));
    mu_check(moku_setup_set_answer(&t, MOKU_ANSWER_CLOSE) && moku_setup_answer(t.cursor) == MOKU_ANSWER_CLOSE && moku_tree_prop(t.cursor, "TE") == NULL);
    mu_check(moku_tree_undo(&t) && moku_setup_answer(t.cursor) == MOKU_ANSWER_CORRECT);
    mu_check(moku_setup_set_answer(&t, MOKU_ANSWER_NONE) && moku_setup_answer(t.cursor) == MOKU_ANSWER_NONE);
    moku_tree_free(&t);
    mu_end();
}

static int test_role(void) {
    mu_start();
    moku_tree t = parsed("(;SZ[9];B[aa];W[bb](;B[cc];W[dd];B[ee]TE[1];W[ff])(;B[cd];W[ce])(;B[dc]" MOKU_CLOSE "[1]))");
    const moku_node* start = t.root->first_child->first_child;
    const moku_node* solution = start->first_child;
    moku_node* miss = solution->next_sibling;
    mu_check(moku_author_role(t.root) == MOKU_ROLE_START && moku_author_role(start) == MOKU_ROLE_LEADS && moku_author_role(solution) == MOKU_ROLE_LEADS);
    mu_check(moku_author_role(solution->first_child->first_child) == MOKU_ROLE_CORRECT && moku_author_role(solution->first_child->first_child->first_child) == MOKU_ROLE_AFTER);
    mu_check(moku_author_role(miss) == MOKU_ROLE_MISS && moku_author_role(miss->first_child) == MOKU_ROLE_WHY && moku_author_role(miss->next_sibling) == MOKU_ROLE_CLOSE);

    t.cursor = miss->next_sibling;
    moku_tree_pass(&t);
    mu_check(moku_author_role(t.cursor) == MOKU_ROLE_WHY);

    // another reply isn't a mistake, and nothing is before there is a solution
    t.cursor = (moku_node*)solution;
    moku_tree_play(&t, MOKU_WHITE, moku_sgf_point(&t.cursor->board, "hh"));
    mu_check(moku_author_role(t.cursor) == MOKU_ROLE_OPEN);
    t.cursor = solution->first_child->first_child;
    mu_check(moku_setup_set_answer(&t, MOKU_ANSWER_NONE) && moku_author_role(miss) == MOKU_ROLE_OPEN && moku_author_role(solution) == MOKU_ROLE_OPEN);
    moku_tree_free(&t);
    mu_end();
}

static int test_write(void) {
    mu_start();
    // the puzzle starts after white's first move, in a game with a name, a bad move, and marks
    moku_tree t = parsed("(;SZ[9]PB[Lee]KM[6.5]AB[cc];B[aa];W[ba]BM[1]C[Find \\] it]LB[cc:x](;B[ab]C[no];W[bb];B[dd];W[ee])"
        "(;B[bb]C[yes];W[ca](;B[da]TE[1];W[ii])(;B[db]" MOKU_CLOSE "[1];W[da];B[ea]))(;B[hh]))");
    moku_tree_forward(&t);
    moku_tree_forward(&t);
    const moku_node* start = moku_author_start(t.cursor);
    moku_lines lines = moku_author_count(start);
    mu_check(start == t.cursor && lines.correct == 1 && lines.close == 1 && lines.wrong == 2);
    char* text = moku_author_write(start);
    mu_check(text != NULL && strstr(text, "Lee") == NULL && strstr(text, "BM") == NULL && strstr(text, "KM") == NULL && strstr(text, "PL[B]") != NULL);

    moku_puzzle p;
    mu_check(moku_puzzle_open(&p, text) && p.marked && p.color == MOKU_BLACK && moku_puzzle_key(&p) == moku_puzzle_key_of(&start->board, MOKU_BLACK));
    mu_check(strcmp(comment(p.start), "Find \\] it") == 0 && strcmp(moku_tree_prop(p.start, "LB")->values->text, "cc:x") == 0 && strcmp(moku_tree_prop(p.start, "CR")->values->text, "ba") == 0);
    mu_check(moku_puzzle_play(&p, at(&p, "ab"), 1.0) && p.state == MOKU_PUZZLE_WRONG && !p.close && strcmp(comment(p.tree.cursor), "no") == 0);
    mu_check(moku_puzzle_update(&p, 9.0) && p.tree.cursor->point == at(&p, "bb"));
    moku_puzzle_retry(&p);
    mu_check(moku_puzzle_play(&p, at(&p, "bb"), 1.0) && moku_puzzle_update(&p, 9.0) && moku_puzzle_play(&p, at(&p, "db"), 9.0) && p.close);
    moku_puzzle_retry(&p);
    mu_check(moku_puzzle_play(&p, at(&p, "da"), 9.0) && p.state == MOKU_PUZZLE_SOLVED);
    moku_puzzle_close(&p);
    free(text);
    moku_tree_free(&t);

    // white plays first, on a board where only stones were put, some of them in a node of their own
    t = parsed("(;SZ[5];AB[aa][bb]AW[cc]PL[W];W[dd]C[Correct])");
    start = moku_author_start(t.root);
    mu_check(start == t.root->first_child && moku_author_count(start).correct == 1);
    text = moku_author_write(start);
    mu_check(text != NULL && strstr(text, "PL[W]") != NULL && strstr(text, "CR") == NULL && moku_puzzle_open(&p, text) && p.color == MOKU_WHITE);
    mu_check(moku_puzzle_play(&p, at(&p, "dd"), 1.0) && p.state == MOKU_PUZZLE_SOLVED);
    moku_puzzle_close(&p);
    free(text);
    moku_tree_free(&t);

    // nothing to play
    t = parsed("(;SZ[5];AB[aa])");
    mu_check(moku_author_write(moku_author_start(t.root)) == NULL && moku_author_count(moku_author_start(t.root)).wrong == 0);
    moku_tree_free(&t);
    mu_end();
}

// a game that goes on for long is cut
static int test_cut(void) {
    mu_start();
    moku_tree t;
    mu_check(moku_tree_init(&t, 19));
    for (int i = 0; i < 300; i++) moku_tree_play(&t, (i % 2 == 0) ? MOKU_BLACK : MOKU_WHITE, moku_board_point(&t.root->board, i % 19, i / 19));
    moku_tree_start(&t);
    for (int i = 0; i < 50; i++) moku_tree_forward(&t);
    moku_node* start = t.cursor;
    for (int i = 0; i < 20; i++) moku_tree_forward(&t);
    moku_setup_set_answer(&t, MOKU_ANSWER_CORRECT);
    t.cursor = start->first_child;
    moku_tree_play(&t, t.cursor->board.to_move, moku_board_point(&t.root->board, 18, 18));
    for (int i = 0; i < 15; i++) moku_tree_pass(&t);
    char* text = moku_author_write(start);
    moku_tree back = parsed(text);
    int main_line = 0;
    int other = 0;
    for (const moku_node* node = back.root->first_child; node != NULL; node = node->first_child) main_line++;
    for (const moku_node* node = back.root->first_child->last_child; node != NULL; node = node->first_child) other++;
    mu_check(main_line == 30 && other == 10);
    moku_tree_free(&back);
    free(text);
    moku_tree_free(&t);
    mu_end();
}

static int test_names(void) {
    mu_start();
    moku_books b = { 0 };
    moku_books_find(&b, "build/test/author/settings.json");
    const char* puzzle = "(;SZ[5];B[aa])";
    const char* bad[] = { "", ".hidden", "a/b", "a\\b", "a:b", "../up" };
    for (int i = 0; i < 6; i++) mu_check(!moku_books_append(&b, bad[i], puzzle));
    mu_check(moku_books_append(&b, "My Set", puzzle));
    moku_books_find(&b, "build/test/author/settings.json");
    mu_check(b.n == 1 && moku_books_named(&b, "my set") == 0 && moku_books_named(&b, "my") == -1 && moku_books_append(&b, "MY SET", puzzle));
    moku_books_find(&b, "build/test/author/settings.json");
    mu_check(b.n == 1 && b.list[0].n == 2 && strcmp(b.list[0].name, "My Set") == 0);
    moku_books_free(&b);
    mu_end();
}

int main(void) {
    if (system("rm -rf build/test/author") != 0) return 1; // from the last time
    int failed = 0;
    failed += mu_run(test_answer);
    failed += mu_run(test_role);
    failed += mu_run(test_write);
    failed += mu_run(test_cut);
    failed += mu_run(test_names);
    return failed != 0;
}
