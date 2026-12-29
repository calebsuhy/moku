#include "review.h"
#include "sgf.h"

#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#define END "MOKUEND" // the property that marks where the line of a finished review ends

// makes room for n nodes in the line
static bool reserve(moku_review* r, int n) {
    if (n <= r->max_line) {
        return true;
    }
    moku_node** line = realloc(r->line, 2 * (size_t)n * sizeof(*line));
    if (line == NULL) {
        return false;
    }
    r->line = line;
    r->max_line = 2 * n;

    return true;
}

// finds the positions of the line again
static bool find_line(moku_review* r, const moku_tree* t) {
    moku_node* through = (r->through != NULL) ? r->through : t->root;
    int before = 0;
    for (moku_node* node = through; node->parent != NULL; node = node->parent) {
        before++;
        if (!moku_tree_linked(node)) {
            through = node->parent; // everything from node on was deleted
            before = 0;
        }
    }
    int n = before + 1;
    for (const moku_node* node = through; node != r->last && node->first_child != NULL; node = node->first_child) n++;
    if (!reserve(r, n)) {
        return false;
    }

    r->through = through;
    r->n_line = n;
    r->n_all = n;
    r->version = t->version;
    moku_node* node = through;
    for (int i = before; i >= 0; i--, node = node->parent) r->line[i] = node;
    node = through->first_child;
    for (int i = before + 1; i < n; i++, node = node->first_child) r->line[i] = node;

    return true;
}

bool moku_review_update(moku_review* r, const moku_tree* t) {
    if ((r->line == NULL || r->version != t->version) && !find_line(r, t)) {
        return false;
    }
    r->n_all = r->n_line; // a mark doesn't change the tree's version, so these are found every time
    for (int i = 0; i < r->n_line; i++) {
        for (moku_node* node = r->line[i]->first_child; node != NULL; node = node->next_sibling) {
            bool played = i + 1 < r->n_line && node == r->line[i + 1];
            if (played || moku_tree_prop(node, "BM") == NULL) continue;
            if (!reserve(r, r->n_all + 1)) return false;
            r->line[r->n_all++] = node;
        }
    }

    return true;
}

void moku_review_reset(moku_review* r) {
    free(r->line);
    *r = (moku_review){ 0 };
}

// the position a finished review ended with, or NULL
static moku_node* find_end(const moku_tree* t) {
    moku_node* node = t->root;
    while (node != NULL && moku_tree_prop(node, END) == NULL) node = moku_tree_walk(node, t->root);
    return node;
}

void moku_review_restore(moku_review* r, const moku_tree* t) {
    r->through = find_end(t);
    r->last = r->through;
}

void moku_review_start(moku_review* r, const moku_tree* t) {
    if (moku_review_find(r, t->cursor) == -1) {
        r->through = t->cursor;
        r->last = NULL;
        r->version = t->version - 1; // so the line is found again
    }
    r->running = moku_review_update(r, t);
    if (r->running && r->last == NULL) r->last = r->line[r->n_line - 1];
    r->checks = 0;
    r->checking = NULL;
}

bool moku_review_lacks(const moku_node* node, int visits) {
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

bool moku_review_exact(const moku_node* node) {
    return !moku_review_lacks(node, MOKU_REVIEW_CHECK) && !moku_review_lacks(node->parent, MOKU_REVIEW_CHECK);
}

// how many nodes there are to look at
static int count(const moku_review* r, const moku_review_options* o) {
    return o->taken ? r->n_all : r->n_line;
}

int moku_review_mistakes(const moku_review* r, const moku_review_options* o, int color, moku_node* out[]) {
    int n = 0;
    for (int i = 1; i < count(r, o); i++) {
        moku_node* node = r->line[i];
        float lost = moku_analysis_lost(node);
        if (lost < 1.0f || (color != MOKU_EMPTY && node->color != color)) {
            continue;
        }
        // put it in its place, and drop the last one when there are too many
        int at = n;
        while (at > 0 && moku_analysis_lost(out[at - 1]) < lost) at--;
        if (at == o->mistakes) {
            continue;
        }
        if (n < o->mistakes) n++;
        memmove(&out[at + 1], &out[at], (size_t)(n - 1 - at) * sizeof(out[0]));
        out[at] = node;
    }

    return n;
}

float moku_review_total(const moku_review* r, int color) {
    float total = 0.0f;
    for (int i = 1; i < r->n_line; i++) {
        float lost = moku_analysis_lost(r->line[i]);
        if (lost >= 1.0f && r->line[i]->color == color) total += lost;
    }

    return total;
}

moku_progress moku_review_progress(const moku_review* r, const moku_review_options* o) {
    moku_progress p = { .total = count(r, o) };
    for (int i = 0; i < p.total; i++) p.done += !moku_review_lacks(r->line[i], o->visits);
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
        moku_node* mistakes[MOKU_MISTAKES_MAX];
        int n = moku_review_mistakes(r, o, color, mistakes);
        p.total += n;
        for (int i = 0; i < n; i++) {
            p.done += moku_review_exact(mistakes[i]);
            p.visits += (moku_review_lacks(mistakes[i]->parent, MOKU_REVIEW_CHECK) + moku_review_lacks(mistakes[i], MOKU_REVIEW_CHECK)) * MOKU_REVIEW_CHECK;
        }
    }

    return p;
}

moku_node* moku_review_next(moku_review* r, moku_tree* t, const moku_review_options* o, int* visits) {
    if (!r->running) {
        return NULL;
    }
    *visits = o->visits;
    if (moku_review_lacks(t->cursor, o->visits)) {
        return t->cursor;
    }
    for (int i = 0; i < count(r, o); i++) {
        if (moku_review_lacks(r->line[i], o->visits)) {
            return r->line[i];
        }
    }

    // the worst of both players go first; looking again can turn up others, so there is a limit of twice as many positions
    // as it would take without that
    *visits = MOKU_REVIEW_CHECK;
    moku_node* mistakes[3][MOKU_MISTAKES_MAX];
    int n[3];
    for (int color = MOKU_BLACK; color <= MOKU_WHITE; color++) n[color] = moku_review_mistakes(r, o, color, mistakes[color]);
    for (int i = 0; o->check && o->visits < MOKU_REVIEW_CHECK && i < 4 * o->mistakes; i++) {
        int color = (i / 2 % 2 == 0) ? MOKU_BLACK : MOKU_WHITE; // two positions of one, and then two of the other
        moku_node* node = (i / 4 < n[color]) ? mistakes[color][i / 4] : NULL;
        if (node != NULL && i % 2 == 0) node = node->parent;
        if (node == NULL || !moku_review_lacks(node, MOKU_REVIEW_CHECK)) {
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
    moku_node* end = r->line[r->n_line - 1];
    moku_node* old = find_end(t);
    if (old != NULL && old != end) moku_sgf_set_text(t, old, END, "");
    if (old != end) moku_sgf_set_text(t, end, END, "1");
    t->changed = true;

    return NULL;
}
