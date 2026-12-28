#include "score.h"
#include "rules.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char* moku_score_recorded(const moku_tree* t) {
    static char recorded[32];
    const moku_prop* result = moku_tree_prop(t->root, "RE");
    const char* text = (result != NULL) ? result->values->text : "";
    if (strcmp(text, "0") == 0 || strcmp(text, "Draw") == 0) {
        return "Draw";
    }
    if ((text[0] != 'B' && text[0] != 'W') || text[1] != '+' || !isdigit((unsigned char)text[2])) {
        return NULL;
    }
    snprintf(recorded, sizeof(recorded), "%c+%g", text[0], strtod(&text[2], NULL)); // without what some files add to it

    return recorded;
}

void moku_score_start(moku_score* s, const moku_tree* t) {
    bool final = moku_tree_passes(t) >= 2 || (moku_score_recorded(t) != NULL && t->cursor->first_child == NULL);
    *s = (moku_score){ .node = t->cursor, .version = t->version, .final = final };
}

// decides from katago's ownership which groups are dead and who gets which empty points
static void guess(moku_score* s, const moku_analysis* a) {
    const moku_board* b = &s->node->board;
    for (int p = 0; p < b->stride * b->stride; p++) {
        s->likely[p] = (a->owner[p] > 0.0f) ? MOKU_BLACK : MOKU_WHITE;
        s->nobody[p] = b->cells[p] == MOKU_EMPTY && fabsf(a->owner[p]) < 0.5f;
        if (b->cells[p] != MOKU_BLACK && b->cells[p] != MOKU_WHITE) {
            continue;
        }
        // the stones of a group live or die together
        int stones[MOKU_BOARD_CELLS];
        int n;
        moku_board_group(b, p, stones, &n);
        float owner = 0.0f;
        for (int i = 0; i < n; i++) owner += a->owner[stones[i]];
        s->dead[p] = ((b->cells[p] == MOKU_BLACK) ? -owner : owner) > 0.5f * (float)n;
    }
}

moku_board moku_score_live(const moku_score* s) {
    moku_board live = s->node->board;
    for (int p = 0; p < live.stride * live.stride; p++) {
        if (s->dead[p]) live.cells[p] = MOKU_EMPTY;
    }

    return live;
}

// finds whose each empty or dead point is: the only color around its area, or whoever katago gives it to in an estimate
static void find_owners(moku_score* s) {
    const moku_board* b = &s->node->board;
    moku_board live = moku_score_live(s);
    memset(s->owner, 0, sizeof(s->owner));
    bool seen[MOKU_BOARD_CELLS] = { false };
    for (int p = 0; p < b->stride * b->stride; p++) {
        if (seen[p] || live.cells[p] != MOKU_EMPTY) {
            continue;
        }
        int cells[MOKU_BOARD_CELLS];
        int n;
        moku_board_group(&live, p, cells, &n);
        bool around[4] = { false }; // indexed by what a cell holds
        for (int i = 0; i < n; i++) {
            const uint8_t* cell = &live.cells[cells[i]];
            around[cell[-1]] = around[cell[1]] = around[cell[-b->stride]] = around[cell[b->stride]] = true;
        }
        for (int i = 0; i < n; i++) {
            int q = cells[i];
            seen[q] = true;
            if (s->nobody[q]) continue;
            if (around[MOKU_BLACK] && around[MOKU_WHITE]) s->owner[q] = s->final ? MOKU_EMPTY : s->likely[q];
            else if (around[MOKU_BLACK]) s->owner[q] = MOKU_BLACK;
            else if (around[MOKU_WHITE]) s->owner[q] = MOKU_WHITE;
        }
    }
}

// handicap stones, counted as katago does: the black stones a game starts with, if there are at least two and no white ones
static int count_handicap(const moku_board* b) {
    int n[4] = { 0 };
    for (int p = 0; p < b->stride * b->stride; p++) n[b->cells[p]]++;
    return (n[MOKU_WHITE] == 0 && n[MOKU_BLACK] > 1) ? n[MOKU_BLACK] : 0;
}

void moku_score_update(moku_score* s, const moku_tree* t) {
    if (s->node == NULL || s->node != t->cursor || s->version != t->version) {
        s->node = NULL;
        return;
    }
    const moku_node* node = s->node; // until katago has looked at a pass, what it said before the pass will do
    while (node->analysis == NULL && node->color != MOKU_EMPTY && node->point == MOKU_NO_POINT) {
        node = node->parent;
    }
    if (node->analysis != NULL && !s->chosen) guess(s, node->analysis);
    find_owners(s);

    const moku_board* b = &s->node->board;
    memset(s->territory, 0, sizeof(s->territory));
    memset(s->stones, 0, sizeof(s->stones));
    memcpy(s->captures, b->captures, sizeof(s->captures));
    for (int p = 0; p < b->stride * b->stride; p++) {
        int color = b->cells[p];
        s->territory[s->owner[p]]++;
        if (color != MOKU_BLACK && color != MOKU_WHITE) continue;
        if (s->dead[p]) s->captures[moku_board_opponent(color)]++;
        else s->stones[color]++;
    }

    const moku_rule_set* rules = &moku_rules[moku_rules_find(t->root)];
    int handicap = count_handicap(&t->root->board);
    s->bonus = moku_rules_komi(t->root);
    if (rules->handicap > 0 && handicap > 0) s->bonus += handicap + 1 - rules->handicap;
    const int* others = rules->captures ? s->captures : s->stones;
    s->lead = s->territory[MOKU_BLACK] + others[MOKU_BLACK] - s->territory[MOKU_WHITE] - others[MOKU_WHITE] - s->bonus;
}

void moku_score_switch(moku_score* s, int p) {
    const moku_board* b = &s->node->board;
    moku_board area = moku_score_live(s);
    int cells[MOKU_BOARD_CELLS];
    int n;
    s->chosen = true;
    if (b->cells[p] != MOKU_EMPTY) {
        if (s->dead[p]) {
            // katago was wrong about this group, so what it said about the area around it doesn't hold either
            moku_board_group(&area, p, cells, &n);
            for (int i = 0; i < n; i++) s->likely[cells[i]] = MOKU_EMPTY;
        }
        moku_board_group(b, p, cells, &n);
        bool dead = !s->dead[p];
        for (int i = 0; i < n; i++) s->dead[cells[i]] = dead;
        return;
    }

    // points go together when they are connected and look the same
    for (int q = 0; q < b->stride * b->stride; q++) {
        if (area.cells[q] == MOKU_EMPTY) area.cells[q] = (uint8_t)(MOKU_BORDER + 1 + s->owner[q]);
    }
    moku_board_group(&area, p, cells, &n);
    bool nobody = !s->nobody[p];
    for (int i = 0; i < n; i++) s->nobody[cells[i]] = nobody;
}

const char* moku_score_result(const moku_score* s) {
    static char text[16];
    snprintf(text, sizeof(text), (s->lead == 0.0) ? "0" : "%c+%g", (s->lead > 0.0) ? 'B' : 'W', fabs(s->lead));
    return text;
}
