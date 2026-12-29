#include "puzzle.h"
#include "sgf.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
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

bool moku_puzzle_is_correct(const moku_node* node) {
    const moku_prop* comment = moku_tree_prop(node, "C");
    return node->color != MOKU_EMPTY && (moku_tree_prop(node, "TE") != NULL || (comment != NULL && says_right(comment->values->text)));
}

// whether the line is solved with the move to node
static bool ends(const moku_puzzle* p, const moku_node* node) {
    return p->marked ? moku_puzzle_is_correct(node) : node->first_child == NULL;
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
    *p = (moku_puzzle){ .pace = 1.0 };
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

// turns the point at text, unless it is a pass
static void turn(char* text, int n, int way) {
    int col = text[0] - 'a';
    int row = text[1] - 'a';
    if (col < 0 || col >= n || row < 0 || row >= n) {
        return;
    }
    if (way & 1) col = n - 1 - col;
    if (way & 2) row = n - 1 - row;
    text[0] = (char)('a' + ((way & 4) ? row : col));
    text[1] = (char)('a' + ((way & 4) ? col : row));
}

// turns every point in the text of a game on n lines; false when it has something else than single points
static bool turn_all(char* text, int n, int way) {
    char* p = text;
    while (*p != '\0') {
        size_t length = strspn(p, "ABCDEFGHIJKLMNOPQRSTUVWXYZ");
        char id[8];
        snprintf(id, sizeof(id), " %.*s ", (length < 4) ? (int)length : 4, p);
        bool points = length > 0 && strstr(" B W AB AW AE TR SQ CR MA SL LB DD VW AR LN TB TW ", id) != NULL;
        p += (length > 0) ? length : 1;
        while (length > 0 && *(p += strspn(p, " \t\r\n")) == '[') {
            char* value = ++p;
            while (*p != '\0' && *p != ']') p += (*p == '\\' && p[1] != '\0') ? 2 : 1;
            bool single = p - value == 2 || (strcmp(id, " LB ") == 0 && p - value > 2);
            if (points && single) turn(value, n, way);
            else if (points && p != value) return false; // two corners of a rectangle, or the ends of a line
            if (*p != '\0') p++;
        }
    }

    return true;
}

bool moku_puzzle_open_turned(moku_puzzle* p, const char* text, int way) {
    if (!moku_puzzle_open(p, text) || way == 0) {
        return p->start != NULL;
    }
    size_t starts[2] = { 0, strlen(text) }; // of the game after this one, or the end
    moku_sgf_games(text, starts, 2);
    char* copy = calloc(starts[1] + 1, 1);
    if (copy != NULL) memcpy(copy, text, starts[1]);
    if (copy != NULL && turn_all(copy, p->start->board.n, way)) {
        moku_puzzle_close(p);
        moku_puzzle_open(p, copy);
    }
    free(copy);

    return p->start != NULL;
}

uint64_t moku_puzzle_key_of(const moku_board* b, int color) {
    uint64_t facts = (uint64_t)(b->n * 2 + (color == MOKU_WHITE));
    return (b->hash ^ facts) * 0x100000001b3; // fnv
}

uint64_t moku_puzzle_key(const moku_puzzle* p) {
    return moku_puzzle_key_of(&p->start->board, p->color);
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
        p->close = moku_tree_prop(node, MOKU_CLOSE) != NULL;
        p->missed = p->missed || !p->close;
    }
    else if (ends(p, node)) {
        p->state = MOKU_PUZZLE_SOLVED;
    }
    if (p->state != MOKU_PUZZLE_SOLVED && node->first_child != NULL) p->next = now + ANSWER * p->pace;

    return true;
}

void moku_puzzle_retry(moku_puzzle* p) {
    p->tree.cursor = (p->state == MOKU_PUZZLE_WRONG) ? p->back : p->start;
    p->state = MOKU_PUZZLE_ASKING;
    p->next = 0.0;
}

void moku_puzzle_show(moku_puzzle* p, double now) {
    p->missed = p->missed || p->state == MOKU_PUZZLE_ASKING || p->state == MOKU_PUZZLE_WRONG;
    if (p->state != MOKU_PUZZLE_ASKING) moku_puzzle_retry(p);
    p->state = MOKU_PUZZLE_SHOWING;
    p->next = now + STEP * p->pace;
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
    bool over = node->first_child == NULL;
    if (p->state == MOKU_PUZZLE_ASKING && (over || ends(p, node))) p->state = MOKU_PUZZLE_SOLVED;
    if (p->state == MOKU_PUZZLE_SHOWING && over) p->state = MOKU_PUZZLE_SHOWN;
    if (p->state == MOKU_PUZZLE_SHOWING) p->next = now + STEP * p->pace;

    return true;
}
