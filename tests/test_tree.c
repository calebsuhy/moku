// --- game tree tests ---
#include "../src/tree.h"
#include "miniunit.h"

// --- helpers ---

// cell of a point on the cursor's board
static int at(const moku_tree* t, int col, int row) { return moku_board_point(&t->cursor->board, col, row); }

// plays the side to move at (col, row)
static bool play(moku_tree* t, int col, int row) {
    return moku_tree_play(t, t->cursor->board.to_move, at(t, col, row));
}

// steps back count moves
static void back(moku_tree* t, int count) {
    for (int i = 0; i < count; i++) moku_tree_back(t);
}

// --- a new tree ---
static int test_init(void) {
    mu_start();
    moku_tree t;
    mu_check(moku_tree_init(&t, 5));
    mu_check(t.root != NULL && t.cursor == t.root);
    mu_check(t.root->parent == NULL && t.root->first_child == NULL && t.root->next_sibling == NULL);
    mu_check(t.root->color == MOKU_EMPTY && t.root->point == MOKU_NO_POINT);
    mu_check(t.root->board.n == 5 && t.root->board.hash == 0 && t.root->board.to_move == MOKU_BLACK);
    mu_check(moku_tree_depth(&t) == 0 && moku_tree_passes(&t) == 0);
    moku_tree_free(&t);
    mu_check(t.root == NULL && t.cursor == NULL);
    mu_end();
}

// --- one line of moves ---
static int test_play(void) {
    mu_start();
    moku_tree t;
    moku_tree_init(&t, 5);
    mu_check(play(&t, 1, 1));
    moku_node* first = t.cursor;
    mu_check(first == t.root->first_child && first->parent == t.root);
    mu_check(first->color == MOKU_BLACK && first->point == at(&t, 1, 1));
    mu_check(play(&t, 3, 3));
    moku_node* second = t.cursor;
    mu_check(second == first->first_child && second->parent == first && second->next_sibling == NULL);
    mu_check(second->color == MOKU_WHITE && moku_tree_depth(&t) == 2);

    // every node keeps its own position
    mu_check(t.root->board.cells[at(&t, 1, 1)] == MOKU_EMPTY);
    mu_check(first->board.cells[at(&t, 1, 1)] == MOKU_BLACK && first->board.cells[at(&t, 3, 3)] == MOKU_EMPTY);
    mu_check(second->board.cells[at(&t, 1, 1)] == MOKU_BLACK && second->board.cells[at(&t, 3, 3)] == MOKU_WHITE);
    mu_check(t.root->board.to_move == MOKU_BLACK && first->board.to_move == MOKU_WHITE);
    moku_tree_free(&t);
    mu_end();
}

// --- refused moves ---
static int test_refused(void) {
    mu_start();
    moku_tree t;
    moku_tree_init(&t, 5);
    play(&t, 2, 2);
    moku_node* before = t.cursor;
    int taken = at(&t, 2, 2);
    mu_check(!moku_tree_can_play(&t, MOKU_WHITE, taken));
    mu_check(!moku_tree_play(&t, MOKU_WHITE, taken));
    mu_check(!moku_tree_play(&t, MOKU_WHITE, MOKU_NO_POINT)); // passing has its own function
    mu_check(t.cursor == before && before->first_child == NULL); // no node was added
    mu_check(moku_tree_can_play(&t, MOKU_WHITE, at(&t, 0, 0)));
    mu_check(t.cursor == before && before->first_child == NULL); // asking adds nothing either
    moku_tree_free(&t);
    mu_end();
}

// --- replaying a known move ---
static int test_reuse(void) {
    mu_start();
    moku_tree t;
    moku_tree_init(&t, 5);
    play(&t, 1, 1);
    moku_node* stone = t.cursor;
    play(&t, 3, 3);
    back(&t, 2);
    mu_check(play(&t, 1, 1) && t.cursor == stone); // same node, with its continuation intact
    mu_check(stone->next_sibling == NULL && stone->first_child != NULL);

    moku_tree_pass(&t);
    moku_node* pass = t.cursor;
    moku_tree_back(&t);
    mu_check(moku_tree_pass(&t) && t.cursor == pass && pass->next_sibling == NULL);

    moku_tree_start(&t);
    mu_check(moku_tree_play(&t, MOKU_WHITE, at(&t, 1, 1))); // same point, other color: a different move
    mu_check(t.cursor != stone && t.cursor == stone->next_sibling);
    moku_tree_free(&t);
    mu_end();
}

// --- variations ---
static int test_variations(void) {
    mu_start();
    moku_tree t;
    moku_tree_init(&t, 5);
    moku_node* kids[3];
    for (int i = 0; i < 3; i++) {
        moku_tree_start(&t);
        play(&t, i, 0);
        kids[i] = t.cursor;
    }
    mu_check(t.root->first_child == kids[0]); // children stay in the order they were played
    mu_check(kids[0]->next_sibling == kids[1] && kids[1]->next_sibling == kids[2] && kids[2]->next_sibling == NULL);
    mu_check(kids[2]->parent == t.root);

    mu_check(!moku_tree_next(&t) && t.cursor == kids[2]);
    mu_check(moku_tree_prev(&t) && t.cursor == kids[1]);
    mu_check(moku_tree_prev(&t) && t.cursor == kids[0]);
    mu_check(!moku_tree_prev(&t) && t.cursor == kids[0]);
    mu_check(moku_tree_next(&t) && t.cursor == kids[1]);

    moku_tree_start(&t);
    mu_check(!moku_tree_back(&t) && !moku_tree_prev(&t) && !moku_tree_next(&t) && t.cursor == t.root);
    mu_check(moku_tree_forward(&t) && t.cursor == kids[0]);
    mu_check(!moku_tree_forward(&t) && t.cursor == kids[0]);
    moku_tree_free(&t);
    mu_end();
}

// --- start and end of a line ---
static int test_start_end(void) {
    mu_start();
    moku_tree t;
    moku_tree_init(&t, 5);
    play(&t, 0, 0);
    moku_node* branch = t.cursor;
    play(&t, 1, 0);
    play(&t, 2, 0);
    moku_node* main_end = t.cursor;
    back(&t, 2);
    mu_check(t.cursor == branch);
    play(&t, 0, 4);
    moku_node* side = t.cursor;
    play(&t, 1, 4);
    moku_node* side_end = t.cursor;

    moku_tree_start(&t);
    mu_check(t.cursor == t.root);
    moku_tree_end(&t);
    mu_check(t.cursor == main_end && moku_tree_depth(&t) == 3);
    t.cursor = side;
    moku_tree_end(&t); // from inside a variation, its own end
    mu_check(t.cursor == side_end);
    moku_tree_end(&t);
    mu_check(t.cursor == side_end);
    moku_tree_free(&t);
    mu_end();
}

// --- passes ---
static int test_passes(void) {
    mu_start();
    moku_tree t;
    moku_tree_init(&t, 5);
    mu_check(moku_tree_pass(&t));
    mu_check(t.cursor->color == MOKU_BLACK && t.cursor->point == MOKU_NO_POINT);
    mu_check(t.cursor->board.to_move == MOKU_WHITE && moku_tree_passes(&t) == 1);
    play(&t, 2, 2);
    mu_check(moku_tree_passes(&t) == 0 && moku_tree_depth(&t) == 2); // a stone ends the run, a pass still counts as a move
    moku_tree_pass(&t);
    moku_tree_pass(&t);
    mu_check(moku_tree_passes(&t) == 2);
    moku_tree_back(&t);
    mu_check(moku_tree_passes(&t) == 1); // stepping back undoes the end of the game
    moku_tree_free(&t);
    mu_end();
}

// --- superko ---
static int test_superko(void) {
    mu_start();
    moku_tree t;
    moku_tree_init(&t, 5);
    // .XO..
    // XO.O.    black at (2, 1) captures the white stone at (1, 1)
    // .XO..
    int moves[8][2] = { { 1, 0 }, { 2, 0 }, { 0, 1 }, { 3, 1 }, { 1, 2 }, { 2, 2 }, { 4, 4 }, { 1, 1 } };
    for (int i = 0; i < 8; i++) mu_check(play(&t, moves[i][0], moves[i][1]));
    mu_check(play(&t, 2, 1) && t.cursor->board.captures[MOKU_BLACK] == 1);
    int retake = at(&t, 1, 1);
    mu_check(!moku_tree_can_play(&t, MOKU_WHITE, retake)); // the ordinary ko rule

    moku_tree_pass(&t);
    moku_tree_pass(&t); // passing clears the ko point, so the board alone would allow the retake
    mu_check(moku_board_legal(&t.cursor->board, MOKU_WHITE, retake));
    mu_check(!moku_tree_can_play(&t, MOKU_WHITE, retake)); // but it brings back an earlier position
    mu_check(!moku_tree_play(&t, MOKU_WHITE, retake) && t.cursor->first_child == NULL);

    play(&t, 4, 0); // white and black trade moves elsewhere, so the position is new
    play(&t, 0, 4);
    mu_check(moku_tree_can_play(&t, MOKU_WHITE, retake) && moku_tree_play(&t, MOKU_WHITE, retake));
    moku_tree_free(&t);
    mu_end();
}

// --- the same position in another variation ---
static int test_transposition(void) {
    mu_start();
    moku_tree t;
    moku_tree_init(&t, 5);
    play(&t, 0, 0);
    play(&t, 4, 4);
    play(&t, 2, 2);
    uint64_t hash = t.cursor->board.hash;
    moku_tree_start(&t);
    play(&t, 2, 2);
    play(&t, 4, 4);
    mu_check(play(&t, 0, 0)); // allowed: only the path back to the root counts
    mu_check(t.cursor->board.hash == hash);
    moku_tree_free(&t);
    mu_end();
}

// --- long games and new games ---
static int test_long_game(void) {
    mu_start();
    moku_tree t;
    moku_tree_init(&t, 19);
    for (int i = 0; i < 1000; i++) mu_check(moku_tree_pass(&t)); // more nodes than one arena block holds
    mu_check(moku_tree_depth(&t) == 1000 && moku_tree_passes(&t) == 1000);
    moku_tree_start(&t);
    moku_tree_end(&t);
    mu_check(moku_tree_depth(&t) == 1000);

    moku_tree_free(&t); // a new game: free the old tree, then start again
    mu_check(moku_tree_init(&t, 9));
    mu_check(t.cursor->board.n == 9 && t.root->first_child == NULL);
    moku_tree_free(&t);
    mu_end();
}

// --- nodes without a move ---
static int test_append(void) {
    mu_start();
    moku_tree t;
    moku_tree_init(&t, 5);
    play(&t, 1, 1);
    moku_tree_pass(&t);
    moku_node* pass = t.cursor;
    moku_board b = pass->board;
    moku_board_set(&b, at(&t, 3, 3), MOKU_WHITE);
    mu_check(moku_tree_append(&t, MOKU_EMPTY, MOKU_NO_POINT, &b));
    mu_check(t.cursor == pass->first_child && t.cursor->parent == pass);
    mu_check(t.cursor->color == MOKU_EMPTY && t.cursor->props == NULL);
    mu_check(t.cursor->board.cells[at(&t, 3, 3)] == MOKU_WHITE);
    mu_check(pass->board.cells[at(&t, 3, 3)] == MOKU_EMPTY); // the node before keeps its own position
    mu_check(moku_tree_depth(&t) == 2);                      // two moves; the setup node is not one
    mu_check(moku_tree_passes(&t) == 0);

    moku_tree_pass(&t);
    mu_check(moku_tree_passes(&t) == 1 && moku_tree_depth(&t) == 3);

    t.cursor = pass; // appending never reuses a child, even an identical one
    mu_check(moku_tree_append(&t, MOKU_EMPTY, MOKU_NO_POINT, &b));
    mu_check(t.cursor == pass->first_child->next_sibling);
    moku_tree_free(&t);
    mu_end();
}

// --- properties ---
static int test_prop(void) {
    mu_start();
    moku_tree t;
    moku_tree_init(&t, 5);
    mu_check(moku_tree_prop(t.root, "C") == NULL);
    moku_value hello = { .text = "hello" };
    moku_value name = { .text = "Shusaku" };
    moku_prop comment = { .id = "C", .values = &hello };
    moku_prop black = { .next = &comment, .id = "PB", .values = &name };
    t.root->props = &black;
    mu_check(moku_tree_prop(t.root, "PB") == &black);
    mu_check(moku_tree_prop(t.root, "C") == &comment);
    mu_check(moku_tree_prop(t.root, "P") == NULL); // the whole id has to match
    moku_tree_free(&t);
    mu_end();
}

int main(void) {
    int failed = 0;
    failed += mu_run(test_init);
    failed += mu_run(test_play);
    failed += mu_run(test_refused);
    failed += mu_run(test_reuse);
    failed += mu_run(test_variations);
    failed += mu_run(test_start_end);
    failed += mu_run(test_passes);
    failed += mu_run(test_superko);
    failed += mu_run(test_transposition);
    failed += mu_run(test_long_game);
    failed += mu_run(test_append);
    failed += mu_run(test_prop);
    return failed != 0;
}
