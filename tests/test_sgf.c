// sgf tests
#define _XOPEN_SOURCE 700 // for setrlimit
#include "../src/sgf.h"
#include "miniunit.h"

#include <signal.h>
#include <stdlib.h>
#include <sys/resource.h>

#define SAMPLE "testdata/sample.sgf"

// helpers

static moku_sgf_error error; // from the last parse or load

static bool parse(moku_tree* t, const char* text) { return moku_sgf_parse(t, text, &error); }

// what is on the point with these two letters, such as "ee"
static int cell(const moku_node* node, const char* point) {
    return node->board.cells[moku_board_point(&node->board, point[0] - 'a', point[1] - 'a')];
}

// whether node is this move
static bool is_move(const moku_node* node, int color, const char* point) {
    return node != NULL && node->color == color
        && node->point == moku_board_point(&node->board, point[0] - 'a', point[1] - 'a');
}

// the first value of a property, or "" when node does not have it
static const char* value(const moku_node* node, const char* id) {
    const moku_prop* prop = moku_tree_prop(node, id);
    return (prop == NULL) ? "" : prop->values->text;
}

// the tree as sgf text, which the caller frees
static char* written(const moku_tree* t) {
    FILE* file = tmpfile(); // deleted by the system when it is closed
    moku_sgf_write(t, file);
    long size = ftell(file);
    char* text = calloc((size_t)size + 1, 1);
    rewind(file);
    size_t got = fread(text, 1, (size_t)size, file);
    text[got] = '\0';
    fclose(file);
    return text;
}

static bool same_props(const moku_prop* a, const moku_prop* b) {
    for (; a != NULL && b != NULL; a = a->next, b = b->next) {
        if (strcmp(a->id, b->id) != 0) return false;
        const moku_value* va = a->values;
        const moku_value* vb = b->values;
        for (; va != NULL && vb != NULL; va = va->next, vb = vb->next) {
            if (strcmp(va->text, vb->text) != 0) return false;
        }
        if (va != vb) return false; // one has more values
    }
    return a == b;
}

// whether two nodes and everything after them match
static bool same_tree(const moku_node* a, const moku_node* b) {
    for (; a != NULL && b != NULL; a = a->next_sibling, b = b->next_sibling) {
        if (a->color != b->color || a->point != b->point) return false;
        if (a->board.n != b->board.n || a->board.hash != b->board.hash) return false;
        if (a->board.to_move != b->board.to_move) return false;
        if (!same_props(a->props, b->props) || !same_tree(a->first_child, b->first_child)) return false;
    }
    return a == b;
}

// writes t, reads that text back, and compares both the trees and the text of a second write
static bool round_trips(const moku_tree* t) {
    char* first = written(t);
    moku_tree again;
    bool ok = parse(&again, first);
    if (ok) {
        char* second = written(&again);
        ok = strcmp(first, second) == 0 && same_tree(t->root->first_child, again.root->first_child);
        ok = ok && t->root->board.n == again.root->board.n && t->root->board.hash == again.root->board.hash;
        // writing can add GM, FF and SZ in front of what the root already had
        const moku_prop* had = t->root->props;
        ok = ok && (had == NULL || same_props(had, moku_tree_prop(again.root, had->id)));
        free(second);
        moku_tree_free(&again);
    }
    free(first);
    return ok;
}

// a line of moves
static int test_moves(void) {
    mu_start();
    moku_tree t;
    mu_check(parse(&t, "(;GM[1]FF[4]SZ[9];B[gc];W[ab];B[])"));
    mu_check(t.cursor == t.root && t.root->board.n == 9);
    mu_check(t.root->color == MOKU_EMPTY && t.root->board.hash == 0);
    moku_node* first = t.root->first_child;
    mu_check(is_move(first, MOKU_BLACK, "gc") && cell(first, "gc") == MOKU_BLACK);
    mu_check(first->point == moku_board_point(&first->board, 6, 2)); // column first, then row from the top
    mu_check(is_move(first->first_child, MOKU_WHITE, "ab"));
    moku_tree_end(&t);
    mu_check(t.cursor->color == MOKU_BLACK && t.cursor->point == MOKU_NO_POINT); // a pass
    mu_check(moku_tree_depth(&t) == 3 && t.cursor->board.to_move == MOKU_WHITE);
    moku_tree_free(&t);

    mu_check(parse(&t, "(;SZ[13:13])") && t.root->board.n == 13);
    moku_tree_free(&t);

    mu_check(parse(&t, "(;)")); // no SZ means 19x19
    mu_check(t.root->board.n == 19 && t.root->first_child == NULL && t.root->props == NULL);
    moku_tree_free(&t);
    mu_end();
}

// properties
static int test_properties(void) {
    mu_start();
    moku_tree t;
    mu_check(parse(&t, " ( ; SZ [9]\n PB[Black]\r\n XY[1] [2]\t[3] ; B[aa] C[one \\] two \\\\] ; C[] ) "));
    mu_check_strings_equal(value(t.root, "PB"), "Black");
    const moku_prop* unknown = moku_tree_prop(t.root, "XY"); // kept, though moku has no use for it
    mu_check(unknown != NULL && unknown->next == NULL);
    mu_check_strings_equal(unknown->values->text, "1");
    mu_check_strings_equal(unknown->values->next->text, "2");
    mu_check_strings_equal(unknown->values->next->next->text, "3");
    mu_check(unknown->values->next->next->next == NULL);
    mu_check_strings_equal(t.root->props->id, "SZ"); // in the order of the file

    moku_node* move = t.root->first_child;
    mu_check(is_move(move, MOKU_BLACK, "aa"));
    mu_check_strings_equal(value(move, "C"), "one \\] two \\\\"); // the backslashes stay
    mu_check(moku_tree_prop(move, "B") == NULL);                    // the move is not kept twice
    moku_node* last = move->first_child;
    mu_check(last->color == MOKU_EMPTY && last->board.hash == move->board.hash);
    mu_check(moku_tree_prop(last, "C") != NULL);
    mu_check_strings_equal(value(last, "C"), "");
    moku_tree_free(&t);
    mu_end();
}

// variations
static int test_variations(void) {
    mu_start();
    moku_tree t;
    mu_check(parse(&t, "(;SZ[9];B[aa](;W[bb];B[cc](;W[dd])(;W[ee]))(;W[ff])(;W[gg];B[hh]))"));
    moku_node* branch = t.root->first_child;
    moku_node* one = branch->first_child;
    mu_check(is_move(one, MOKU_WHITE, "bb"));
    moku_node* two = one->next_sibling;
    mu_check(is_move(two, MOKU_WHITE, "ff") && two->parent == branch && two->first_child == NULL);
    moku_node* three = two->next_sibling;
    mu_check(is_move(three, MOKU_WHITE, "gg") && three->next_sibling == NULL);
    mu_check(is_move(three->first_child, MOKU_BLACK, "hh"));
    mu_check(cell(three->first_child, "bb") == MOKU_EMPTY); // nothing leaks in from the other variations
    moku_node* inner = one->first_child->first_child;
    mu_check(is_move(inner, MOKU_WHITE, "dd") && is_move(inner->next_sibling, MOKU_WHITE, "ee"));
    moku_tree_free(&t);

    mu_check(parse(&t, "(;SZ[9];B[aa])(;SZ[13];B[bb])")); // a file can hold several games; the first one counts
    mu_check(t.root->board.n == 9 && t.root->next_sibling == NULL);
    mu_check(error.message != NULL && error.line == 1); // the caller has to know there was more
    moku_tree_free(&t);

    mu_check(parse(&t, "(;SZ[9])\n\nthanks for the game\n") && error.message == NULL);
    moku_tree_free(&t);
    mu_end();
}

// setup stones
static int test_setup(void) {
    mu_start();
    moku_tree t;
    mu_check(parse(&t, "(;SZ[9]HA[2]AB[cc][gg];W[ee];AW[aa:cb]AE[gg]AB[ii];B[hh])"));
    mu_check(cell(t.root, "cc") == MOKU_BLACK && cell(t.root, "gg") == MOKU_BLACK);
    mu_check(t.root->board.to_move == MOKU_WHITE); // white moves first in a handicap game
    moku_node* setup = t.root->first_child->first_child;
    mu_check(setup->color == MOKU_EMPTY && setup->point == MOKU_NO_POINT);
    const char* placed[6] = { "aa", "ba", "ca", "ab", "bb", "cb" }; // the rectangle aa:cb
    for (int i = 0; i < 6; i++) mu_check(cell(setup, placed[i]) == MOKU_WHITE);
    mu_check(cell(setup, "da") == MOKU_EMPTY && cell(setup, "ac") == MOKU_EMPTY);
    mu_check(cell(setup, "gg") == MOKU_EMPTY && cell(setup, "ii") == MOKU_BLACK);
    mu_check(cell(t.root->first_child, "gg") == MOKU_BLACK); // the node before is unchanged
    mu_check(is_move(setup->first_child, MOKU_BLACK, "hh"));
    moku_tree_free(&t);

    mu_check(parse(&t, "(;AB[aa]AB[bb]AW[cc]AB[dd]PL[W])")); // some files repeat AB once per stone
    mu_check(cell(t.root, "aa") == MOKU_BLACK && cell(t.root, "bb") == MOKU_BLACK);
    mu_check(cell(t.root, "cc") == MOKU_WHITE && cell(t.root, "dd") == MOKU_BLACK);
    mu_check(t.root->board.to_move == MOKU_WHITE);
    moku_tree_free(&t);

    mu_check(parse(&t, "(;SZ[9]HA[0];PL[W];PL[B])"));
    mu_check(t.root->board.to_move == MOKU_BLACK); // HA[0] is an even game
    mu_check(t.root->first_child->board.to_move == MOKU_WHITE);
    mu_check(t.root->first_child->first_child->board.to_move == MOKU_BLACK);
    moku_tree_free(&t);

    mu_check(parse(&t, "(;SZ[9]AB[aa:ac][ca:ea][gg:gg])")); // rectangles one line wide
    mu_check(cell(t.root, "ac") == MOKU_BLACK && cell(t.root, "ea") == MOKU_BLACK && cell(t.root, "gg") == MOKU_BLACK);
    moku_tree_free(&t);

    const struct {
        const char* text;
        int to_move;
    } turns[] = {
        { "(;HA[1])", MOKU_BLACK },
        { "(;HA[2]PL[B])", MOKU_BLACK },
        { "(;PL[w])", MOKU_WHITE },
        { "(;HA[99999999999999999999])", MOKU_WHITE },
    };
    for (size_t i = 0; i < sizeof(turns) / sizeof(turns[0]); i++) {
        mu_check(parse(&t, turns[i].text) && t.root->board.to_move == turns[i].to_move);
        moku_tree_free(&t);
    }
    mu_end();
}

// a move and added stones in one node become two nodes
static int test_shared_node(void) {
    mu_start();
    moku_tree t;
    mu_check(parse(&t, "(;SZ[9];B[aa]C[hi];W[cc]AB[bb]C[both])"));
    moku_tree_end(&t);
    mu_check(is_move(t.cursor, MOKU_WHITE, "cc") && cell(t.cursor, "bb") == MOKU_BLACK);
    mu_check(t.cursor->parent->color == MOKU_EMPTY && cell(t.cursor->parent, "bb") == MOKU_BLACK);
    mu_check(cell(t.cursor->parent, "cc") == MOKU_EMPTY && moku_tree_depth(&t) == 2);
    mu_check_strings_equal(value(t.cursor->parent, "C"), "both");
    mu_check(is_move(t.root->first_child, MOKU_BLACK, "aa")); // a comment alone does not split a node
    mu_check(round_trips(&t));
    moku_tree_free(&t);
    mu_end();
}

// reading and changing the text of a property
static int test_text(void) {
    mu_start();
    const char* cases[][2] = {
        { "", "" }, { "plain", "plain" }, { "a\\]b\\\\c\\:d", "a]b\\c:d" }, { "one\ntwo", "one\ntwo" },
        { "one\r\ntwo\rthree\n\nfour", "one\ntwo\nthree\n\nfour" }, { "long\\\nline\\\r\nhere", "longlinehere" },
        { "tab\there", "tab here" }, { "end\\", "end\\" }
    };
    char out[64];
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        mu_check(moku_sgf_text(out, sizeof out, cases[i][0]) == strlen(cases[i][1]));
        mu_check_strings_equal(out, cases[i][1]);
    }
    mu_check(moku_sgf_text(out, 4, "abcdef") == 6 && strcmp(out, "abc") == 0);
    mu_check(moku_sgf_text(out, 7, "abcdef") == 6 && strcmp(out, "abcdef") == 0);
    mu_check(moku_sgf_text(out, 1, "abc") == 3 && out[0] == '\0');

    moku_tree t;
    mu_check(parse(&t, "(;SZ[9]C[old]PB[me];B[aa])"));
    mu_check(moku_sgf_set_text(&t, t.root, "C", "a]b\\\n[c]"));
    mu_check_strings_equal(value(t.root, "C"), "a\\]b\\\\\n[c\\]");
    moku_sgf_text(out, sizeof out, value(t.root, "C"));
    mu_check_strings_equal(out, "a]b\\\n[c]");
    mu_check_strings_equal(value(t.root, "PB"), "me"); // still there, after the changed one
    mu_check(round_trips(&t));

    mu_check(moku_sgf_set_text(&t, t.root->first_child, "C", "new")); // a node without any properties
    mu_check_strings_equal(value(t.root->first_child, "C"), "new");
    mu_check(moku_sgf_set_text(&t, t.root, "C", "") && moku_tree_prop(t.root, "C") == NULL);
    mu_check(moku_sgf_set_text(&t, t.root, "C", "") && moku_tree_prop(t.root, "PB") != NULL);
    mu_check(round_trips(&t));
    moku_tree_free(&t);
    mu_end();
}

// files that bend the rules
static int test_lenient(void) {
    mu_start();
    moku_tree t;
    mu_check(parse(&t, "From: a friend\n\n(;SZ[9];B[aa])")); // text before the game
    mu_check(is_move(t.root->first_child, MOKU_BLACK, "aa"));
    moku_tree_free(&t);

    mu_check(parse(&t, "(SZ[9]PB[X];B[aa];W[bb])")); // no ; before the root
    mu_check(t.root->board.n == 9 && is_move(t.root->first_child, MOKU_BLACK, "aa"));
    moku_tree_free(&t);

    mu_check(parse(&t, "(;SZ[9]AB[cc]B[aa]C[hi];W[bb])")); // a move in the root gets its own node
    mu_check(t.root->color == MOKU_EMPTY && cell(t.root, "aa") == MOKU_EMPTY && cell(t.root, "cc") == MOKU_BLACK);
    mu_check(is_move(t.root->first_child, MOKU_BLACK, "aa") && cell(t.root->first_child, "cc") == MOKU_BLACK);
    mu_check(is_move(t.root->first_child->first_child, MOKU_WHITE, "bb"));
    mu_check_strings_equal(value(t.root, "C"), "hi");
    moku_tree_free(&t);

    mu_check(parse(&t, "(;SZ[9];B[aa];B[bb];W[tt];W[cc])")); // out of turn, and the old way to pass
    moku_node* second = t.root->first_child->first_child;
    mu_check(is_move(second, MOKU_BLACK, "bb"));
    mu_check(second->first_child->color == MOKU_WHITE && second->first_child->point == MOKU_NO_POINT);
    mu_check(second->first_child->board.to_move == MOKU_BLACK);
    mu_check(is_move(second->first_child->first_child, MOKU_WHITE, "cc"));
    moku_tree_free(&t);

    mu_check(parse(&t, "(;SZ[9];W[];W[])")); // two passes in a row by one color
    mu_check(t.root->first_child->board.to_move == MOKU_BLACK);
    mu_check(t.root->first_child->first_child->board.to_move == MOKU_BLACK);
    moku_tree_free(&t);

    // white retakes a ko at once, then plays on top of a black stone
    mu_check(parse(&t, "(;SZ[5]AB[ba][ab][bc]AW[ca][db][cc][bb];B[cb];W[bb];W[ba])"));
    moku_node* retake = t.root->first_child->first_child;
    mu_check(is_move(retake, MOKU_WHITE, "bb") && cell(retake, "cb") == MOKU_EMPTY);
    mu_check(cell(retake->first_child, "ba") == MOKU_WHITE);
    moku_tree_free(&t);
    mu_end();
}

// files that cannot be read
static int test_errors(void) {
    mu_start();
    const struct {
        const char* text;
        int line;
    } bad[] = {
        { "", 1 },                              // nothing at all
        { "not a game\n", 2 },                  // no (
        { "()", 1 },                            // no node
        { "(;SZ[9]\n;B[aa]\n", 3 },             // no closing )
        { "(;SZ[9]\n;B[aa]\n;C[no end\n)\n", 3 }, // no closing ]: the line of the [
        { "(;C[ends in a backslash\\", 1 },     // the file stops inside an escape
        { "(;SZ[9]\n;B)", 2 },                  // a property without a value
        { "(;SZ[9]\n;b[aa])", 2 },              // a lowercase id
        { "(;SZ[9]\n;B[aa]\n;W[jj])", 3 },      // off a 9x9 board
        { "(;SZ[9]\n;B[ja])", 2 },              // one column too far
        { "(;SZ[9]\n;B[aj])", 2 },              // one row too far
        { "(;SZ[9]\n;B[Aa])", 2 },              // letters below a
        { "(;SZ[9]\n;B[aA])", 2 },
        { "(;SZ[9]\n;B[a])", 2 },               // half a point
        { "(;SZ[9]\n;B[aaa])", 2 },             // too long for a point
        { "(;SZ[9]\n;B[aa]W[bb])", 2 },         // two moves in one node
        { "(;SZ[9]\n;B[aa][bb])", 2 },          // two points in one move
        { "(;SZ[9]\n;B[aa]\nC[x]W[bb])", 2 },   // the line of the node, not of the second move
        { "(;SZ[9]\n\nAB[aa][zz])", 1 },        // setup off the board: the line of the node
        { "(;SZ[9]AB[aa:zz])", 1 },             // a rectangle off the board
        { "(;SZ[9]AB[aabcc])", 1 },             // five characters, but no colon
        { "(;SZ[9]AB[cc:aa])", 1 },             // corners the wrong way round
        { "(;SZ[9]AB[ca:ac])", 1 },
        { "(;SZ[9]AB[ac:ca])", 1 },
        { "(;SZ[2]AB[ba][ab]\n;W[aa])", 2 },    // suicide
        { "(;SZ[1])", 1 },                      // sizes a moku_board cannot hold
        { "(;SZ[20])", 1 },
        { "(;SZ[25])", 1 },
        { "(;SZ[9:13])", 1 },
        { "(;SZ[9:])", 1 },
        { "(;SZ[9:9:9])", 1 },
        { "(;SZ[nine])", 1 },
        { "(;GM[2]SZ[8])", 1 },                 // another game
    };
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        moku_tree t;
        error = (moku_sgf_error){ -1, NULL };
        bool ok = parse(&t, bad[i].text);
        if (ok || error.line != bad[i].line) {
            printf("bad[%zu]: read %d, line %d, wanted line %d\n", i, ok, error.line, bad[i].line);
        }
        mu_check(!ok && error.line == bad[i].line);
        mu_check(error.message != NULL);
        mu_check(t.root == NULL && t.cursor == NULL); // nothing left to free
    }
    mu_end();
}

// long and deep files
static int test_size(void) {
    mu_start();
    moku_tree t;
    size_t count = 5000;
    char* text = calloc(8 * count + 8, 1);
    strcpy(text, "(");
    char* end = text + 1;
    for (size_t i = 0; i < count; i++, end += 4) memcpy(end, ";B[]", 4);
    strcpy(end, ")");
    mu_check(parse(&t, text));
    moku_tree_end(&t);
    mu_check(moku_tree_depth(&t) == (int)count); // the first B[] is in the root, so it gets its own node
    mu_check(round_trips(&t));
    moku_tree_free(&t);

    const size_t depths[2] = { 1000, 1001 }; // the deepest nesting allowed, and one more
    for (int i = 0; i < 2; i++) {
        end = text;
        for (size_t j = 0; j < depths[i]; j++, end += 2) memcpy(end, "(;", 2);
        memset(end, ')', depths[i]);
        end[depths[i]] = '\0';
        mu_check(parse(&t, text) == (i == 0));
        moku_tree_free(&t);
    }
    free(text);

    count = 50000; // variations at one node
    text = calloc(3 * count + 4, 1);
    memcpy(text, "(;", 2);
    end = text + 2;
    for (size_t i = 0; i < count; i++, end += 3) memcpy(end, "(;)", 3);
    *end = ')';
    mu_check(parse(&t, text));
    size_t found = 0;
    for (const moku_node* n = t.root->first_child; n != NULL; n = n->next_sibling) found++;
    mu_check(found == count);
    moku_tree_free(&t);
    free(text);
    mu_end();
}

// writing
static int test_write(void) {
    mu_start();
    moku_tree t;
    moku_tree_init(&t, 9);
    char* text = written(&t);
    mu_check_strings_equal(text, "(;GM[1]FF[4]SZ[9])\n");
    free(text);

    const moku_board* b = &t.root->board;
    moku_tree_play(&t, MOKU_BLACK, moku_board_point(b, 6, 2));
    moku_node* branch = t.cursor;
    moku_tree_play(&t, MOKU_WHITE, moku_board_point(b, 0, 8));
    moku_tree_pass(&t);
    t.cursor = branch;
    moku_tree_pass(&t);
    text = written(&t);
    mu_check_strings_equal(text, "(;GM[1]FF[4]SZ[9];B[gc]\n(;W[ai];B[])\n(;W[]))\n");
    free(text);
    mu_check(round_trips(&t));
    moku_tree_free(&t);

    mu_check(parse(&t, "(;FF[3]GM[1]SZ[9]PB[a \\] b]XY[1][2];C[note]B[aa])"));
    text = written(&t);
    mu_check_strings_equal(text, "(;FF[3]GM[1]SZ[9]PB[a \\] b]XY[1][2];B[aa]C[note])\n"); // nothing added or lost
    free(text);
    mu_check(round_trips(&t));
    moku_tree_free(&t);
    mu_end();
}

// files on disk
static int test_files(void) {
    mu_start();
    moku_tree t;
    memset(&t, 1, sizeof(t)); // a failed load has to clear whatever was there
    mu_check(!moku_sgf_load(&t, "testdata/no_such_file.sgf", &error));
    mu_check(error.line == 0 && error.message != NULL && t.root == NULL);

    mu_check(moku_sgf_load(&t, SAMPLE, &error));
    mu_check(moku_sgf_save(&t, "build/saved.sgf"));
    moku_tree saved;
    mu_check(moku_sgf_load(&saved, "build/saved.sgf", &error));
    mu_check(same_tree(t.root, saved.root));
    mu_check(!moku_sgf_save(&t, "build/no_such_folder/saved.sgf"));
    mu_check(!moku_sgf_save(&t, "tests")); // a folder can't be replaced
    mu_check(fopen("tests.tmp", "rb") == NULL);

    // run out of room halfway through a save: it fails, and the old file is still there
    signal(SIGXFSZ, SIG_IGN);
    struct rlimit limit;
    getrlimit(RLIMIT_FSIZE, &limit);
    struct rlimit small = { .rlim_cur = 64, .rlim_max = limit.rlim_max };
    setrlimit(RLIMIT_FSIZE, &small);
    moku_tree_pass(&t);
    bool ok = moku_sgf_save(&t, "build/saved.sgf");
    setrlimit(RLIMIT_FSIZE, &limit);
    mu_check(!ok && fopen("build/saved.sgf.tmp", "rb") == NULL);
    moku_tree old;
    mu_check(moku_sgf_load(&old, "build/saved.sgf", &error) && same_tree(old.root, saved.root));

    moku_tree_free(&old);
    moku_tree_free(&saved);
    moku_tree_free(&t);
    remove("build/saved.sgf");
    mu_end();
}

// reads the file at path, writes it, and reads it again; prints one line and returns whether it survived
static bool check_file(const char* path) {
    moku_tree t;
    if (!moku_sgf_load(&t, path, &error)) {
        printf("%s:%d: %s\n", path, error.line, error.message);
        return false;
    }
    bool ok = round_trips(&t);
    moku_tree_end(&t);
    printf("%s: %s, main line of %d moves\n", path, ok ? "ok" : "CHANGED", moku_tree_depth(&t));
    moku_tree_free(&t);
    return ok;
}

// with file names as arguments, checks those files instead of running the tests
int main(int argc, char** argv) {
    int failed = 0;
    if (argc > 1) {
        for (int i = 1; i < argc; i++) failed += !check_file(argv[i]);
        printf("%d of %d files failed\n", failed, argc - 1);
        return failed != 0;
    }
    failed += mu_run(test_moves);
    failed += mu_run(test_properties);
    failed += mu_run(test_variations);
    failed += mu_run(test_setup);
    failed += mu_run(test_shared_node);
    failed += mu_run(test_text);
    failed += mu_run(test_lenient);
    failed += mu_run(test_errors);
    failed += mu_run(test_size);
    failed += mu_run(test_write);
    failed += mu_run(test_files);
    return failed != 0;
}
