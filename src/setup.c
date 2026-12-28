#include "setup.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char* const shape_ids[MOKU_N_MARKS] = { NULL, "TR", "SQ", "CR", "MA" };

// the cell of two letters such as "pd", or MOKU_NO_POINT
static int read_point(const moku_board* b, const char* text) {
    int col = text[0] - 'a';
    int row = (text[0] != '\0') ? text[1] - 'a' : -1;
    if (col < 0 || col >= b->n || row < 0 || row >= b->n) {
        return MOKU_NO_POINT;
    }

    return moku_board_point(b, col, row);
}

void moku_marks_read(moku_marks* m, const moku_node* node) {
    const moku_board* b = &node->board;
    memset(m->shape, MOKU_NO_MARK, sizeof(m->shape));
    for (int p = 0; p < MOKU_BOARD_CELLS; p++) {
        m->label[p] = NULL;
    }
    for (int shape = 1; shape < MOKU_N_MARKS; shape++) {
        const moku_prop* prop = moku_tree_prop(node, shape_ids[shape]);
        for (const moku_value* value = (prop != NULL) ? prop->values : NULL; value != NULL; value = value->next) {
            // one point, or a rectangle such as "aa:cc"
            int from = read_point(b, value->text);
            int to = (from != MOKU_NO_POINT && value->text[2] == ':') ? read_point(b, value->text + 3) : from;
            if (from == MOKU_NO_POINT || to == MOKU_NO_POINT) {
                continue;
            }
            for (int row = from / b->stride; row <= to / b->stride; row++) {
                for (int col = from % b->stride; col <= to % b->stride; col++) {
                    m->shape[row * b->stride + col] = (uint8_t)shape;
                }
            }
        }
    }
    const moku_prop* labels = moku_tree_prop(node, "LB");
    for (const moku_value* value = (labels != NULL) ? labels->values : NULL; value != NULL; value = value->next) {
        int p = read_point(b, value->text);
        if (p != MOKU_NO_POINT && value->text[2] == ':' && value->text[3] != '\0') {
            m->label[p] = value->text + 3;
        }
    }
}

// makes a property out of the points where in is true; false when out of memory
static bool list_points(moku_tree* t, const char* id, const bool in[MOKU_BOARD_CELLS], moku_new_prop* out) {
    const moku_board* b = &t->cursor->board;
    *out = (moku_new_prop){ .id = id };
    moku_value** link = &out->values;
    for (int p = 0; p < b->stride * b->stride; p++) {
        if (!in[p]) {
            continue;
        }
        moku_value* value = moku_arena_push(&t->arena, sizeof(*value));
        char* text = moku_arena_push(&t->arena, 3);
        if (value == NULL || text == NULL) {
            return false;
        }
        text[0] = (char)('a' + p % b->stride - 1);
        text[1] = (char)('a' + p / b->stride - 1);
        value->text = text;
        *link = value;
        link = &value->next;
    }

    return true;
}

// whether the cursor can be changed in place, or needs a new node after it
static bool needs_node(const moku_tree* t) {
    return t->cursor->color != MOKU_EMPTY || t->cursor->first_child != NULL;
}

bool moku_setup_stone(moku_tree* t, int p, int color) {
    if (t->cursor->board.cells[p] == color) {
        return false;
    }
    moku_board after = t->cursor->board;
    moku_board_set(&after, p, color);

    // the properties say what differs from the position before the node
    bool add = needs_node(t);
    moku_board before;
    moku_board_init(&before, after.n);
    if (add) before = t->cursor->board;
    else if (t->cursor->parent != NULL) before = t->cursor->parent->board;
    static const char* const ids[] = { "AE", "AB", "AW" }; // by color
    moku_new_prop props[3];
    int n = 0;
    for (int i = 0; i < 3; i++) {
        bool in[MOKU_BOARD_CELLS] = { false };
        for (int q = 0; q < MOKU_BOARD_CELLS; q++) {
            in[q] = after.cells[q] == i && before.cells[q] != i;
        }
        if (!list_points(t, ids[i], in, &props[n])) {
            return false;
        }
        if (props[n].values != NULL || (!add && moku_tree_prop(t->cursor, ids[i]) != NULL)) n++;
    }

    return moku_tree_change(t, add, &after, props, n);
}

bool moku_setup_turn(moku_tree* t, int color) {
    if (t->cursor->board.to_move == color) {
        return false;
    }
    moku_board after = t->cursor->board;
    after.to_move = color;
    after.ko_point = MOKU_NO_POINT;
    moku_value* value = moku_arena_push(&t->arena, sizeof(*value));
    if (value == NULL) {
        return false;
    }
    value->text = (color == MOKU_BLACK) ? "B" : "W";

    return moku_tree_change(t, needs_node(t), &after, &(moku_new_prop){ "PL", value }, 1);
}

// makes the labels property out of m, with text on p if that is not NULL; false when out of memory
static bool list_labels(moku_tree* t, const moku_marks* m, int p, const char* text, moku_new_prop* out) {
    const moku_board* b = &t->cursor->board;
    *out = (moku_new_prop){ .id = "LB" };
    moku_value** link = &out->values;
    for (int q = 0; q < b->stride * b->stride; q++) {
        const char* label = (q == p) ? text : m->label[q];
        if (label == NULL) {
            continue;
        }
        moku_value* value = moku_arena_push(&t->arena, sizeof(*value));
        size_t size = strlen(label) + 4;
        char* copy = moku_arena_push(&t->arena, size);
        if (value == NULL || copy == NULL) {
            return false;
        }
        snprintf(copy, size, "%c%c:%s", 'a' + q % b->stride - 1, 'a' + q / b->stride - 1, label);
        value->text = copy;
        *link = value;
        link = &value->next;
    }

    return true;
}

// replaces whatever is on p with a shape or a label, either of which can be nothing
static bool replace(moku_tree* t, const moku_marks* m, int p, int shape, const char* label) {
    moku_new_prop props[3];
    int n = 0;
    for (int i = 1; i < MOKU_N_MARKS; i++) {
        if ((m->shape[p] == i) == (shape == i)) {
            continue;
        }
        bool in[MOKU_BOARD_CELLS];
        for (int q = 0; q < MOKU_BOARD_CELLS; q++) {
            in[q] = (q == p) ? shape == i : m->shape[q] == i;
        }
        if (!list_points(t, shape_ids[i], in, &props[n++])) {
            return false;
        }
    }
    if ((m->label[p] != NULL || label != NULL) && !list_labels(t, m, p, label, &props[n++])) {
        return false;
    }

    return moku_tree_change(t, false, NULL, props, n);
}

bool moku_setup_mark(moku_tree* t, int p, int shape) {
    moku_marks m;
    moku_marks_read(&m, t->cursor);

    return replace(t, &m, p, (m.shape[p] == shape) ? MOKU_NO_MARK : shape, NULL);
}

bool moku_setup_label(moku_tree* t, int p, bool number) {
    moku_marks m;
    moku_marks_read(&m, t->cursor);
    if (m.label[p] != NULL) {
        return replace(t, &m, p, MOKU_NO_MARK, NULL);
    }

    // the first one that isn't on the board
    char text[12] = "";
    for (int i = 0; text[0] == '\0' && (number || i < 52); i++) {
        if (number) snprintf(text, sizeof(text), "%d", i + 1);
        else snprintf(text, sizeof(text), "%c", (i < 26) ? 'A' + i : 'a' + i - 26);
        for (int q = 0; q < MOKU_BOARD_CELLS; q++) {
            if (m.label[q] != NULL && strcmp(m.label[q], text) == 0) {
                text[0] = '\0';
                break;
            }
        }
    }

    return text[0] != '\0' && replace(t, &m, p, MOKU_NO_MARK, text);
}
