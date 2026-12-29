#define _XOPEN_SOURCE 700 // for open_memstream
#include "author.h"
#include "puzzle.h"
#include "setup.h"
#include "sgf.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define KEEP 10 // moves of a line after it leaves the solution

const moku_node* moku_author_start(const moku_node* node) {
    while (node->first_child != NULL && node->first_child->color == MOKU_EMPTY) node = node->first_child;
    return node;
}

moku_lines moku_author_count(const moku_node* start) {
    moku_lines lines = { 0 };
    const moku_node* node = start->first_child;
    while (node != NULL) {
        bool correct = moku_puzzle_is_correct(node);
        bool close = !correct && moku_tree_prop(node, MOKU_CLOSE) != NULL;
        bool wrong = !correct && !close && node->first_child == NULL;
        lines.correct += correct;
        lines.close += close;
        lines.wrong += wrong;
        node = (correct || close) ? moku_tree_skip(node, start) : moku_tree_walk(node, start);
    }

    return lines;
}

// the first correct move from node on, or NULL
static const moku_node* find_correct(const moku_node* node) {
    const moku_node* at = node;
    while (at != NULL && !moku_puzzle_is_correct(at)) at = moku_tree_walk(at, node);

    return at;
}

// whether node leaves the solution; a reply that leads nowhere isn't a mistake of the one who solves it
static bool is_miss(const moku_node* node) {
    bool alone = node->parent == NULL || (node->parent->first_child == node && node->next_sibling == NULL); // which saves a search
    if (alone || node->color == MOKU_EMPTY || find_correct(node) != NULL) {
        return false;
    }
    const moku_node* correct = find_correct(node->parent);

    return correct != NULL && correct != node->parent && correct->color == node->color;
}

moku_role moku_author_role(const moku_node* node) {
    if (node->color == MOKU_EMPTY) return MOKU_ROLE_START;
    if (moku_puzzle_is_correct(node)) return MOKU_ROLE_CORRECT;
    if (moku_tree_prop(node, MOKU_CLOSE) != NULL) return MOKU_ROLE_CLOSE;
    if (find_correct(node) != NULL) return MOKU_ROLE_LEADS;
    for (const moku_node* before = node->parent; before != NULL; before = before->parent) {
        if (moku_puzzle_is_correct(before)) return MOKU_ROLE_AFTER;
        if (moku_tree_prop(before, MOKU_CLOSE) != NULL || is_miss(before)) return MOKU_ROLE_WHY;
    }

    return is_miss(node) ? MOKU_ROLE_MISS : MOKU_ROLE_OPEN;
}

// whether node is on the way to the solution, or not far from it
static bool is_near(const moku_node* node, const moku_node* start) {
    int far = 0;
    for (; node != start && far <= KEEP && find_correct(node) == NULL; node = node->parent) far++;

    return far <= KEEP;
}

// copies the properties of from that are in ids, which has a space on both sides of each; their values stay where they are
static bool copy_props(moku_tree* t, const moku_node* from, const char* ids) {
    for (const moku_prop* prop = from->props; prop != NULL; prop = prop->next) {
        char id[16];
        int length = snprintf(id, sizeof(id), " %s ", prop->id);
        if (length >= (int)sizeof(id) || strstr(ids, id) == NULL) {
            continue;
        }
        moku_prop* copy = moku_arena_push(&t->arena, sizeof(*copy));
        if (copy == NULL) {
            return false;
        }
        *copy = *prop;
        copy->next = t->cursor->props;
        t->cursor->props = copy;
    }

    return true;
}

// makes the position of start the root of t
static bool copy_start(moku_tree* t, const moku_node* start) {
    const moku_board* b = &start->board;
    for (int p = 0; p < MOKU_BOARD_CELLS; p++) {
        if (b->cells[p] == MOKU_BLACK || b->cells[p] == MOKU_WHITE) moku_setup_stone(t, p, b->cells[p]);
    }
    int color = start->first_child->color;
    moku_setup_turn(t, moku_board_opponent(color)); // so that it is in the file for black too
    moku_setup_turn(t, color);
    bool ok = t->root->board.hash == b->hash && copy_props(t, start, " C TR SQ CR MA LB ");

    // where the last move was, unless there is a mark already
    moku_marks marks;
    moku_marks_read(&marks, t->root);
    int last = (start->color != MOKU_EMPTY) ? start->point : MOKU_NO_POINT;
    if (last != MOKU_NO_POINT && marks.shape[last] == MOKU_NO_MARK && marks.label[last] == NULL) moku_setup_mark(t, last, MOKU_CIRCLE);

    return ok;
}

// copies the moves after start
static bool copy_moves(moku_tree* t, const moku_node* start) {
    moku_node* parent = t->root; // the copy of the parent of node
    const moku_node* node = start->first_child;
    while (node != NULL) {
        bool near = is_near(node, start);
        t->cursor = parent;
        if (near && (!moku_tree_append(t, node->color, node->point, &node->board) || !copy_props(t, node, " C TR SQ CR MA LB TE AB AW AE PL " MOKU_CLOSE " "))) {
            return false;
        }
        if (near && node->first_child != NULL) {
            parent = t->cursor;
            node = node->first_child;
            continue;
        }
        while (node->next_sibling == NULL && node->parent != start) {
            node = node->parent;
            parent = parent->parent;
        }
        node = node->next_sibling;
    }

    return true;
}

char* moku_author_write(const moku_node* start) {
    moku_tree t;
    if (start->first_child == NULL || !moku_tree_init(&t, start->board.n)) {
        return NULL;
    }
    char* text = NULL;
    size_t size = 0;
    FILE* file = (copy_start(&t, start) && copy_moves(&t, start)) ? open_memstream(&text, &size) : NULL;
    if (file != NULL) moku_sgf_write(&t, file);
    bool ok = file != NULL && !ferror(file);
    if (file != NULL) ok = fclose(file) == 0 && ok;
    moku_tree_free(&t);
    if (!ok) {
        free(text);
        return NULL;
    }

    return text;
}
