#include "saved.h"
#include "rules.h"

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

// the first value is the version, the check, visits, enough, done, lead, and win rate; the second has a character for
// the owner of each point, row by row; and each one after that is a move with its visits, win rate, lead, and line
#define VERSION "1 "
#define OWNER_STEPS 30 // from nobody's to certain

static const char owners[] = "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXY"; // 2 * OWNER_STEPS + 1

// a number that changes with anything katago was told about the position
static unsigned long long check(const moku_node* node, const moku_node* root) {
    const moku_board* b = &node->board;
    int facts[] = { b->n, b->to_move, b->ko_point, b->captures[MOKU_BLACK], b->captures[MOKU_WHITE], moku_rules_find(root),
        (int)lround(2.0 * moku_rules_komi(root)) };
    uint64_t sum = b->hash;
    for (size_t i = 0; i < sizeof(facts) / sizeof(facts[0]); i++) sum = (sum ^ (uint64_t)facts[i]) * 0x100000001b3; // fnv

    return sum;
}

// writes two letters, or -- for a pass
static void write_point(const moku_board* b, int p, FILE* file) {
    fputc((p == MOKU_NO_POINT) ? '-' : 'a' + p % b->stride - 1, file);
    fputc((p == MOKU_NO_POINT) ? '-' : 'a' + p / b->stride - 1, file);
}

void moku_saved_write(const moku_node* node, const moku_node* root, FILE* file) {
    const moku_analysis* a = node->analysis;
    const moku_board* b = &node->board;
    // 9 digits bring back the same float
    fprintf(file, MOKU_SAVED "[" VERSION "%llx %d %d %d %.9g %.9g][", check(node, root), a->visits, a->enough, a->done, a->lead, a->winrate);
    for (int i = 0; i < b->n * b->n; i++) {
        fputc(owners[lroundf(a->owner[moku_board_point(b, i % b->n, i / b->n)] * OWNER_STEPS) + OWNER_STEPS], file);
    }
    for (int i = 0; i < a->n_moves; i++) {
        const moku_suggestion* move = &a->moves[i];
        fputs("][", file);
        write_point(b, move->point, file);
        fprintf(file, " %d %.9g %.9g ", move->visits, move->winrate, move->lead);
        for (int k = 0; k < move->n_line; k++) write_point(b, move->line[k], file);
    }
    fputs("]\n", file);
}

// these read at *text and move it past what they read, or return false

static bool read_number(const char** text, double low, double high, double* out) {
    char* end;
    *out = strtod(*text, &end);
    bool ok = end != *text && *out >= low && *out <= high;
    *text = end;

    return ok;
}

static bool read_point(const char** text, const moku_board* b, int* p) {
    const char* at = *text;
    if (at[0] == '-' && at[1] == '-') {
        *p = MOKU_NO_POINT;
    }
    else if (at[0] < 'a' || at[0] >= 'a' + b->n || at[1] < 'a' || at[1] >= 'a' + b->n) {
        return false;
    }
    else {
        *p = moku_board_point(b, at[0] - 'a', at[1] - 'a');
    }
    *text += 2;

    return true;
}

static bool read_move(moku_suggestion* move, const moku_board* b, const char* text) {
    double visits, winrate, lead;
    if (!read_point(&text, b, &move->point) || !read_number(&text, 0.0, 1e9, &visits) || !read_number(&text, 0.0, 1.0, &winrate)
        || !read_number(&text, -1000.0, 1000.0, &lead)) {
        return false;
    }
    move->visits = (int)visits;
    move->winrate = (float)winrate;
    move->lead = (float)lead;
    if (*text == ' ') text++;
    while (*text != '\0') {
        if (move->n_line == MOKU_LINE_MAX || !read_point(&text, b, &move->line[move->n_line])) {
            return false;
        }
        move->n_line++;
    }

    return true;
}

// reads all values into out; false when they are damaged or about another position
static bool read_values(moku_analysis* out, const moku_node* node, const moku_node* root, const moku_value* value) {
    *out = (moku_analysis){ 0 };
    const moku_board* b = &node->board;
    char* end;
    bool same = strtoull(value->text + strlen(VERSION), &end, 16) == check(node, root);
    const char* text = end;
    double visits, enough, done, lead, winrate;
    if (!same || !read_number(&text, 0.0, 1e9, &visits) || !read_number(&text, 0.0, 1e9, &enough) || !read_number(&text, 0.0, 1.0, &done)
        || !read_number(&text, -1000.0, 1000.0, &lead) || !read_number(&text, 0.0, 1.0, &winrate)) {
        return false;
    }
    out->visits = (int)visits;
    out->enough = (int)enough;
    out->done = done == 1.0;
    out->lead = (float)lead;
    out->winrate = (float)winrate;

    value = value->next;
    if (value == NULL || strlen(value->text) != (size_t)(b->n * b->n)) {
        return false;
    }
    for (int i = 0; i < b->n * b->n; i++) {
        const char* owner = strchr(owners, value->text[i]);
        if (owner == NULL) {
            return false;
        }
        out->owner[moku_board_point(b, i % b->n, i / b->n)] = (float)(owner - owners - OWNER_STEPS) / OWNER_STEPS;
    }

    for (value = value->next; value != NULL; value = value->next) {
        moku_suggestion* move = &out->moves[out->n_moves];
        if (out->n_moves == MOKU_SUGGESTIONS_MAX || !read_move(move, b, value->text)) {
            return false;
        }
        float lost = out->moves[0].lead - move->lead;
        move->lost = fmaxf((b->to_move == MOKU_BLACK) ? lost : -lost, 0.0f);
        out->n_moves++;
    }

    return true;
}

void moku_saved_read(moku_tree* t, moku_node* node) {
    moku_prop** link = &node->props;
    while (*link != NULL && strcmp((*link)->id, MOKU_SAVED) != 0) link = &(*link)->next;
    if (*link == NULL || strncmp((*link)->values->text, VERSION, strlen(VERSION)) != 0) {
        return;
    }
    moku_analysis read;
    if (read_values(&read, node, t->root, (*link)->values)) {
        node->analysis = moku_arena_push(&t->arena, sizeof(read));
        if (node->analysis == NULL) {
            return; // it stays in the file
        }
        *node->analysis = read;
    }
    *link = (*link)->next;
}
