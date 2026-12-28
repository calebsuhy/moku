#include "review.h"

#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

// whether node is still in the tree under its parent
static bool linked(const moku_node* node) {
    const moku_node* child = node->parent->first_child;
    while (child != NULL && child != node) {
        child = child->next_sibling;
    }

    return child != NULL;
}

bool moku_review_update(moku_review* r, const moku_tree* t) {
    if (r->line != NULL && r->version == t->version) {
        return true;
    }
    moku_node* through = (r->through != NULL) ? r->through : t->root;
    int before = 0;
    for (moku_node* node = through; node->parent != NULL; node = node->parent) {
        before++;
        if (!linked(node)) {
            through = node->parent; // everything from node on was deleted
            before = 0;
        }
    }
    int n = before + 1;
    for (const moku_node* node = through->first_child; node != NULL; node = node->first_child) n++;
    if (n > r->max_line) {
        moku_node** line = realloc(r->line, (size_t)n * sizeof(*line));
        if (line == NULL) {
            return false;
        }
        r->line = line;
        r->max_line = n;
    }

    r->through = through;
    r->n_line = n;
    r->version = t->version;
    moku_node* node = through;
    for (int i = before; i >= 0; i--, node = node->parent) r->line[i] = node;
    node = through->first_child;
    for (int i = before + 1; i < n; i++, node = node->first_child) r->line[i] = node;

    return true;
}

void moku_review_reset(moku_review* r) {
    free(r->line);
    *r = (moku_review){ 0 };
}

void moku_review_start(moku_review* r, const moku_tree* t) {
    if (moku_review_find(r, t->cursor) == -1) {
        r->through = t->cursor;
        r->version = t->version - 1; // so the line is found again
    }
    r->running = moku_review_update(r, t);
    r->checks = 0;
    r->checking = NULL;
}

// whether katago still has to look at node to get to this many visits
static bool lacks(const moku_node* node, int visits) {
    return !node->refused && (node->analysis == NULL || node->analysis->enough < visits);
}

int moku_review_find(const moku_review* r, const moku_node* node) {
    for (int i = 0; i < r->n_line; i++) {
        if (r->line[i] == node) {
            return i;
        }
    }

    return -1;
}

float moku_review_lost(const moku_review* r, int i) {
    const moku_node* node = r->line[i];
    if (i == 0 || node->color == MOKU_EMPTY || node->analysis == NULL || r->line[i - 1]->analysis == NULL) {
        return -1.0f;
    }
    const moku_analysis* before = r->line[i - 1]->analysis;
    if (before->n_moves > 0 && before->moves[0].point == node->point && r->line[i - 1]->board.to_move == node->color) {
        return 0.0f; // it was the best move, so any difference is chance
    }
    float lost = before->lead - node->analysis->lead;

    return fmaxf((node->color == MOKU_BLACK) ? lost : -lost, 0.0f);
}

bool moku_review_exact(const moku_review* r, int i) {
    return !lacks(r->line[i], MOKU_REVIEW_CHECK) && !lacks(r->line[i - 1], MOKU_REVIEW_CHECK);
}

int moku_review_mistakes(const moku_review* r, int color, int max, int out[]) {
    float lost[MOKU_MISTAKES_MAX];
    int n = 0;
    for (int i = 1; i < r->n_line; i++) {
        float this = moku_review_lost(r, i);
        if (this < 1.0f || (color != MOKU_EMPTY && r->line[i]->color != color)) {
            continue;
        }
        // put it in its place, and drop the last one when there are too many
        int at = n;
        while (at > 0 && lost[at - 1] < this) at--;
        if (at == max) {
            continue;
        }
        if (n < max) n++;
        memmove(&lost[at + 1], &lost[at], (size_t)(n - 1 - at) * sizeof(lost[0]));
        memmove(&out[at + 1], &out[at], (size_t)(n - 1 - at) * sizeof(out[0]));
        lost[at] = this;
        out[at] = i;
    }

    return n;
}

float moku_review_total(const moku_review* r, int color) {
    float total = 0.0f;
    for (int i = 1; i < r->n_line; i++) {
        float lost = moku_review_lost(r, i);
        if (lost >= 1.0f && r->line[i]->color == color) total += lost;
    }

    return total;
}

moku_progress moku_review_progress(const moku_review* r, const moku_review_options* o) {
    moku_progress p = { .total = r->n_line };
    for (int i = 0; i < r->n_line; i++) p.done += !lacks(r->line[i], o->visits);
    p.visits = (double)(p.total - p.done) * o->visits;
    if (!o->check || o->visits >= MOKU_REVIEW_CHECK) {
        return p;
    }
    if (p.done < p.total) {
        // which moves will be mistakes isn't known yet; each takes the positions before and after it, and about half as
        // many again are needed for the ones that turn up later
        int positions = (6 * o->mistakes < p.total) ? 6 * o->mistakes : p.total;
        p.visits += (double)positions * MOKU_REVIEW_CHECK;
        return p;
    }

    p = (moku_progress){ .checking = true };
    for (int color = MOKU_BLACK; color <= MOKU_WHITE; color++) {
        int mistakes[MOKU_MISTAKES_MAX];
        int n = moku_review_mistakes(r, color, o->mistakes, mistakes);
        p.total += n;
        for (int i = 0; i < n; i++) {
            p.done += moku_review_exact(r, mistakes[i]);
            for (int k = mistakes[i] - 1; k <= mistakes[i]; k++) p.visits += lacks(r->line[k], MOKU_REVIEW_CHECK) ? MOKU_REVIEW_CHECK : 0;
        }
    }

    return p;
}

moku_node* moku_review_next(moku_review* r, const moku_tree* t, const moku_review_options* o, int* visits) {
    if (!r->running) {
        return NULL;
    }
    *visits = o->visits;
    if (lacks(t->cursor, o->visits)) {
        return t->cursor;
    }
    for (int i = 0; i < r->n_line; i++) {
        if (lacks(r->line[i], o->visits)) {
            return r->line[i];
        }
    }

    // the worst of both players go first; looking again can turn up others, so there is a limit of twice as many positions
    // as it would take without that
    *visits = MOKU_REVIEW_CHECK;
    int mistakes[3][MOKU_MISTAKES_MAX];
    int n[3];
    for (int color = MOKU_BLACK; color <= MOKU_WHITE; color++) n[color] = moku_review_mistakes(r, color, o->mistakes, mistakes[color]);
    for (int i = 0; o->check && o->visits < MOKU_REVIEW_CHECK && i < 4 * o->mistakes; i++) {
        int color = (i / 2 % 2 == 0) ? MOKU_BLACK : MOKU_WHITE; // two positions of one, and then two of the other
        moku_node* node = (i / 4 < n[color]) ? r->line[mistakes[color][i / 4] - 1 + i % 2] : NULL;
        if (node == NULL || !lacks(node, MOKU_REVIEW_CHECK)) {
            continue;
        }
        if (node != r->checking) {
            r->checking = node;
            r->checks++;
        }
        if (r->checks > 8 * o->mistakes) {
            break;
        }
        return node;
    }
    r->running = false;

    return NULL;
}
