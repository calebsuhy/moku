#include "layout.h"

#include <stdlib.h>

// places first and its first children on the highest row with room for them, then their other variations below
static void place(moku_layout* l, moku_node* first, int col, int from_row) {
    moku_chain* chain = &l->chains[l->n_chains++];
    *chain = (moku_chain){ .start = l->n_nodes, .col = col, .from_row = from_row };
    int row = 0;
    for (moku_node* node = first; node != NULL; node = node->first_child) {
        int below = l->bottom[col + chain->n] + 1;
        row = (below > row) ? below : row;
        l->nodes[l->n_nodes++] = node;
        chain->n++;
    }

    chain->row = row;
    for (int i = (from_row >= 0) ? -1 : 0; i < chain->n; i++) { // the line down from the parent needs room too
        l->bottom[col + i] = row;
    }
    l->n_rows = (row >= l->n_rows) ? row + 1 : l->n_rows;
    l->n_cols = (col + chain->n > l->n_cols) ? col + chain->n : l->n_cols;

    // from the end back, so the line down to an early variation doesn't cross a later one
    for (int i = chain->n - 1; i >= 0; i--) {
        moku_node* child = l->nodes[chain->start + i]->first_child;
        while (child != NULL && child->next_sibling != NULL) {
            child = child->next_sibling;
            place(l, child, col + i + 1, row);
        }
    }
}

bool moku_layout_make(moku_layout* l, const moku_tree* t) {
    moku_layout_free(l);
    size_t n = (size_t)t->n_nodes; // no array needs more than one entry per node
    l->nodes = malloc(n * sizeof(*l->nodes));
    l->chains = malloc(n * sizeof(*l->chains));
    l->bottom = malloc(n * sizeof(*l->bottom));
    if (l->nodes == NULL || l->chains == NULL || l->bottom == NULL) {
        moku_layout_free(l);
        return false;
    }
    for (size_t i = 0; i < n; i++) {
        l->bottom[i] = -1;
    }
    place(l, t->root, 0, -1);
    l->version = t->version;

    return true;
}

void moku_layout_free(moku_layout* l) {
    free(l->nodes);
    free(l->chains);
    free(l->bottom);
    *l = (moku_layout){ 0 };
}

moku_node* moku_layout_at(const moku_layout* l, int col, int row) {
    for (int i = 0; i < l->n_chains; i++) {
        const moku_chain* chain = &l->chains[i];
        if (chain->row == row && col >= chain->col && col < chain->col + chain->n) {
            return l->nodes[chain->start + col - chain->col];
        }
    }

    return NULL;
}

bool moku_layout_find(const moku_layout* l, const moku_node* node, int* col, int* row) {
    for (int i = 0; i < l->n_chains; i++) {
        const moku_chain* chain = &l->chains[i];
        for (int j = 0; j < chain->n; j++) {
            if (l->nodes[chain->start + j] == node) {
                *col = chain->col + j;
                *row = chain->row;
                return true;
            }
        }
    }

    return false;
}
