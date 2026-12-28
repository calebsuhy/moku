// edit tests
#include "../src/edit.h"
#include "miniunit.h"

#include <math.h>
#include <stdlib.h>

// helpers

static moku_edit e; // static since it is large

// every character is 10 wide, except for line breaks
static float width(int codepoint) { return (codepoint == '\n') ? 0.0f : 10.0f; }

static void start(const char* text) {
    e = (moku_edit){ 0 };
    moku_edit_insert(&e, text, (int)strlen(text));
}

// the lines of the text, joined by '|', when they are at most n characters wide
static const char* lines(int n) {
    static char out[2 * MOKU_EDIT_MAX];
    size_t length = 0;
    for (int from = 0; from != -1;) {
        int next = moku_edit_line_after(&e, from, (float)n * 10.0f, width);
        int end = (next == -1) ? e.length : next;
        for (int i = from; i < end; i++) out[length++] = (e.text[i] == '\n') ? '/' : e.text[i];
        out[length++] = (next == -1) ? '\0' : '|';
        from = next;
    }
    return out;
}

// tests

static int test_characters(void) {
    mu_start();
    const char* text = "a\xc3\xa9\xe6\x97\xa5\xf0\x9f\x98\x80z";
    int expected[] = { 'a', 0xe9, 0x65e5, 0x1f600, 'z' };
    int starts[] = { 0, 1, 3, 6, 10, 11 };
    int i = 0;
    int c;
    for (int k = 0; k < 5; k++) {
        mu_check(i == starts[k]);
        i = moku_edit_next(text, i, &c);
        mu_check(c == expected[k] && i == starts[k + 1]);
        mu_check(moku_edit_prev(text, i) == starts[k]);
    }
    mu_check(moku_edit_prev(text, 0) == 0);

    // bytes that are not utf-8 count one by one
    const char* bad[] = { "\xff", "\x80", "\xc3", "\xe6\x97", "\xf0\x9f\x98", "\xc0\x80", "\xf5\x80\x80\x80", "\xe9t\xe9" };
    for (size_t k = 0; k < sizeof bad / sizeof bad[0]; k++) {
        mu_check(moku_edit_next(bad[k], 0, &c) == 1 && c == '?');
        int end = (int)strlen(bad[k]);
        mu_check(moku_edit_prev(bad[k], end) == end - 1);
    }
    mu_end();
}

static int test_insert(void) {
    mu_start();
    start("hello");
    mu_check(e.changed && e.cursor == 5);
    moku_edit_move(&e, 0, false);
    moku_edit_insert(&e, "oh ", 3);
    mu_check_strings_equal(e.text, "oh hello");
    mu_check(e.cursor == 3 && e.anchor == 3 && e.length == 8);

    // a selection made in either direction is replaced
    moku_edit_move(&e, 8, true);
    int from;
    int to;
    moku_edit_selection(&e, &from, &to);
    mu_check(from == 3 && to == 8);
    moku_edit_insert(&e, "no", 2);
    mu_check_strings_equal(e.text, "oh no");
    moku_edit_move(&e, 0, true);
    moku_edit_insert(&e, "", 0);
    mu_check(e.length == 0 && e.text[0] == '\0');
    e.changed = false;
    moku_edit_insert(&e, "", 0);
    mu_check(!e.changed);
    moku_edit_insert(&e, "x", 1);
    e.changed = false;
    moku_edit_move(&e, 0, true);
    moku_edit_insert(&e, "", 0); // deleting is a change too
    mu_check(e.changed && e.length == 0);
    e.changed = false;

    // the most that fits
    static char big[MOKU_EDIT_MAX];
    memset(big, 'x', sizeof big);
    mu_check(!moku_edit_insert(&e, big, MOKU_EDIT_MAX) && e.length == 0 && !e.changed);
    mu_check(moku_edit_insert(&e, big, MOKU_EDIT_MAX - 1) && e.text[MOKU_EDIT_MAX - 1] == '\0');
    mu_check(!moku_edit_insert(&e, "x", 1));
    moku_edit_move(&e, e.length - 1, true);
    mu_check(moku_edit_insert(&e, "y", 1) && e.length == MOKU_EDIT_MAX - 1);
    mu_end();
}

static int test_lines(void) {
    mu_start();
    start("");
    mu_check_strings_equal(lines(5), "");
    start("one two three");
    mu_check_strings_equal(lines(20), "one two three");
    mu_check_strings_equal(lines(7), "one two |three"); // the space hangs past the edge
    mu_check_strings_equal(lines(6), "one |two |three");
    start("a\n\nb\n");
    mu_check_strings_equal(lines(5), "a/|/|b/|");
    start("abcdefgh ij");
    mu_check_strings_equal(lines(3), "abc|def|gh |ij");
    mu_check_strings_equal(lines(0), "a|b|c|d|e|f|g|h |i|j"); // always moves on, however narrow
    mu_end();
}

static int test_positions(void) {
    mu_start();
    start("one two three\nfour");
    int line;
    float x;
    mu_check(moku_edit_find(&e, 0, 70.0f, width, &line, &x) == 0 && line == 0 && x == 0.0f);
    mu_check(moku_edit_find(&e, 5, 70.0f, width, &line, &x) == 0 && line == 0 && x == 50.0f);
    mu_check(moku_edit_find(&e, 8, 70.0f, width, &line, &x) == 8 && line == 1 && x == 0.0f);
    mu_check(moku_edit_find(&e, 13, 70.0f, width, &line, &x) == 8 && line == 1 && x == 50.0f); // before the break
    mu_check(moku_edit_find(&e, 18, 70.0f, width, &line, &x) == 14 && line == 2 && x == 40.0f);

    mu_check(moku_edit_at(&e, 0, 0.0f, 70.0f, width) == 0);
    mu_check(moku_edit_at(&e, 0, 14.0f, 70.0f, width) == 1 && moku_edit_at(&e, 0, 16.0f, 70.0f, width) == 2);
    mu_check(moku_edit_at(&e, 0, INFINITY, 70.0f, width) == 7); // still on the first line
    mu_check(moku_edit_at(&e, 1, INFINITY, 70.0f, width) == 13);
    mu_check(moku_edit_at(&e, 2, INFINITY, 70.0f, width) == 18);
    mu_check(moku_edit_at(&e, -3, 21.0f, 70.0f, width) == 2 && moku_edit_at(&e, 99, 21.0f, 70.0f, width) == 16);
    mu_check(moku_edit_at(&e, 1, -5.0f, 70.0f, width) == 8);
    mu_end();
}

// random edits of random bytes, where finding a position and going back to it has to agree
static int test_random(void) {
    mu_start();
    unsigned int seed = 7;
    start("");
    for (int i = 0; i < 20000; i++) {
        seed = seed * 1103515245u + 12345u;
        unsigned int r = seed >> 16;
        const char* pieces[] = { "a", " ", "\n", "\xc3\xa9", "\xe6\x97\xa5", "\xff", "\xe9", "word ", "", "\xf0\x9f\x98\x80" };
        const char* piece = pieces[r % 10];
        moku_edit_insert(&e, piece, (int)strlen(piece));
        int to = e.cursor;
        int c;
        for (unsigned int k = 0; k < (r >> 4) % 6; k++) {
            if (r & 0x400) to = moku_edit_prev(e.text, to);
            else if (to < e.length) to = moku_edit_next(e.text, to, &c);
        }
        moku_edit_move(&e, to, (r & 0x3800) == 0);
        if (e.length > 300) start("");

        int line;
        float x;
        float max = (float)(r % 20) * 10.0f;
        moku_edit_find(&e, e.cursor, max, width, &line, &x);
        mu_check(e.cursor >= 0 && e.cursor <= e.length && (int)strlen(e.text) == e.length);
        mu_check(moku_edit_at(&e, line, x, max, width) == e.cursor);
    }
    mu_end();
}

int main(void) {
    int failed = 0;
    failed += mu_run(test_characters);
    failed += mu_run(test_insert);
    failed += mu_run(test_lines);
    failed += mu_run(test_positions);
    failed += mu_run(test_random);
    return failed != 0;
}
