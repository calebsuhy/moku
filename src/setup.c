#include "setup.h"
#include "puzzle.h"
#include "sgf.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char* const shape_ids[MOKU_N_MARKS] = { NULL, "TR", "SQ", "CR", "MA" };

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
            int from = moku_sgf_point(b, value->text);
            int to = (from != MOKU_NO_POINT && value->text[2] == ':') ? moku_sgf_point(b, value->text + 3) : from;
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
        int p = moku_sgf_point(b, value->text);
        if (p != MOKU_NO_POINT && value->text[2] == ':' && value->text[3] != '\0') {
            m->label[p] = value->text + 3;
        }
    }
}

// makes a property with a value for each cell whose text is not NULL: the point, and then the text after a ':' unless it
// is empty; false when out of memory
static bool list_values(moku_tree* t, const char* id, const char* const text[MOKU_BOARD_CELLS], moku_new_prop* out) {
    int stride = t->cursor->board.stride;
    *out = (moku_new_prop){ .id = id };
    moku_value** link = &out->values;
    for (int p = 0; p < MOKU_BOARD_CELLS; p++) {
        if (text[p] == NULL) {
            continue;
        }
        size_t size = strlen(text[p]) + 4;
        moku_value* value = moku_arena_push(&t->arena, sizeof(*value));
        char* copy = moku_arena_push(&t->arena, size);
        if (value == NULL || copy == NULL) {
            return false;
        }
        snprintf(copy, size, "%c%c%s%s", 'a' + p % stride - 1, 'a' + p / stride - 1, (text[p][0] != '\0') ? ":" : "", text[p]);
        value->text = copy;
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
        const char* text[MOKU_BOARD_CELLS];
        for (int q = 0; q < MOKU_BOARD_CELLS; q++) {
            text[q] = (after.cells[q] == i && before.cells[q] != i) ? "" : NULL;
        }
        if (!list_values(t, ids[i], text, &props[n])) {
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

// replaces whatever is on p with a shape or a label, either of which can be nothing
static bool replace(moku_tree* t, moku_marks* m, int p, int shape, const char* label) {
    moku_new_prop props[3];
    int n = 0;
    for (int i = 1; i < MOKU_N_MARKS; i++) {
        if ((m->shape[p] == i) == (shape == i)) {
            continue;
        }
        const char* text[MOKU_BOARD_CELLS];
        for (int q = 0; q < MOKU_BOARD_CELLS; q++) {
            text[q] = (((q == p) ? shape : m->shape[q]) == i) ? "" : NULL;
        }
        if (!list_values(t, shape_ids[i], text, &props[n++])) {
            return false;
        }
    }
    bool labels = m->label[p] != label; // unless there is none before and after
    m->label[p] = label;
    if (labels && !list_values(t, "LB", m->label, &props[n++])) {
        return false;
    }

    return moku_tree_change(t, false, NULL, props, n);
}

bool moku_setup_mark(moku_tree* t, int p, int shape) {
    moku_marks m;
    moku_marks_read(&m, t->cursor);

    return replace(t, &m, p, (m.shape[p] == shape) ? MOKU_NO_MARK : shape, NULL);
}

moku_answer_kind moku_setup_answer(const moku_node* node) {
    if (moku_tree_prop(node, "TE") != NULL) return MOKU_ANSWER_CORRECT;
    return (moku_tree_prop(node, MOKU_CLOSE) != NULL) ? MOKU_ANSWER_CLOSE : MOKU_ANSWER_NONE;
}

bool moku_setup_set_answer(moku_tree* t, moku_answer_kind kind) {
    moku_value* value = moku_arena_push(&t->arena, sizeof(*value));
    if (value == NULL || t->cursor->color == MOKU_EMPTY || moku_setup_answer(t->cursor) == kind) {
        return false;
    }
    value->text = "1";
    moku_new_prop props[] = { { "TE", (kind == MOKU_ANSWER_CORRECT) ? value : NULL }, { MOKU_CLOSE, (kind == MOKU_ANSWER_CLOSE) ? value : NULL } };

    return moku_tree_change(t, false, NULL, props, 2);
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
