#include "tree.h"
#include "board.h"
#include "arena.h"
#include <string.h>

// the child of node with this move, or NULL
static moku_node* find_child(const moku_node* node, int color, int point) {
    for (moku_node* child = node->first_child; child != NULL; child = child->next_sibling) {
        if (child->color == color && child->point == point) {
            return child;
        }
    }

    return NULL;
}

// whether any position from node back to the root has this hash
static bool repeats(const moku_node* node, uint64_t hash) {
    for (const moku_node* n = node; n != NULL; n = n->parent) {
        if (n->board.hash == hash) {
            return true;
        }
    }

    return false;
}

bool moku_tree_init(moku_tree* t, int n) {
    *t = (moku_tree){ 0 };
    moku_node* root = moku_arena_push(&t->arena, sizeof(*root));
    if (root == NULL) {
        return false;
    }

    root->parent = NULL;
    root->first_child = NULL;
    root->next_sibling = NULL;
    root->color = MOKU_EMPTY;
    root->point = MOKU_NO_POINT;
    moku_board_init(&root->board, n);

    t->root = root;
    t->cursor = root; 

    return true;
}

void moku_tree_free(moku_tree* t) {
    moku_arena_free(&t->arena);
    t->root = NULL;
    t->cursor = NULL;
}

int moku_tree_depth(const moku_tree* t) {
    int counter = 0;
    moku_node* pointer = t->cursor;
    while (pointer->parent != NULL) {
        if (pointer->color != MOKU_EMPTY) {
            counter++;
        }
        pointer = pointer->parent;
    }

    return counter;
}

int moku_tree_passes(const moku_tree* t) {
    int passes = 0;
    moku_node* pointer = t->cursor;
    while (pointer->point == MOKU_NO_POINT && pointer->color != MOKU_EMPTY) {
        pointer = pointer->parent;
        passes++;
    }

    return passes;
}

bool moku_tree_play(moku_tree* t, int color, int p) {
    // check if move has already been played in this position
    moku_node* child = find_child(t->cursor, color, p);
    if (child != NULL) {
        t->cursor = child;
        return true;
    }

    moku_board b = t->cursor->board;
    if (!moku_board_play(&b, color, p)) {
        return false;
    }
    if (repeats(t->cursor, b.hash)) {
        return false;
    }
        
    return moku_tree_append(t, color, p, &b);
}

bool moku_tree_back(moku_tree* t) {
    if (t->cursor->parent == NULL) {
        return false;
    }
    t->cursor = t->cursor->parent;
    return true;
}

bool moku_tree_forward(moku_tree* t) {
    if (t->cursor->first_child == NULL) {
        return false;
    }
    t->cursor = t->cursor->first_child;
    return true;
}

bool moku_tree_prev(moku_tree* t) {
    if (t->cursor->parent == NULL) {
        return false;
    }

    moku_node* pointer = t->cursor->parent->first_child;
    if (pointer == t->cursor) {
        return false; // nothing comes before the first child
    }

    while (pointer->next_sibling != t->cursor) {
        pointer = pointer->next_sibling;
    }

    t->cursor = pointer;
    return true;
}

bool moku_tree_next(moku_tree* t) {
    if (t->cursor->next_sibling == NULL) {
        return false;
    }
    t->cursor = t->cursor->next_sibling;
    return true;
}

void moku_tree_start(moku_tree* t) {
    t->cursor = t->root;
}

void moku_tree_end(moku_tree* t) {
    while (moku_tree_forward(t)) {
        continue;
    }
}

bool moku_tree_can_play(const moku_tree* t, int color, int p) {
    moku_board b = t->cursor->board;
    if (!moku_board_play(&b, color, p)) {
        return false;
    }

    return !repeats(t->cursor, b.hash);
}

bool moku_tree_pass(moku_tree* t) {
    int color = t->cursor->board.to_move;
    moku_node* child = find_child(t->cursor, color, MOKU_NO_POINT);
    if (child != NULL) {
        t->cursor = child;
        return true;
    }

    moku_board b = t->cursor->board;
    moku_board_pass(&b);

    return moku_tree_append(t, color, MOKU_NO_POINT, &b);
}

bool moku_tree_append(moku_tree* t, int color, int point, const moku_board* after) {
    moku_node* child = moku_arena_push(&t->arena, sizeof(*child));
    if (child == NULL) {
        return false;
    }

    child->parent = t->cursor;
    child->first_child = NULL;
    child->next_sibling = NULL;
    child->color = color;
    child->point = point;
    child->board = *after;

    moku_node* parent = t->cursor;
    if (parent->first_child == NULL) {
        parent->first_child = child;
    }
    else {
        moku_node* last = parent->first_child;
        while (last->next_sibling != NULL) {
            last = last->next_sibling;
        }

        last->next_sibling = child;
    }

    t->cursor = child;

    return true;
}

moku_prop* moku_tree_prop(const moku_node* node, const char* id) {
    for (moku_prop* prop = node->props; prop != NULL; prop = prop->next) {
        if (strcmp(id, prop->id) == 0) {
            return prop;
        }
    }

    return NULL;
}
