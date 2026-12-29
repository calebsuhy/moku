// tests for progress and practice
#include "../src/io.h"
#include "../src/study.h"
#include "miniunit.h"

#include <stdlib.h>
#include <string.h>

static const char settings[] = "build/test/study/settings.json";
static const char saved[] = "build/test/study/progress.txt";

// options are the defaults except where a test changes them
static const int waits[MOKU_WAITS] = { 1, 3, 7, 14, 30 };

static int test_today(void) {
    mu_start();
    mu_check(moku_study_today() > 739000 && moku_study_today() < 800000); // from 2023 until 2190
    mu_end();
}

static int test_steps(void) {
    mu_start();
    moku_study s = { 0 };
    moku_study_load(&s, settings);
    mu_check(s.n == 0 && moku_study_find(&s, 5) == NULL);

    // right at once, so it never comes back
    mu_check(moku_study_try(&s, 5, true, 100, waits) && moku_study_find(&s, 5)->solved && moku_study_find(&s, 5)->step == 0);

    // missed, and then right each time it is due
    mu_check(moku_study_try(&s, 3, false, 100, waits) && !moku_study_find(&s, 3)->solved && moku_study_find(&s, 3)->due == 101);
    mu_check(moku_study_try(&s, 3, true, 100, waits) && moku_study_find(&s, 3)->solved && moku_study_find(&s, 3)->due == 101); // too early
    int day = 101;
    const int next[] = { 3, 7, 14, 30 };
    for (int i = 0; i < 4; i++) {
        mu_check(moku_study_try(&s, 3, true, day, waits) && moku_study_find(&s, 3)->due == day + next[i]);
        day += next[i];
    }
    mu_check(moku_study_try(&s, 3, true, day + 5, waits) && moku_study_find(&s, 3)->step == 0);
    mu_check(moku_study_try(&s, 3, false, 500, waits) && moku_study_find(&s, 3)->due == 501 && moku_study_find(&s, 3)->solved);

    mu_check(moku_study_try(&s, 9, false, 500, waits) && moku_study_solve(&s, 9) && moku_study_find(&s, 9)->solved && moku_study_find(&s, 9)->due == 501);

    // it is all there the next time
    moku_study back = { 0 };
    moku_study_load(&back, settings);
    mu_check(back.n == 3 && s.n == 3);
    for (size_t i = 0; i < 3; i++) {
        const moku_record* a = &s.list[i];
        const moku_record* b = &back.list[i];
        mu_check(a->key == b->key && a->solved == b->solved && a->step == b->step && a->due == b->due);
    }
    moku_study_free(&s);
    moku_study_load(&back, "");
    mu_check(back.n == 0 && !moku_study_try(&back, 1, true, 1, waits) && moku_study_find(&back, 1) != NULL); // only until moku closes
    moku_study_free(&back);
    mu_end();
}

static int test_many(void) {
    mu_start();
    moku_study s = { 0 };
    for (uint64_t i = 0; i < 1000; i++) moku_study_try(&s, i * 7919 % 1009 + 1, i % 2 == 0, 1, waits);
    mu_check(s.n == 1000);
    for (size_t i = 1; i < s.n; i++) mu_check(s.list[i - 1].key < s.list[i].key);
    moku_study_free(&s);
    mu_end();
}

// lines that make no sense are left out
static int test_damaged(void) {
    mu_start();
    const char* text = "moku progress 1\n0000000000000001 1 0 0\nnonsense\n\n2 1\n3 7 0 0\n4 0 9 0\n5 0 1 -3\nffffffffffffffff 0 2 739000\n6 0 1 99";
    FILE* file = fopen(saved, "wb");
    mu_check(file != NULL && fputs(text, file) >= 0 && fclose(file) == 0);
    moku_study s = { 0 };
    moku_study_load(&s, settings);
    mu_check(s.n == 3 && moku_study_find(&s, 1)->solved && moku_study_find(&s, UINT64_MAX)->due == 739000);
    file = fopen(saved, "wb");
    mu_check(file != NULL && fputs("something else\n1 1 0 0\n", file) >= 0 && fclose(file) == 0);
    moku_study_load(&s, settings);
    mu_check(s.n == 0);
    moku_study_free(&s);
    mu_end();
}

static moku_pick* out;

// picks with these options, and leaves the result in out
static int pick(const moku_study* s, const moku_books* b, int today, int puzzles, int kind, bool again) {
    moku_study_options o = { .puzzles = puzzles, .kind = kind, .again = again };
    free(out);
    return moku_study_pick(s, b, &o, today, &out);
}

static int test_pick(void) {
    mu_start();
    uint64_t keys[3][20];
    for (int i = 0; i < 60; i++) keys[i / 20][i % 20] = (uint64_t)i + 1;
    keys[0][3] = 0; // one that can't be read
    moku_book list[] = { { "a", 20, keys[0] }, { "b", 20, keys[1] }, { "c", 20, keys[2] } };
    moku_books b = { .list = list, .n = 3 };
    moku_books none = { 0 };
    moku_study s = { 0 };
    mu_check(pick(&s, &b, 50, 10, MOKU_KIND_BOTH, true) == 0 && pick(&s, &none, 50, 0, MOKU_KIND_BOTH, true) == 0);

    // two sets were started, and take turns with new ones
    moku_study_try(&s, keys[0][0], true, 10, waits);
    moku_study_try(&s, keys[2][0], false, 10, waits);
    moku_study_try(&s, keys[2][1], false, 60, waits);
    mu_check(pick(&s, &b, 50, 10, MOKU_KIND_BOTH, true) == 10 && out[0].book == 2 && out[0].at == 0 && out[0].due == 11);
    const size_t next[] = { 1, 2, 2, 3, 4, 4, 5, 5, 6 };
    for (int i = 0; i < 9; i++) mu_check(out[i + 1].book == ((i % 2 == 0) ? 0 : 2) && out[i + 1].at == next[i] && out[i + 1].due == 0);
    mu_check(pick(&s, &b, 50, 10, MOKU_KIND_MISSED, true) == 1 && out[0].due == 11);
    mu_check(pick(&s, &b, 50, 5, MOKU_KIND_NEW, true) == 5 && out[0].due == 0);
    mu_check(pick(&s, &b, 50, 5, MOKU_KIND_MISSED, false) == 5 && out[0].due == 0); // they don't come back
    mu_check(pick(&s, &b, 50, 0, MOKU_KIND_NEW, true) == 1 && pick(&s, &b, 50, 0, MOKU_KIND_NEW, false) == 0);
    mu_check(pick(&s, &b, 50, 1000, MOKU_KIND_BOTH, true) == 37); // all that are left in both

    moku_waiting w = moku_study_waiting(&s, &b, 50);
    mu_check(w.sets == 2 && w.due == 1 && w.new == 36); // without the one that can't be read
    w = moku_study_waiting(&s, &none, 50);
    mu_check(w.sets == 0 && w.due == 0 && w.new == 0);

    // the ones that waited longest come first
    for (int i = 0; i < 20; i++) moku_study_try(&s, keys[1][i], false, 40 - i, waits);
    mu_check(pick(&s, &b, 50, 10, MOKU_KIND_BOTH, true) == 10 && out[0].book == 2);
    for (int i = 1; i < 10; i++) mu_check(out[i].book == 1 && out[i].at == (size_t)(20 - i));
    mu_check(pick(&s, &b, 50, 0, MOKU_KIND_BOTH, true) == 21 && out[20].at == 0);

    // only from sets with a tick
    moku_study_use(&s, &list[1], false);
    mu_check(!moku_study_uses(&s, &list[1]) && pick(&s, &b, 50, 0, MOKU_KIND_BOTH, true) == 1);
    free(out);
    out = NULL;
    moku_study_free(&s);
    mu_end();
}

static int test_sets(void) {
    mu_start();
    uint64_t keys[2][3] = { { 1, 2, 3 }, { 3, 4, 5 } };
    moku_book a = { "a", 3, keys[0] };
    moku_book b = { "b", 3, keys[1] };
    moku_study s = { 0 };
    remove(saved);
    moku_study_load(&s, settings);

    // a set is used once it was started, unless something else was chosen
    mu_check(!moku_study_uses(&s, &a) && moku_study_try(&s, 1, true, 5, waits) && moku_study_uses(&s, &a) && !moku_study_uses(&s, &b));
    mu_check(moku_study_use(&s, &a, false) && moku_study_use(&s, &b, true) && moku_study_try(&s, 2, false, 5, waits));
    moku_study_load(&s, settings);
    mu_check(s.n == 4 && !moku_study_uses(&s, &a) && moku_study_uses(&s, &b));

    // the puzzle in both sets is forgotten in both, and nothing else of the other set
    mu_check(moku_study_try(&s, 3, true, 5, waits) && moku_study_try(&s, 4, true, 5, waits));
    mu_check(moku_study_reset(&s, &a));
    moku_study_load(&s, settings);
    mu_check(s.n == 2 && moku_study_find(&s, 3) == NULL && moku_study_find(&s, 4) != NULL && moku_study_uses(&s, &b));
    mu_check(moku_study_reset(&s, NULL) && s.n == 0 && !moku_study_uses(&s, &b));
    moku_study_load(&s, settings);
    mu_check(s.n == 0);

    // one that was taken out of its set doesn't come back
    mu_check(!moku_study_dropped(&s, 9) && moku_study_try(&s, 9, true, 5, waits) && !moku_study_dropped(&s, 9));
    mu_check(moku_study_try(&s, 9, false, 5, waits) && !moku_study_dropped(&s, 9) && moku_study_drop(&s, 9) && moku_study_dropped(&s, 9));
    moku_study_load(&s, settings);
    mu_check(moku_study_dropped(&s, 9) && moku_study_find(&s, 9)->step == 0);
    mu_check(moku_study_return(&s, 9) && moku_study_find(&s, 9) == NULL && moku_study_return(&s, 9));
    mu_check(moku_study_try(&s, 9, true, 5, waits) && moku_study_return(&s, 9) && moku_study_find(&s, 9) != NULL);
    moku_study_reset(&s, NULL);

    // room is still right after the list got shorter
    for (int round = 0; round < 5; round++) {
        for (uint64_t i = 1; i < 40; i++) moku_study_try(&s, i, true, 5, waits);
        moku_study_reset(&s, &a);
        moku_study_reset(&s, &b);
        mu_check(s.n == 34);
    }
    const int other[MOKU_WAITS] = { 2, 2, 2, 2, 365 };
    mu_check(moku_study_try(&s, 1, false, 5, other) && moku_study_find(&s, 1)->due == 7);
    moku_study_free(&s);
    mu_end();
}

int main(void) {
    if (system("rm -rf build/test/study") != 0) return 1; // from the last time
    int failed = 0;
    failed += mu_run(test_today);
    failed += mu_run(test_steps);
    failed += mu_run(test_many);
    failed += mu_run(test_damaged);
    failed += mu_run(test_pick);
    failed += mu_run(test_sets);
    return failed != 0;
}
