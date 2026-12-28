#include "play.h"
#include "setup.h"
#include "sgf.h"

#include <math.h>
#include <stddef.h>
#include <stdio.h>

#define THINK 200     // visits to judge a move by, and for full strength
#define THINK_LESS 100 // when all katago needs to know is whether to pass
#define PAUSE 0.6     // seconds before it answers, since a reply at once is hard to follow

const char* moku_play_rank(int rank) {
    static char text[8];
    if (rank == MOKU_FULL_STRENGTH) {
        return "full strength";
    }
    snprintf(text, sizeof(text), (rank < 20) ? "%d kyu" : "%d dan", (rank < 20) ? 20 - rank : rank - 19);
    return text;
}

const char* moku_play_profile(int rank) {
    static char text[12];
    if (rank == MOKU_FULL_STRENGTH) {
        return NULL;
    }
    snprintf(text, sizeof(text), (rank < 20) ? "rank_%dk" : "rank_%dd", (rank < 20) ? 20 - rank : rank - 19);
    return text;
}

bool moku_play_handicap(moku_tree* t, int stones) {
    // in the order they are used, as 0 for the low line, 1 for the middle, and 2 for the high one; the middle of the
    // board is only for odd numbers
    static const int places[8][2] = { { 0, 0 }, { 2, 2 }, { 2, 0 }, { 0, 2 }, { 0, 1 }, { 2, 1 }, { 1, 0 }, { 1, 2 } };
    const moku_board* b = &t->root->board;
    int edge = (b->n < 13) ? 2 : 3;
    int lines[] = { edge, b->n / 2, b->n - 1 - edge };
    bool middle = stones >= 5 && stones % 2 == 1;
    for (int i = 0; i < stones - middle; i++) {
        if (!moku_setup_stone(t, moku_board_point(b, lines[places[i][0]], lines[2 - places[i][1]]), MOKU_BLACK)) {
            return false;
        }
    }
    if (middle && !moku_setup_stone(t, moku_board_point(b, lines[1], lines[1]), MOKU_BLACK)) {
        return false;
    }
    char text[12];
    snprintf(text, sizeof(text), "%d", stones);

    return moku_setup_turn(t, MOKU_WHITE) && moku_sgf_set_text(t, t->root, "HA", text) && moku_sgf_set_text(t, t->root, "KM", "0.5");
}

void moku_play_start(moku_play* p, const moku_tree* t, const moku_play_options* o, bool main, double now, unsigned seed) {
    int color = (o->color != MOKU_EMPTY) ? o->color : (seed / 2 % 2 == 0) ? MOKU_BLACK : MOKU_WHITE;
    *p = (moku_play){ .on = true, .color = color, .rank = o->rank, .main = main, .at = t->cursor, .fine = t->cursor, .since = now, .seed = seed | 1 };
}

// whether katago still has to think about node to get to this many visits
static bool lacks(const moku_node* node, int visits) {
    return !node->refused && (node->analysis == NULL || node->analysis->enough < visits);
}

// whether the player's move at the end of the game still has to be checked
static bool unchecked(const moku_play* p, const moku_play_options* o) {
    return o->teach && p->at->color == p->color && p->at != p->fine;
}

moku_node* moku_play_next(const moku_play* p, const moku_tree* t, const moku_play_options* o, int visits_shown, int* visits) {
    if (!p->on || p->bad || p->at != t->cursor || p->at->board.to_move == p->color) {
        // while it is the player's turn, katago only thinks when that is of use
        *visits = (!p->on || o->teach || p->show || p->bad) ? visits_shown : 0;
        return t->cursor;
    }
    *visits = (o->teach || p->rank == MOKU_FULL_STRENGTH) ? THINK : THINK_LESS;

    return (unchecked(p, o) && lacks(p->at->parent, *visits)) ? p->at->parent : p->at;
}

// a number from 0 to 1
static float chance(moku_play* p) {
    p->seed ^= p->seed << 13;
    p->seed ^= p->seed >> 17;
    p->seed ^= p->seed << 5;

    return (float)(p->seed % 65536) / 65536.0f;
}

// chooses a point the way players of a rank do, from how likely each is, or MOKU_NO_POINT when there is none
static int choose(moku_play* p, const moku_tree* t, const float* likely) {
    const moku_board* b = &t->cursor->board;
    float weights[MOKU_BOARD_CELLS] = { 0.0f };
    float total = 0.0f;
    for (int q = 0; q < b->stride * b->stride; q++) {
        if (b->cells[q] != MOKU_EMPTY || likely[q] <= 0.0f || !moku_tree_can_play(t, b->to_move, q)) {
            continue;
        }
        // rare moves are made even rarer, as katago does itself, since they are often nonsense
        weights[q] = (likely[q] < 0.01f) ? 0.01f * powf(likely[q] / 0.01f, 1.4f) : likely[q];
        total += weights[q];
    }

    float left = chance(p) * total;
    int chosen = MOKU_NO_POINT;
    for (int q = 0; q < b->stride * b->stride; q++) {
        if (weights[q] <= 0.0f) {
            continue;
        }
        chosen = q;
        left -= weights[q];
        if (left < 0.0f) {
            break;
        }
    }

    return chosen;
}

// makes katago's move
static void answer(moku_play* p, moku_tree* t, const moku_analyst* a, double now) {
    const moku_analysis* n = p->at->analysis;
    int point = MOKU_NO_POINT;
    bool pass = n->n_moves == 0 || n->moves[0].point == MOKU_NO_POINT; // the strong network knows when a game is over
    if (!pass && p->rank != MOKU_FULL_STRENGTH) point = choose(p, t, a->likely);
    for (int i = 0; !pass && point == MOKU_NO_POINT && i < n->n_moves; i++) {
        int q = n->moves[i].point;
        if (q != MOKU_NO_POINT && moku_tree_can_play(t, t->cursor->board.to_move, q)) point = q;
    }
    bool made = (point == MOKU_NO_POINT) ? moku_tree_pass(t) : moku_tree_play(t, t->cursor->board.to_move, point);
    if (made) moku_play_moved(p, t, now);
}

void moku_play_update(moku_play* p, moku_tree* t, const moku_analyst* a, const moku_play_options* o, double now) {
    if (!p->on) {
        return;
    }
    // the end of the game may have been deleted, or its last move undone
    for (moku_node* node = p->at; node->parent != NULL; node = node->parent) {
        if (!moku_tree_linked(node)) {
            p->at = node->parent;
            p->bad = false;
        }
    }
    if (moku_analysis_lost(p->at) < 0.0f) p->bad = false; // katago was told to forget it
    if (t->cursor != ((p->look == MOKU_LOOK_BETTER) ? p->at->parent : p->at)) p->look = MOKU_LOOK_NONE;
    if (p->bad || p->at != t->cursor || p->at->board.to_move == p->color) {
        return;
    }

    int visits;
    moku_play_next(p, t, o, 0, &visits);
    if (unchecked(p, o)) {
        if (lacks(p->at->parent, visits) || lacks(p->at, visits)) {
            return;
        }
        if (moku_analysis_lost(p->at) >= (float)o->limit) {
            p->bad = true;
            moku_sgf_set_text(t, p->at, "BM", "1"); // the usual mark for a bad move, which a review looks for
            return;
        }
        p->fine = p->at;
    }
    bool ready = p->at->analysis != NULL && !lacks(p->at, visits) && (p->rank == MOKU_FULL_STRENGTH || a->guessed == p->at);
    if (ready && now - p->since >= PAUSE) answer(p, t, a, now);
}

bool moku_play_can_move(const moku_play* p, const moku_tree* t) {
    return !p->on || (!p->bad && t->cursor->board.to_move == p->color);
}

// whether node is a later variation of the same position than other, which may be NULL
static bool comes_later(const moku_node* node, const moku_node* other) {
    while (other != NULL && other != node) {
        other = other->next_sibling;
        if (other == node) {
            return true;
        }
    }

    return false;
}

void moku_play_moved(moku_play* p, moku_tree* t, double now) {
    if (!p->on) {
        return;
    }
    if (p->main) moku_tree_promote(t);
    while (comes_later(t->cursor, p->undone) && moku_tree_reorder(t, -1)) {} // the game goes before what was tried
    p->undone = NULL;
    p->at = t->cursor;
    p->since = now;
    if (moku_tree_passes(t) >= 2) {
        p->on = false;
        p->over = true;
    }
}

void moku_play_take_back(moku_play* p, moku_tree* t) {
    const moku_node* undone = p->at;
    moku_node* node = p->at->parent;
    while (node != NULL && node->board.to_move != p->color) {
        undone = node;
        node = node->parent;
    }
    if (!p->on || node == NULL) {
        return;
    }
    p->undone = undone;
    p->at = node;
    p->bad = false;
    p->look = MOKU_LOOK_NONE;
    t->cursor = node;
}

void moku_play_keep(moku_play* p, moku_tree* t) {
    p->fine = p->at;
    p->bad = false;
    p->look = MOKU_LOOK_NONE;
    t->cursor = p->at;
}

void moku_play_look(moku_play* p, moku_tree* t, moku_look look) {
    p->look = look;
    t->cursor = (look == MOKU_LOOK_BETTER) ? p->at->parent : p->at;
}

void moku_play_resign(moku_play* p, moku_tree* t) {
    moku_sgf_set_text(t, t->root, "RE", (p->color == MOKU_BLACK) ? "W+R" : "B+R");
    t->cursor = p->at;
    p->on = false;
    p->over = true;
}

void moku_play_resume(moku_play* p, const moku_tree* t) {
    p->on = true;
    p->over = false;
    p->at = t->cursor;
    p->fine = p->at;
}
