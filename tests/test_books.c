// tests for the sets of puzzles
#include "../src/books.h"
#include "../src/io.h"
#include "../src/puzzle.h"
#include "../src/sgf.h"
#include "miniunit.h"

#include <stdlib.h>
#include <string.h>

static const char folder[] = "build/test/books";
static const char settings[] = "build/test/books/config/settings.json";

static const char* path(const char* name) {
    static char out[256];
    snprintf(out, sizeof(out), "%s/%s", folder, name);
    return out;
}

static void put(const char* name, const char* text) {
    moku_io_make_folders(path(name));
    FILE* file = fopen(path(name), "wb");
    if (file == NULL || fputs(text, file) < 0 || fclose(file) != 0) abort();
}

static int test_games(void) {
    mu_start();
    size_t starts[2];
    mu_check(moku_sgf_games("", NULL, 0) == 0 && moku_sgf_games("nothing ) here [", NULL, 0) == 0);
    const char* text = "text (;C[a \\] ( b](;B[aa])(;B[bb])) [ (;C[)(]) (;";
    mu_check(moku_sgf_games(text, starts, 2) == 3 && starts[0] == 5 && text[starts[1]] == '(' && strncmp(text + starts[1], "(;C[)(])", 8) == 0);
    mu_check(moku_sgf_games("(;C[never ends \\", NULL, 0) == 1);
    mu_end();
}

static int test_add(void) {
    mu_start();
    moku_books b = { 0 };
    moku_books_find(&b, settings);
    mu_check(b.n == 0 && b.open == -1 && !moku_books_open(&b, 0));

    // a file with three puzzles, and something in between that isn't one
    put("from/Two eyes.sgf", "(;SZ[5];B[aa])\n(;SZ[5])(;SZ[5];B[bb]) and (;SZ[5]AB[zz];B[aa])\n(;SZ[9];W[cc])");
    mu_check(moku_books_add(&b, path("from/Two eyes.sgf")));
    moku_books_find(&b, settings);
    mu_check(b.n == 1 && strcmp(b.list[0].name, "Two eyes") == 0 && b.list[0].n == 3 && moku_books_open(&b, 0));
    const char* points[] = { "aa", "bb", "cc" };
    for (size_t i = 0; i < 3; i++) {
        moku_puzzle p;
        mu_check(moku_puzzle_open(&p, moku_books_puzzle(&b, i)) && p.start->first_child->point == moku_sgf_point(&p.start->board, points[i]));
        moku_puzzle_close(&p);
    }
    mu_check(!moku_books_add(&b, path("from/two EYES.SGF")) && strstr(b.message, "already") != NULL);

    // a folder of them, where 10 comes after 9
    put("from/easy/p10.sgf", "(;SZ[10];B[aa])");
    put("from/easy/p9.SGF", "(;SZ[9];B[aa])");
    put("from/easy/p011.sgf", "(;SZ[11];B[aa])");
    put("from/easy/notes.txt", "(;SZ[5];B[aa])");
    put("from/easy/broken.sgf", "(;SZ[5];B[aa");
    mu_check(moku_books_add(&b, path("from/easy/")));
    moku_books_find(&b, settings);
    mu_check(b.n == 2 && strcmp(b.list[0].name, "easy") == 0 && moku_books_open(&b, 0) && b.list[0].n == 3);
    for (size_t i = 0; i < 3; i++) {
        moku_puzzle p;
        mu_check(moku_puzzle_open(&p, moku_books_puzzle(&b, i)) && p.start->board.n == 9 + (int)i);
        moku_puzzle_close(&p);
    }

    // removing one, even when its file is gone, leaves the others and the file it came from
    put("config/puzzles/last.SGF", "(;SZ[7];B[aa])");
    moku_books_find(&b, settings);
    mu_check(b.n == 3 && moku_books_open(&b, 1) && moku_books_remove(&b, 1) && b.n == 2 && b.open == -1);
    mu_check(strcmp(b.list[0].name, "easy") == 0 && strcmp(b.list[1].name, "Two eyes") == 0 && moku_books_open(&b, 1));
    mu_check(remove(path("config/puzzles/easy.sgf")) == 0 && moku_books_remove(&b, 0) && b.n == 1);
    moku_books_find(&b, settings);
    mu_check(b.n == 1 && strcmp(b.list[0].name, "Two eyes") == 0 && moku_books_add(&b, path("from/easy")));

    // adding to a set, and taking puzzles out of it
    mu_check(moku_books_append(&b, "mine", "(;SZ[5];B[aa])") && moku_books_append(&b, "mine", "(;SZ[6];B[aa])(;SZ[7];B[aa])"));
    moku_books_find(&b, settings);
    mu_check(b.n == 3 && strcmp(b.list[1].name, "mine") == 0 && b.list[1].n == 3 && !moku_books_cut(&b, 0) && moku_books_open(&b, 1));
    uint64_t last = b.list[1].keys[2];
    mu_check(moku_books_has(&b, last) && !moku_books_has(&b, last + 1));
    mu_check(moku_books_cut(&b, 1) && b.open == 1 && b.list[1].n == 2 && b.list[1].keys[1] == last);
    mu_check(moku_books_cut(&b, 1) && b.list[1].n == 1 && strcmp(moku_books_puzzle(&b, 0), "(;SZ[5];B[aa])\n") == 0);
    mu_check(moku_books_cut(&b, 0) && b.n == 2 && b.open == -1);
    put("config/puzzles/big.sgf", "");
    mu_check(moku_books_append(&b, "big", "(;SZ[5];B[aa])")); // an empty file is as good as none

    // nothing to add
    put("from/empty.sgf", "no games");
    mu_check(!moku_books_add(&b, path("from/empty.sgf")) && !moku_books_add(&b, path("missing.sgf")) && !moku_books_add(&b, ""));
    moku_books_free(&b);
    moku_books_find(&b, "");
    mu_check(b.n == 0 && !moku_books_add(&b, path("from/Two eyes.sgf")));
    moku_books_free(&b);
    mu_end();
}

int main(void) {
    if (system("rm -rf build/test/books") != 0) return 1; // from the last time
    int failed = 0;
    failed += mu_run(test_games);
    failed += mu_run(test_add);
    return failed != 0;
}
