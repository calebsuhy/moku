// tests for keeping katago's numbers in a game's file
#include "../src/analysis.h"
#include "../src/review.h"
#include "../src/saved.h"
#include "../src/sgf.h"
#include "miniunit.h"

#include <stdlib.h>
#include <string.h>

#define GAME "(;SZ[9]KM[6.5]RU[Japanese];B[cc];W[gg](;B[];W[ee])(;B[dd]))"

// helpers

static bool parse(moku_tree* t, const char* text) {
    moku_sgf_error error;
    return moku_sgf_parse(t, text, &error);
}

// the file for t, which the caller frees
static char* written(const moku_tree* t) {
    FILE* file = tmpfile();
    if (file == NULL) abort();
    moku_sgf_write(t, file);
    long size = ftell(file);
    char* text = calloc((size_t)size + 1, 1);
    rewind(file);
    if (text == NULL || fread(text, 1, (size_t)size, file) != (size_t)size) abort();
    fclose(file);
    return text;
}

static float between(float low, float high) {
    return low + (high - low) * ((float)rand() / (float)RAND_MAX);
}

static int any_point(const moku_board* b) {
    int i = rand() % (b->n * b->n + 1);
    return (i == b->n * b->n) ? MOKU_NO_POINT : moku_board_point(b, i % b->n, i / b->n);
}

// numbers like the ones katago gives
static void think(moku_tree* t, moku_node* node) {
    const moku_board* b = &node->board;
    moku_analysis* a = moku_arena_push(&t->arena, sizeof(*a));
    if (a == NULL) abort();
    a->visits = rand() % 2000;
    a->enough = a->visits + rand() % 10;
    a->done = rand() % 2 == 0;
    a->winrate = between(0.0f, 1.0f);
    a->lead = between(-60.0f, 60.0f);
    for (int i = 0; i < b->n * b->n; i++) a->owner[moku_board_point(b, i % b->n, i / b->n)] = (float)(rand() % 61 - 30) / 30;
    a->n_moves = rand() % (MOKU_SUGGESTIONS_MAX + 1);
    for (int i = 0; i < a->n_moves; i++) {
        moku_suggestion* move = &a->moves[i];
        *move = (moku_suggestion){ .point = any_point(b), .visits = rand() % 1000, .winrate = between(0.0f, 1.0f), .lead = between(-60.0f, 60.0f) };
        float lost = (b->to_move == MOKU_BLACK) ? a->moves[0].lead - move->lead : move->lead - a->moves[0].lead;
        move->lost = (lost > 0.0f) ? lost : 0.0f;
        move->n_line = rand() % (MOKU_LINE_MAX + 1);
        for (int k = 0; k < move->n_line; k++) move->line[k] = any_point(b);
    }
    node->analysis = a;
}

static void think_all(moku_tree* t) {
    for (moku_node* node = t->root; node != NULL; node = moku_tree_walk(node, t->root)) think(t, node);
}

static bool same(const moku_analysis* a, const moku_analysis* b) {
    if (a->visits != b->visits || a->enough != b->enough || a->done != b->done || a->winrate != b->winrate || a->lead != b->lead
        || a->n_moves != b->n_moves || memcmp(a->owner, b->owner, sizeof(a->owner)) != 0) {
        return false;
    }
    for (int i = 0; i < a->n_moves; i++) {
        const moku_suggestion* x = &a->moves[i];
        const moku_suggestion* y = &b->moves[i];
        if (x->point != y->point || x->visits != y->visits || x->winrate != y->winrate || x->lead != y->lead || x->lost != y->lost
            || x->n_line != y->n_line || memcmp(x->line, y->line, sizeof(x->line)) != 0) {
            return false;
        }
    }
    return true;
}

// puts new in place of the first old in text, which the caller frees
static char* replaced(const char* text, const char* old, const char* new) {
    const char* at = strstr(text, old);
    if (at == NULL) abort();
    size_t size = strlen(text) + strlen(new) + 1;
    char* out = malloc(size);
    if (out == NULL) abort();
    snprintf(out, size, "%.*s%s%s", (int)(at - text), text, new, at + strlen(old));
    return out;
}

// how many positions have numbers
static int known(const moku_tree* t) {
    int n = 0;
    for (const moku_node* node = t->root; node != NULL; node = moku_tree_walk(node, t->root)) n += node->analysis != NULL;
    return n;
}

// tests

static int test_same(void) {
    mu_start();
    const char* games[] = { GAME, "(;SZ[2])", "(;SZ[19]AB[aa][ss]AW[jj]PL[W]KM[0];W[kk];B[];AB[qq];W[qr])", "(;SZ[5]HA[2];B[aa];W[ab];B[bb];W[ea];B[ac])" };
    for (int i = 0; i < 400; i++) {
        moku_tree t, back;
        mu_check(parse(&t, games[i % 4]));
        think_all(&t);
        char* text = written(&t);
        mu_check(parse(&back, text));
        const moku_node* a = t.root;
        const moku_node* b = back.root;
        for (; a != NULL && b != NULL; a = moku_tree_walk(a, t.root), b = moku_tree_walk(b, back.root)) {
            mu_check(b->analysis != NULL && same(a->analysis, b->analysis) && moku_tree_prop(b, MOKU_SAVED) == NULL);
        }
        mu_check(a == NULL && b == NULL && !back.changed);
        char* again = written(&back);
        mu_check(strcmp(text, again) == 0);
        free(text);
        free(again);
        moku_tree_free(&t);
        moku_tree_free(&back);
    }
    mu_end();
}

// numbers about another position are left out, and the game still opens
static int test_other(void) {
    mu_start();
    moku_tree t, back;
    mu_check(parse(&t, GAME));
    think_all(&t);
    char* text = written(&t);
    const struct {
        const char* old;
        const char* new;
        int left; // positions that are still as they were
    } edits[] = { { "KM[6.5]", "KM[7.5]", 0 }, { "Japanese", "Chinese", 0 }, { "B[cc]", "B[cd]", 1 }, { ";W[gg]", ";W[gg]C[good]", 6 } };
    for (size_t i = 0; i < sizeof(edits) / sizeof(edits[0]); i++) {
        char* edited = replaced(text, edits[i].old, edits[i].new);
        mu_check(parse(&back, edited));
        mu_check(back.n_nodes == t.n_nodes && known(&back) == edits[i].left);
        moku_tree_free(&back);
        free(edited);
    }
    free(text);
    moku_tree_free(&t);
    mu_end();
}

// a newer version stays in the file until there are numbers of our own
static int test_newer(void) {
    mu_start();
    moku_tree t;
    mu_check(parse(&t, "(;SZ[9]MOKU[2 something new][else])"));
    mu_check(t.root->analysis == NULL);
    char* text = written(&t);
    mu_check(strstr(text, "MOKU[2 something new][else]") != NULL);
    free(text);
    think(&t, t.root);
    text = written(&t);
    mu_check(strstr(text, "new") == NULL && strstr(text, "MOKU[1 ") != NULL);
    free(text);
    moku_tree_free(&t);
    mu_end();
}

// damaged numbers never crash or stop a game from opening
static int test_damaged(void) {
    mu_start();
    moku_tree t;
    mu_check(parse(&t, GAME));
    think_all(&t);
    char* text = written(&t);
    size_t length = strlen(text);
    char* damaged = malloc(length + 1);
    mu_check(damaged != NULL);
    int opened = 0;
    for (int i = 0; i < 20000; i++) {
        memcpy(damaged, text, length + 1);
        // only inside the property, so the game itself is fine
        char* start = damaged;
        for (int skip = rand() % 6; skip >= 0; skip--) start = strstr(start, "MOKU[") + 5;
        size_t size = (size_t)(strstr(start, "]\n") - start);
        for (int k = rand() % 3; k >= 0; k--) {
            char* at = start + rand() % (int)size;
            if (*at != ']' && *at != '[') *at = "0129-. azAZxn,e:"[rand() % 16];
        }
        if (rand() % 4 == 0) {
            char* cut = start + rand() % (int)size; // or it ends early
            memmove(cut, start + size, strlen(start + size) + 1);
        }
        moku_tree back;
        if (!parse(&back, damaged)) {
            continue;
        }
        opened++;
        for (const moku_node* node = back.root; node != NULL; node = moku_tree_walk(node, back.root)) {
            const moku_analysis* a = node->analysis;
            if (a == NULL) continue;
            mu_check(a->n_moves >= 0 && a->n_moves <= MOKU_SUGGESTIONS_MAX && a->winrate >= 0.0f && a->winrate <= 1.0f && a->visits >= 0);
            for (int m = 0; m < a->n_moves; m++) {
                int p = a->moves[m].point;
                mu_check(p == MOKU_NO_POINT || (p >= 0 && p < MOKU_BOARD_CELLS && node->board.cells[p] != MOKU_BORDER));
            }
        }
        free(written(&back));
        moku_tree_free(&back);
    }
    mu_check(opened > 19900); // a cut in the middle of a value can take its bracket with it
    free(damaged);
    free(text);
    moku_tree_free(&t);
    mu_end();
}

// a finished review is still about the same line after the game was saved, and moves tried after it aren't on it
static int test_review(void) {
    mu_start();
    moku_tree t, back;
    mu_check(parse(&t, GAME));
    moku_review r = { 0 };
    moku_review_options o = { .visits = 10, .mistakes = 3 };
    moku_node* fork = t.root->first_child->first_child;
    t.cursor = fork->last_child; // the variation
    moku_review_start(&r, &t);
    mu_check(!t.changed);
    int visits;
    for (moku_node* node; (node = moku_review_next(&r, &t, &o, &visits)) != NULL; node->analysis->enough = visits) think(&t, node);
    mu_check(t.changed && !r.running);

    char* text = written(&t);
    mu_check(parse(&back, text));
    free(text);
    moku_review q = { 0 };
    moku_review_restore(&q, &back);
    mu_check(moku_review_update(&q, &back) && q.n_line == 4 && q.line[3] == back.root->first_child->first_child->last_child);
    mu_check(moku_review_progress(&q, &o).visits == 0.0);
    back.cursor = q.line[3];
    mu_check(moku_tree_play(&back, MOKU_WHITE, moku_board_point(&back.cursor->board, 7, 7)) && moku_review_update(&q, &back) && q.n_line == 4);

    // reviewing another line moves the mark
    back.cursor = back.root->first_child->first_child->first_child;
    moku_review_start(&q, &back);
    for (moku_node* node; (node = moku_review_next(&q, &back, &o, &visits)) != NULL; node->analysis->enough = visits) think(&back, node);
    text = written(&back);
    const char* mark = strstr(text, "MOKUEND");
    mu_check(mark != NULL && strstr(mark + 1, "MOKUEND") == NULL);
    free(text);
    moku_review_reset(&r);
    moku_review_reset(&q);
    moku_tree_free(&t);
    moku_tree_free(&back);
    mu_end();
}

int main(void) {
    int failed = 0;
    failed += mu_run(test_same);
    failed += mu_run(test_other);
    failed += mu_run(test_newer);
    failed += mu_run(test_damaged);
    failed += mu_run(test_review);
    return failed != 0;
}
