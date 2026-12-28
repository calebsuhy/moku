#include "tree.h"
#include "board.h"
#include "arena.h"
#include <stdlib.h>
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

// one step of a change that can be undone; every step can be reversed on its own
struct moku_change {
    bool first;           // whether a change starts here; undo stops after it
    moku_node* node;
    moku_node* before;    // the cursor before and after
    moku_node* after;

    // the node is added as this child of its parent, or removed; -1 for a step that does neither
    int index;
    bool add;

    // or its property has other values, where NULL means it is not there
    moku_prop* prop;
    moku_value* old_values;
    moku_value* new_values;

    // or its position is another one
    moku_board* old_board;
    moku_board* new_board;
};

// the node after this one when going through everything under top, starting with top itself; NULL at the end
static moku_node* next_under(const moku_node* node, const moku_node* top) {
    if (node->first_child != NULL) {
        return node->first_child;
    }
    while (node != top && node->next_sibling == NULL) {
        node = node->parent;
    }

    return (node != top) ? node->next_sibling : NULL;
}

// nodes in the tree under top, counting top
static int count_nodes(const moku_node* top) {
    int n = 0;
    for (const moku_node* node = top; node != NULL; node = next_under(node, top)) {
        n++;
    }

    return n;
}

static int child_index(const moku_node* node) {
    int i = 0;
    for (const moku_node* child = node->parent->first_child; child != node; child = child->next_sibling) {
        i++;
    }

    return i;
}

// takes node out of its parent's children, or puts it in as the one at index
static void link_node(moku_tree* t, moku_node* node, int index, bool add) {
    moku_node* parent = node->parent;
    moku_node* previous = NULL;
    moku_node** link = &parent->first_child;
    for (int i = 0; i < index; i++) {
        previous = *link;
        link = &previous->next_sibling;
    }
    if (add) {
        node->next_sibling = *link;
        *link = node;
        if (node->next_sibling == NULL) parent->last_child = node;
    }
    else {
        *link = node->next_sibling;
        if (parent->last_child == node) parent->last_child = previous;
        node->next_sibling = NULL;
    }
    t->n_nodes += add ? count_nodes(node) : -count_nodes(node);
}

// gives node's property these values, or takes it out when there are none
static void set_values(moku_node* node, moku_prop* prop, moku_value* values) {
    moku_prop** link = &node->props;
    while (*link != NULL && *link != prop) {
        link = &(*link)->next;
    }
    if (values != NULL) {
        prop->values = values;
        if (*link == NULL) {
            // back before the property it was taken out in front of, which it still points to, or else at the end
            for (link = &node->props; *link != NULL && *link != prop->next; link = &(*link)->next) {}
            prop->next = *link;
            *link = prop;
        }
    }
    else if (*link != NULL) {
        *link = prop->next;
    }
}

// does one step, or takes it back
static void apply(moku_tree* t, const moku_change* c, bool forward) {
    if (c->index >= 0) {
        link_node(t, c->node, c->index, c->add == forward);
    }
    else if (c->prop != NULL) {
        set_values(c->node, c->prop, forward ? c->new_values : c->old_values);
    }
    else {
        c->node->board = forward ? *c->new_board : *c->old_board;
        c->node->analysis = NULL; // it was about the other position
        c->node->refused = false;
    }
    t->changed = true;
    if (c->prop == NULL) t->version++;
}

// makes room for a change of up to n steps and forgets what could be done again; false when out of memory
static bool reserve(moku_tree* t, int n) {
    if (t->max_changes - t->n_done < n) {
        int max = 2 * t->max_changes + n + 16;
        moku_change* changes = realloc(t->changes, (size_t)max * sizeof(*changes));
        if (changes == NULL) {
            return false;
        }
        t->changes = changes;
        t->max_changes = max;
    }
    t->n_changes = t->n_done;

    return true;
}

// adds a step to the record, which must have room for it
static void record(moku_tree* t, moku_change c) {
    t->changes[t->n_done++] = c;
    t->n_changes = t->n_done;
}

bool moku_tree_undo(moku_tree* t) {
    if (t->n_done == 0) {
        return false;
    }
    const moku_change* c;
    do {
        c = &t->changes[--t->n_done];
        apply(t, c, false);
    } while (!c->first);
    t->cursor = c->before;

    return true;
}

bool moku_tree_redo(moku_tree* t) {
    if (t->n_done == t->n_changes) {
        return false;
    }
    do {
        const moku_change* c = &t->changes[t->n_done++];
        apply(t, c, true);
        t->cursor = c->after;
    } while (t->n_done < t->n_changes && !t->changes[t->n_done].first);

    return true;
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
    t->n_nodes = 1;

    return true;
}

void moku_tree_free(moku_tree* t) {
    moku_arena_free(&t->arena);
    free(t->changes);
    *t = (moku_tree){ 0 };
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

// moku_tree_append that can be undone
static bool add_move(moku_tree* t, int color, int p, const moku_board* after) {
    moku_node* before = t->cursor;
    if (!reserve(t, 1) || !moku_tree_append(t, color, p, after)) {
        return false;
    }
    record(t, (moku_change){ .first = true, .node = t->cursor, .before = before, .after = t->cursor,
        .index = child_index(t->cursor), .add = true });

    return true;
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

    return add_move(t, color, p, &b);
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

    return add_move(t, color, MOKU_NO_POINT, &b);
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
        parent->last_child->next_sibling = child;
    }

    parent->last_child = child;
    t->cursor = child;
    t->n_nodes++;
    t->changed = true;
    t->version++;

    return true;
}

bool moku_tree_change(moku_tree* t, bool add, const moku_board* after, const moku_new_prop* props, int n) {
    // everything that can fail comes first
    moku_node* before = t->cursor;
    moku_board* boards = (after != NULL) ? moku_arena_push(&t->arena, 2 * sizeof(*boards)) : NULL;
    moku_prop* targets[8];
    if (n > 8 || (after != NULL && boards == NULL) || !reserve(t, n + 2)) {
        return false;
    }
    for (int i = 0; i < n; i++) {
        targets[i] = add ? NULL : moku_tree_prop(before, props[i].id);
        if (targets[i] == NULL) targets[i] = moku_arena_push(&t->arena, sizeof(*targets[i]));
        if (targets[i] == NULL) {
            return false;
        }
        targets[i]->id = props[i].id;
    }
    if (add && !moku_tree_append(t, MOKU_EMPTY, MOKU_NO_POINT, &before->board)) {
        return false;
    }

    moku_node* node = t->cursor;
    moku_change base = { .first = true, .node = node, .before = before, .after = node, .index = -1 };
    if (add) {
        moku_change c = base;
        c.index = child_index(node);
        c.add = true;
        record(t, c);
        base.first = false;
    }
    if (after != NULL) {
        boards[0] = node->board;
        boards[1] = *after;
        moku_change c = base;
        c.old_board = &boards[0];
        c.new_board = &boards[1];
        record(t, c);
        apply(t, &c, true);
        base.first = false;
    }
    for (int i = 0; i < n; i++) {
        moku_change c = base;
        c.prop = targets[i];
        c.old_values = targets[i]->values; // NULL for a new one
        c.new_values = props[i].values;
        record(t, c);
        apply(t, &c, true);
        base.first = false;
    }

    return !base.first;
}

bool moku_tree_delete(moku_tree* t) {
    moku_node* node = t->cursor;
    if (node->parent == NULL || !reserve(t, 1)) {
        return false;
    }
    moku_change c = { .first = true, .node = node, .before = node, .after = node->parent, .index = child_index(node) };
    record(t, c);
    apply(t, &c, true);
    t->cursor = node->parent;

    return true;
}

// moves node to another place among its siblings, as two steps of a change
static void move_node(moku_tree* t, moku_node* node, int to, bool first) {
    moku_change c = { .first = first, .node = node, .before = t->cursor, .after = t->cursor, .index = child_index(node) };
    record(t, c);
    apply(t, &c, true);
    c.first = false;
    c.index = to;
    c.add = true;
    record(t, c);
    apply(t, &c, true);
}

bool moku_tree_reorder(moku_tree* t, int step) {
    moku_node* node = t->cursor;
    while (node->parent != NULL && node->parent->first_child == node->parent->last_child) {
        node = node->parent; // not a choice between moves here, so the variation starts earlier
    }
    if (node->parent == NULL) {
        return false;
    }
    int index = child_index(node);
    bool possible = (step < 0) ? index > 0 : node->next_sibling != NULL;
    if (!possible || !reserve(t, 2)) {
        return false;
    }
    move_node(t, node, index + step, true);

    return true;
}

bool moku_tree_promote(moku_tree* t) {
    int moves = 0;
    for (const moku_node* node = t->cursor; node->parent != NULL; node = node->parent) {
        moves += node->parent->first_child != node;
    }
    if (moves == 0 || !reserve(t, 2 * moves)) {
        return false;
    }
    bool first = true;
    for (moku_node* node = t->cursor; node->parent != NULL; node = node->parent) {
        if (node->parent->first_child != node) {
            move_node(t, node, 0, first);
            first = false;
        }
    }

    return true;
}

void moku_tree_forget_analysis(moku_tree* t) {
    for (moku_node* node = t->root; node != NULL; node = next_under(node, t->root)) {
        node->analysis = NULL;
        node->refused = false;
    }
    for (int i = 0; i < t->n_changes; i++) { // and what undo could bring back
        moku_node* top = t->changes[i].node;
        for (moku_node* node = top; node != NULL; node = next_under(node, top)) {
            node->analysis = NULL;
            node->refused = false;
        }
    }
    t->version++;
}

moku_prop* moku_tree_prop(const moku_node* node, const char* id) {
    for (moku_prop* prop = node->props; prop != NULL; prop = prop->next) {
        if (strcmp(id, prop->id) == 0) {
            return prop;
        }
    }

    return NULL;
}

bool moku_tree_linked(const moku_node* node) {
    const moku_node* child = node->parent->first_child;
    while (child != NULL && child != node) {
        child = child->next_sibling;
    }

    return child != NULL;
}
