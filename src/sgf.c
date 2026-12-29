#include "sgf.h"
#include "io.h"
#include "saved.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#define FILE_LIMIT (1L << 30)
#define MAX_DEPTH 1000 // nested variations allowed, so a broken file can't overflow the stack

// reading

// where the reader is in the text
typedef struct reader {
    const char* p;     // next character
    int line;          // line of p, counted from 1
    const char* error; // what went wrong, or NULL
    moku_tree* tree;
    bool started;      // whether the root has been read
} reader;

static bool fail(reader* r, const char* message) {
    r->error = message;
    return false;
}

// steps over one character and keeps the line number right
static void advance(reader* r) {
    if (*r->p == '\n') {
        r->line++;
    }
    r->p++;
}

static void skip_space(reader* r) {
    while (isspace((unsigned char)*r->p)) {
        advance(r);
    }
}

// a copy in the arena of the length characters at start
static char* copy_text(reader* r, const char* start, size_t length) {
    char* text = moku_arena_push(&r->tree->arena, length + 1); // the arena zeroed the last byte
    if (text == NULL) {
        fail(r, "out of memory");
        return NULL;
    }
    memcpy(text, start, length);

    return text;
}

// value = "[" text "]"
static moku_value* read_value(reader* r) {
    int line = r->line;
    advance(r);
    const char* start = r->p;
    while (*r->p != ']') {
        if (*r->p == '\\') {
            advance(r); // the next character is part of the text, even a ]
        }
        if (*r->p == '\0') {
            r->line = line;
            fail(r, "a value has no closing ]");
            return NULL;
        }
        advance(r);
    }

    moku_value* value = moku_arena_push(&r->tree->arena, sizeof(*value));
    if (value == NULL) {
        fail(r, "out of memory");
        return NULL;
    }
    value->text = copy_text(r, start, (size_t)(r->p - start));
    advance(r);

    return (value->text == NULL) ? NULL : value;
}

// property = identifier value { value }
static moku_prop* read_prop(reader* r) {
    const char* start = r->p;
    while (isupper((unsigned char)*r->p)) {
        advance(r);
    }

    moku_prop* prop = moku_arena_push(&r->tree->arena, sizeof(*prop));
    if (prop == NULL) {
        fail(r, "out of memory");
        return NULL;
    }
    prop->id = copy_text(r, start, (size_t)(r->p - start));
    if (prop->id == NULL) {
        return NULL;
    }

    moku_value** link = &prop->values;
    skip_space(r);
    while (*r->p == '[') {
        *link = read_value(r);
        if (*link == NULL) {
            return NULL;
        }
        link = &(*link)->next;
        skip_space(r);
    }
    if (prop->values == NULL) {
        fail(r, "a property has no value");
        return NULL;
    }

    return prop;
}

// puts color on every point in prop, which can be single points (dd) or rectangles (aa:cc)
static bool place(reader* r, moku_board* b, const moku_prop* prop, int color) {
    for (const moku_value* value = prop->values; value != NULL; value = value->next) {
        const char* text = value->text;
        size_t length = strlen(text);
        bool rectangle = length == 5 && text[2] == ':';
        const char* last = rectangle ? text + 3 : text;
        if ((length != 2 && !rectangle) || moku_sgf_point(b, text) == MOKU_NO_POINT || moku_sgf_point(b, last) == MOKU_NO_POINT
            || last[0] < text[0] || last[1] < text[1]) {
            return fail(r, "a setup point is not valid");
        }
        for (int row = text[1] - 'a'; row <= last[1] - 'a'; row++) {
            for (int col = text[0] - 'a'; col <= last[0] - 'a'; col++) {
                moku_board_set(b, moku_board_point(b, col, row), color);
            }
        }
    }

    return true;
}

// applies the setup properties of node to its board
static bool apply_setup(reader* r, moku_node* node) {
    for (const moku_prop* prop = node->props; prop != NULL; prop = prop->next) {
        bool ok = true;
        if (strcmp(prop->id, "AB") == 0) ok = place(r, &node->board, prop, MOKU_BLACK);
        if (strcmp(prop->id, "AW") == 0) ok = place(r, &node->board, prop, MOKU_WHITE);
        if (strcmp(prop->id, "AE") == 0) ok = place(r, &node->board, prop, MOKU_EMPTY);
        if (!ok) {
            return false;
        }
        if (strcmp(prop->id, "PL") == 0) {
            node->board.to_move = (toupper((unsigned char)prop->values->text[0]) == 'W') ? MOKU_WHITE : MOKU_BLACK;
        }
    }

    return true;
}

// starts the root's board at the size the file gives
static bool set_up_root(reader* r, moku_node* root) {
    const moku_prop* game = moku_tree_prop(root, "GM");
    if (game != NULL && strcmp(game->values->text, "1") != 0) {
        return fail(r, "not a go game");
    }

    int n = 19;
    const moku_prop* size = moku_tree_prop(root, "SZ");
    if (size != NULL) {
        char* end;
        long value = strtol(size->values->text, &end, 10);
        bool square = *end != ':' || strtol(end + 1, &end, 10) == value; // 19:19 is the same as 19
        if (!square || *end != '\0' || value < 2 || value > MOKU_BOARD_MAX) {
            return fail(r, "the board size is not supported");
        }
        n = (int)value;
    }
    moku_board_init(&root->board, n);

    const moku_prop* handicap = moku_tree_prop(root, "HA");
    if (handicap != NULL && strtol(handicap->values->text, NULL, 10) >= 2) {
        root->board.to_move = MOKU_WHITE;
    }

    return true;
}

// plays the move text, or passes, and records it on the cursor
static bool apply_move(reader* r, int color, const char* text) {
    moku_node* node = r->tree->cursor;
    node->color = color;
    if (text[0] == '\0' || strcmp(text, "tt") == 0) { // tt is the old way to write a pass
        node->board.to_move = color;
        moku_board_pass(&node->board);
        return true;
    }

    int p = (strlen(text) == 2) ? moku_sgf_point(&node->board, text) : MOKU_NO_POINT;
    if (p == MOKU_NO_POINT) {
        return fail(r, "a move is not on the board");
    }
    moku_board_set(&node->board, p, MOKU_EMPTY); // sgf plays moves even on a stone or a ko
    if (!moku_board_play(&node->board, color, p)) {
        return fail(r, "a move is suicide");
    }
    node->point = p;

    return true;
}

// node = ";" { property }
static bool read_node(reader* r) {
    int line = r->line;
    if (*r->p == ';') {
        advance(r);
    }
    moku_tree* t = r->tree;
    bool is_root = !r->started;
    r->started = true;
    if (!is_root && !moku_tree_append(t, MOKU_EMPTY, MOKU_NO_POINT, &t->cursor->board)) {
        return fail(r, "out of memory");
    }

    moku_node* node = t->cursor;
    const moku_prop* move = NULL;
    moku_prop* same;
    moku_prop** link = &node->props;
    skip_space(r);
    while (isupper((unsigned char)*r->p)) {
        moku_prop* prop = read_prop(r);
        if (prop == NULL) {
            return false;
        }
        if (strcmp(prop->id, "B") == 0 || strcmp(prop->id, "W") == 0) {
            if (move != NULL || prop->values->next != NULL) {
                r->line = line;
                return fail(r, "a node has two moves");
            }
            move = prop;
        }
        else if ((same = moku_tree_prop(node, prop->id)) != NULL) {
            // some files repeat a property instead of giving it more values
            moku_value* last = same->values;
            while (last->next != NULL) {
                last = last->next;
            }
            last->next = prop->values;
        }
        else {
            *link = prop;
            link = &prop->next;
        }
        skip_space(r);
    }

    int end_line = r->line;
    r->line = line; // errors below are about this node
    if (is_root && !set_up_root(r, node)) {
        return false;
    }
    if (!apply_setup(r, node)) {
        return false;
    }
    if (move != NULL) {
        // a move in the root or after stones that were set up gets its own node
        bool shared = is_root || node->board.hash != node->parent->board.hash;
        if (shared && !moku_tree_append(t, MOKU_EMPTY, MOKU_NO_POINT, &node->board)) {
            return fail(r, "out of memory");
        }
        if (!apply_move(r, (move->id[0] == 'B') ? MOKU_BLACK : MOKU_WHITE, move->values->text)) {
            return false;
        }
    }
    r->line = end_line;
    moku_saved_read(t, node);

    return true;
}

// tree = "(" node { node } { tree } ")"
static bool read_tree(reader* r, int depth) {
    if (depth > MAX_DEPTH) {
        return fail(r, "variations are nested too deeply");
    }
    advance(r);
    skip_space(r);
    if (*r->p != ';' && !isupper((unsigned char)*r->p)) { // some servers leave out the first ;
        return fail(r, "expected ; after (");
    }
    do {
        if (!read_node(r)) {
            return false;
        }
        skip_space(r);
    } while (*r->p == ';');

    moku_node* branch = r->tree->cursor;
    while (*r->p == '(') {
        if (!read_tree(r, depth + 1)) {
            return false;
        }
        r->tree->cursor = branch;
        skip_space(r);
    }
    if (*r->p != ')') {
        return fail(r, "expected ; or ( or )");
    }
    advance(r);

    return true;
}

bool moku_sgf_parse(moku_tree* t, const char* text, moku_sgf_error* error) {
    reader r = { .p = text, .line = 1, .tree = t };
    if (!moku_tree_init(t, MOKU_BOARD_MAX)) {
        *error = (moku_sgf_error){ 0, "out of memory" };
        return false;
    }

    while (*r.p != '\0' && *r.p != '(') {
        advance(&r);
    }
    if (*r.p == '\0') {
        fail(&r, "no game found");
    }
    else if (read_tree(&r, 1)) {
        moku_tree_start(t);
        t->changed = false;
        while (*r.p != '\0' && *r.p != '(') {
            advance(&r);
        }
        *error = (moku_sgf_error){ r.line, (*r.p == '(') ? "only the first game was opened" : NULL };

        return true;
    }

    *error = (moku_sgf_error){ r.line, r.error };
    moku_tree_free(t);

    return false;
}

bool moku_sgf_load(moku_tree* t, const char* path, moku_sgf_error* error) {
    char* text = moku_io_read(path, FILE_LIMIT);
    if (text == NULL) {
        *t = (moku_tree){ 0 };
        *error = (moku_sgf_error){ 0, "the file could not be read" };
        return false;
    }
    bool ok = moku_sgf_parse(t, text, error);
    free(text);

    return ok;
}

size_t moku_sgf_games(const char* text, size_t* starts, size_t max) {
    size_t n = 0;
    int depth = 0;
    for (const char* p = text; *p != '\0'; p++) {
        if (*p == '(') {
            if (depth == 0) {
                if (n < max) starts[n] = (size_t)(p - text);
                n++;
            }
            depth++;
        }
        else if (*p == ')' && depth > 0) {
            depth--;
        }
        else if (*p == '[' && depth > 0) {
            while (p[1] != '\0' && p[1] != ']') p += (p[1] == '\\' && p[2] != '\0') ? 2 : 1;
        }
    }

    return n;
}

// writing

static void write_node(const moku_node* node, const moku_node* root, FILE* file) {
    fputc(';', file);
    if (node->parent == NULL) {
        if (moku_tree_prop(node, "GM") == NULL) fputs("GM[1]", file);
        if (moku_tree_prop(node, "FF") == NULL) fputs("FF[4]", file);
        if (moku_tree_prop(node, "SZ") == NULL) fprintf(file, "SZ[%d]", node->board.n);
    }
    if (node->color != MOKU_EMPTY) {
        fputs((node->color == MOKU_BLACK) ? "B[" : "W[", file);
        if (node->point != MOKU_NO_POINT) {
            fputc('a' + node->point % node->board.stride - 1, file);
            fputc('a' + node->point / node->board.stride - 1, file);
        }
        fputc(']', file);
    }
    for (const moku_prop* prop = node->props; prop != NULL; prop = prop->next) {
        if (node->analysis != NULL && strcmp(prop->id, MOKU_SAVED) == 0) {
            continue; // it is written again below
        }
        fputs(prop->id, file);
        for (const moku_value* value = prop->values; value != NULL; value = value->next) {
            fprintf(file, "[%s]", value->text);
        }
    }
    if (node->analysis != NULL) moku_saved_write(node, root, file);
}

// writes node and everything after it as one "(...)"
static void write_tree(const moku_node* node, const moku_node* root, FILE* file) {
    fputc('(', file);
    write_node(node, root, file);
    while (node->first_child != NULL && node->first_child->next_sibling == NULL) {
        node = node->first_child;
        write_node(node, root, file);
    }
    for (const moku_node* child = node->first_child; child != NULL; child = child->next_sibling) {
        fputc('\n', file);
        write_tree(child, root, file);
    }
    fputc(')', file);
}

void moku_sgf_write(const moku_tree* t, FILE* file) {
    write_tree(t->root, t->root, file);
    fputc('\n', file);
}

// moku_sgf_write in the shape moku_io_replace takes
static void write_game(const void* t, FILE* file) {
    moku_sgf_write(t, file);
}

bool moku_sgf_save(const moku_tree* t, const char* path) {
    return moku_io_replace(path, write_game, t);
}

size_t moku_sgf_text(char* out, size_t size, const char* value) {
    size_t length = 0;
    const char* p = value;
    while (*p != '\0') {
        bool escaped = *p == '\\' && p[1] != '\0';
        if (escaped) {
            p++;
        }
        char c = *p++;
        if (c == '\n' || c == '\r') {
            if ((*p == '\n' || *p == '\r') && *p != c) {
                p++; // some files use two characters for a line break
            }
            if (escaped) {
                continue; // only there to keep the lines of the file short
            }
            c = '\n';
        }
        else if (isspace((unsigned char)c)) {
            c = ' ';
        }
        if (length + 1 < size) {
            out[length] = c;
        }
        length++;
    }
    if (size > 0) {
        out[(length < size) ? length : size - 1] = '\0';
    }

    return length;
}

bool moku_sgf_set_text(moku_tree* t, moku_node* node, const char* id, const char* text) {
    moku_prop** link = &node->props;
    while (*link != NULL && strcmp((*link)->id, id) != 0) {
        link = &(*link)->next;
    }
    if (text[0] == '\0') {
        if (*link != NULL) {
            *link = (*link)->next;
            t->changed = true;
        }
        return true;
    }

    // the old value stays in the arena until the game is closed
    char* escaped = moku_arena_push(&t->arena, 2 * strlen(text) + 1);
    moku_value* value = moku_arena_push(&t->arena, sizeof(*value));
    moku_prop* prop = (*link != NULL) ? *link : moku_arena_push(&t->arena, sizeof(*prop));
    if (escaped == NULL || value == NULL || prop == NULL) {
        return false;
    }
    value->text = escaped;
    for (const char* p = text; *p != '\0'; p++) {
        if (*p == ']' || *p == '\\') *escaped++ = '\\';
        *escaped++ = *p;
    }
    prop->id = id;
    prop->values = value;
    *link = prop;
    t->changed = true;

    return true;
}

int moku_sgf_point(const moku_board* b, const char* text) {
    int col = text[0] - 'a';
    int row = (text[0] != '\0') ? text[1] - 'a' : -1;
    if (col < 0 || col >= b->n || row < 0 || row >= b->n) {
        return MOKU_NO_POINT;
    }

    return moku_board_point(b, col, row);
}

size_t moku_sgf_info(char* out, size_t size, const moku_tree* t, const char* id) {
    const moku_prop* prop = moku_tree_prop(t->root, id);
    size_t length = moku_sgf_text(out, size, (prop != NULL) ? prop->values->text : "");
    for (char* c = out; *c != '\0'; c++) {
        if (*c == '\n') *c = ' ';
    }

    return length;
}
