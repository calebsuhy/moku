#include "puzzle.h"
#include "sgf.h"

#include <ctype.h>
#include <string.h>

#define ANSWER 0.5 // seconds until a move is answered
#define STEP 0.7   // seconds between the moves of a line that is shown

static bool is_word(const char* text, const char* at, size_t length) {
    return (at == text || !isalpha((unsigned char)at[-1])) && !isalpha((unsigned char)at[length]);
}

// whether a comment says that this is the solution, which files do in a few ways
static bool says_right(const char* text) {
    const char* at = strstr(text, "RIGHT");
    if (at != NULL && is_word(text, at, 5)) {
        return true;
    }
    for (at = text; *at != '\0'; at++) {
        if (tolower((unsigned char)*at) == 'c' && strncmp(at + 1, "orrect", 6) == 0 && is_word(text, at, 7)) {
            return at - text < 4 || strncmp(at - 4, "not ", 4) != 0;
        }
    }

    return false;
}

// whether the line is solved with the move to node
static bool ends(const moku_puzzle* p, const moku_node* node) {
    if (!p->marked) {
        return node->first_child == NULL;
    }
    const moku_prop* comment = moku_tree_prop(node, "C");
    return node->color != MOKU_EMPTY && (moku_tree_prop(node, "TE") != NULL || (comment != NULL && says_right(comment->values->text)));
}

// whether the solution goes through node
static bool leads(const moku_puzzle* p, const moku_node* node) {
    if (!p->marked) {
        while (node != p->start && node->parent->first_child == node) node = node->parent;
        return node == p->start;
    }
    const moku_node* at = node;
    while (at != NULL && !ends(p, at)) at = moku_tree_walk(at, node);

    return at != NULL;
}

// the first child that the solution goes through, or else just the first one, or NULL
static moku_node* next_move(const moku_puzzle* p) {
    moku_node* node = p->tree.cursor->first_child;
    while (node != NULL && !leads(p, node)) node = node->next_sibling;

    return (node != NULL) ? node : p->tree.cursor->first_child;
}

bool moku_puzzle_open(moku_puzzle* p, const char* text) {
    *p = (moku_puzzle){ 0 };
    moku_sgf_error error;
    if (!moku_sgf_parse(&p->tree, text, &error)) {
        return false;
    }
    p->start = p->tree.root;
    while (p->start->first_child != NULL && p->start->first_child->color == MOKU_EMPTY) p->start = p->start->first_child;
    if (p->start->first_child == NULL) {
        moku_puzzle_close(p);
        return false;
    }
    p->color = p->start->first_child->color;
    p->marked = true;
    p->marked = leads(p, p->start);
    p->tree.cursor = p->start;

    return true;
}

void moku_puzzle_close(moku_puzzle* p) {
    moku_tree_free(&p->tree);
    *p = (moku_puzzle){ 0 };
}

bool moku_puzzle_can_play(const moku_puzzle* p, int point) {
    return p->start != NULL && p->state == MOKU_PUZZLE_ASKING && p->next == 0.0 && moku_tree_can_play(&p->tree, p->color, point);
}

bool moku_puzzle_play(moku_puzzle* p, int point, double now) {
    // a move that isn't in the file is added, and nothing leads on from there
    if (!moku_puzzle_can_play(p, point) || !moku_tree_play(&p->tree, p->color, point)) {
        return false;
    }
    moku_node* node = p->tree.cursor;
    if (!leads(p, node)) {
        p->state = MOKU_PUZZLE_WRONG;
        p->back = node->parent;
        p->missed = true;
    }
    else if (ends(p, node)) {
        p->state = MOKU_PUZZLE_SOLVED;
    }
    if (p->state != MOKU_PUZZLE_SOLVED && node->first_child != NULL) p->next = now + ANSWER;

    return true;
}

void moku_puzzle_retry(moku_puzzle* p) {
    p->tree.cursor = (p->state == MOKU_PUZZLE_WRONG) ? p->back : p->start;
    p->state = MOKU_PUZZLE_ASKING;
    p->next = 0.0;
}

void moku_puzzle_show(moku_puzzle* p, double now) {
    if (p->state == MOKU_PUZZLE_ASKING) p->missed = true;
    else moku_puzzle_retry(p);
    p->state = MOKU_PUZZLE_SHOWING;
    p->next = now + STEP;
}

bool moku_puzzle_update(moku_puzzle* p, double now) {
    if (p->next == 0.0 || now < p->next) {
        return false;
    }
    p->next = 0.0;
    moku_node* node = next_move(p);
    if (node == NULL) {
        return false;
    }
    p->tree.cursor = node;
    bool over = ends(p, node) || node->first_child == NULL;
    if (p->state == MOKU_PUZZLE_ASKING && over) p->state = MOKU_PUZZLE_SOLVED;
    if (p->state == MOKU_PUZZLE_SHOWING && over) p->state = MOKU_PUZZLE_SHOWN;
    if (p->state == MOKU_PUZZLE_SHOWING) p->next = now + STEP;

    return true;
}
