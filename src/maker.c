#define _XOPEN_SOURCE 700 // for open_memstream
#include "maker.h"
#include "puzzle.h"
#include "sgf.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// points a move can lose
#define MISTAKE 5.0f // from here on it makes a puzzle
#define RIGHT 1.0f   // up to here it counts as right
#define CLOSE 3.0f   // up to here it doesn't count as wrong

#define RIGHT_MAX 3 // with more right moves than this it isn't much of a puzzle

// a move to try in a puzzle
typedef struct branch {
    int point;
    float lost;
    bool played;                  // in the game
    const moku_node* after;       // the position after it when katago looked at that, or NULL
    const moku_suggestion* guess; // or else what it thought before
} branch;

bool moku_maker_takes(const moku_node* mistake) {
    return moku_analysis_lost(mistake) >= MISTAKE && mistake->point != MOKU_NO_POINT && mistake->parent->board.to_move == mistake->color
        && mistake->parent->analysis->n_moves > 0 && mistake->parent->analysis->moves[0].point != MOKU_NO_POINT;
}

// whether there is a puzzle about this position already, or one was taken out of its set
static bool is_known(const moku_board* board, const moku_books* b, const moku_study* s) {
    uint64_t key = moku_puzzle_key_of(board, board->to_move);
    bool known = moku_study_dropped(s, key);
    for (int i = 0; i < b->n; i++) {
        for (size_t k = 0; k < b->list[i].n; k++) known = known || b->list[i].keys[k] == key;
    }

    return known;
}

// adds node with its analysis to the tree
static bool copy(moku_tree* t, const moku_node* node, bool move) {
    moku_analysis* analysis = moku_arena_push(&t->arena, sizeof(*analysis));
    if (analysis == NULL || !moku_tree_append(t, move ? node->color : MOKU_EMPTY, move ? node->point : MOKU_NO_POINT, &node->board)) {
        return false;
    }
    *analysis = *node->analysis;
    t->cursor->analysis = analysis;

    return true;
}

// what to call the game, such as "Lee vs. Gu, 2027-01-02"
static void name_game(char* out, size_t size, const moku_tree* t) {
    char black[80], white[80], date[32];
    moku_sgf_info(black, sizeof(black), t, "PB");
    moku_sgf_info(white, sizeof(white), t, "PW");
    moku_sgf_info(date, sizeof(date), t, "DT");
    bool players = black[0] != '\0' && white[0] != '\0';
    snprintf(out, size, "%s%s%s%s%s", players ? black : "a game", players ? " vs. " : "", players ? white : "", (date[0] != '\0') ? ", " : "", date);
}

// whether point wasn't the best move for color in another puzzle of the game; notes that it is now
static bool is_new_answer(moku_maker* m, int color, int point) {
    int answer = (color == MOKU_BLACK) ? point : -point;
    for (int i = 0; i < m->n_answers; i++) {
        if (m->answers[i] == answer) return false;
    }
    m->answers[m->n_answers++] = answer;

    return true;
}

void moku_maker_start(moku_maker* m, moku_node* const* mistakes, int n, const moku_tree* t, const moku_books* b, const moku_study* s) {
    moku_maker_stop(m, "");
    m->n = 0;
    m->at = 0;
    m->known = 0;
    m->unclear = 0;
    m->repeated = 0;
    m->n_answers = 0;
    name_game(m->game, sizeof(m->game), t);
    m->running = moku_tree_init(&m->tree, t->root->board.n);
    if (m->running) m->tree.root->props = t->root->props; // the rules and komi

    for (int i = 0; m->running && i < n; i++) {
        const moku_node* before = mistakes[i]->parent;
        bool again = false; // whether another move in the same position is in the list
        for (int k = 0; k < i; k++) again = again || (mistakes[k]->parent == before && moku_maker_takes(mistakes[k]));
        if (again || !moku_maker_takes(mistakes[i])) continue;
        if (is_known(&before->board, b, s)) {
            m->known++;
            is_new_answer(m, before->board.to_move, before->analysis->moves[0].point);
            continue;
        }
        m->tree.cursor = m->tree.root;
        bool ok = copy(&m->tree, before, false);
        moku_source* source = &m->sources[m->n++];
        *source = (moku_source){ .before = m->tree.cursor, .last = before->point };
        for (const moku_node* node = mistakes[i]; node != NULL; node = node->parent) source->number += node->color != MOKU_EMPTY;
        if (!ok || !copy(&m->tree, mistakes[i], true)) moku_maker_stop(m, "There is no memory for that");
    }
}

// adds the moves that may be better, if it is still a mistake
static void add_moves(moku_tree* t, moku_source* source) {
    source->ready = true;
    const moku_node* played = source->before->first_child;
    const moku_analysis* a = source->before->analysis;
    for (int i = 0; moku_maker_takes(played) && i < a->n_moves; i++) {
        if (a->moves[i].lost >= CLOSE || a->moves[i].point == MOKU_NO_POINT || a->moves[i].point == played->point) continue;
        t->cursor = source->before;
        moku_tree_play(t, played->color, a->moves[i].point);
    }
}

moku_node* moku_maker_next(moku_maker* m) {
    for (; m->at < m->n; m->at++) {
        moku_source* source = &m->sources[m->at];
        moku_node* node = source->before;
        while (node != NULL && !moku_review_lacks(node, MOKU_REVIEW_CHECK)) {
            if (node == source->before->first_child && !source->ready) add_moves(&m->tree, source);
            node = moku_tree_walk(node, source->before);
        }
        if (node != NULL) {
            return node;
        }
    }

    return NULL;
}

// the points color is ahead by
static float gain(const moku_node* node, int color) {
    return (color == MOKU_BLACK) ? node->analysis->lead : -node->analysis->lead;
}

static int compare(const void* a, const void* b) {
    float x = ((const branch*)a)->lost;
    float y = ((const branch*)b)->lost;
    return (x > y) - (x < y);
}

// writes text so that it can go in a file
static void write_text(const char* text, FILE* file) {
    for (; *text != '\0'; text++) {
        if (*text == ']' || *text == '\\') fputc('\\', file);
        fputc(*text, file);
    }
}

static void write_point(const moku_board* b, int p, FILE* file) {
    fprintf(file, "[%c%c]", 'a' + p % b->stride - 1, 'a' + p / b->stride - 1);
}

static void write_stones(const moku_board* b, int color, FILE* file) {
    bool first = true;
    for (int p = 0; p < b->stride * b->stride; p++) {
        if (b->cells[p] != color) continue;
        if (first) fputs((color == MOKU_BLACK) ? "AB" : "AW", file);
        first = false;
        write_point(b, p, file);
    }
}

// writes a move with what to say about it, and then how the game is expected to go on
static void write_branch(const branch* move, const moku_node* before, bool best, FILE* file) {
    int color = before->board.to_move;
    fputs((color == MOKU_BLACK) ? "\n(;B" : "\n(;W", file);
    write_point(&before->board, move->point, file);
    if (move->lost <= RIGHT) fputs("TE[1]", file);
    else if (move->lost < CLOSE) fputs(MOKU_CLOSE "[1]", file);
    if (best) fputs("C[This is the best move.]", file);
    else if (move->lost <= RIGHT) fputs("C[This is about as good as the best move.]", file);
    else if (move->played) fprintf(file, "C[This was played in the game, and lost %.1f points.]", move->lost);
    else fprintf(file, "C[This loses %s%.1f points.]", (move->after != NULL) ? "" : "about ", move->lost);

    const moku_analysis* a = (move->after != NULL) ? move->after->analysis : NULL;
    const moku_suggestion* next = (a == NULL) ? move->guess : (a->n_moves > 0) ? &a->moves[0] : NULL;
    for (int i = (a == NULL); next != NULL && i < next->n_line && next->line[i] != MOKU_NO_POINT; i++) {
        color = moku_board_opponent(color);
        fputs((color == MOKU_BLACK) ? ";B" : ";W", file);
        write_point(&before->board, next->line[i], file);
    }
    fputc(')', file);
}

// writes the puzzle for the position before a mistake, or counts why not and returns false
static bool write_puzzle(moku_maker* m, const moku_source* source, FILE* file) {
    const moku_node* before = source->before;
    int color = before->board.to_move;
    const moku_node* played = before->first_child;
    branch moves[2 * MOKU_SUGGESTIONS_MAX + 1];
    int n = 0;
    float best = -1e9f;
    for (const moku_node* node = played; node != NULL; node = node->next_sibling) {
        if (node->analysis == NULL) continue;
        moves[n++] = (branch){ .point = node->point, .played = node == played, .after = node };
        best = fmaxf(best, gain(node, color));
    }
    int right = 0;
    bool lost = false; // whether the game's move is still a mistake
    for (int i = 0; i < n; i++) {
        moves[i].lost = best - gain(moves[i].after, color);
        right += moves[i].lost <= RIGHT;
        lost = lost || (moves[i].played && moves[i].lost >= MISTAKE);
    }
    if (!lost || right > RIGHT_MAX) {
        m->unclear++;
        return false;
    }
    for (int i = 0; i < before->analysis->n_moves; i++) {
        const moku_suggestion* move = &before->analysis->moves[i];
        if (move->lost >= CLOSE && move->point != MOKU_NO_POINT && move->point != played->point) {
            moves[n++] = (branch){ .point = move->point, .lost = move->lost, .guess = move };
        }
    }
    qsort(moves, (size_t)n, sizeof(moves[0]), compare);
    if (!is_new_answer(m, color, moves[0].point)) {
        m->repeated++;
        return false;
    }

    fprintf(file, "(;GM[1]FF[4]CA[UTF-8]SZ[%d]", before->board.n);
    write_stones(&before->board, MOKU_BLACK, file);
    write_stones(&before->board, MOKU_WHITE, file);
    fputs((color == MOKU_BLACK) ? "PL[B]" : "PL[W]", file);
    if (source->last != MOKU_NO_POINT) {
        fputs("CR", file);
        write_point(&before->board, source->last, file);
    }
    fprintf(file, "C[%s to play. This is move %d of ", (color == MOKU_BLACK) ? "Black" : "White", source->number);
    write_text(m->game, file);
    fputs(".]", file);
    for (int i = 0; i < n; i++) write_branch(&moves[i], before, i == 0, file);
    fputs(")\n", file);

    return true;
}

bool moku_maker_finish(moku_maker* m, moku_books* b) {
    char* text = NULL;
    size_t size = 0;
    FILE* file = open_memstream(&text, &size);
    int added = 0;
    for (int i = 0; file != NULL && i < m->n; i++) {
        added += write_puzzle(m, &m->sources[i], file);
    }
    bool ok = file != NULL && !ferror(file);
    if (file != NULL) ok = fclose(file) == 0 && ok;
    ok = ok && (added == 0 || moku_books_append(b, MOKU_MISTAKES, text));
    free(text);
    moku_maker_stop(m, "Can't save the puzzles");
    if (!ok) {
        return false;
    }

    // such as "Added 4, skipped 2 unclear, 1 repeated"
    const int counts[] = { m->unclear, m->repeated, m->known };
    static const char* const names[] = { "unclear", "repeated", "you have" };
    int length = snprintf(m->message, sizeof(m->message), "Added %d to %s", added, MOKU_MISTAKES);
    bool first = true;
    for (int i = 0; i < 3; i++) {
        if (counts[i] == 0) continue;
        length += snprintf(m->message + length, sizeof(m->message) - (size_t)length, "%s%d %s", first ? ", skipped " : ", ", counts[i], names[i]);
        first = false;
    }

    return added > 0;
}

void moku_maker_stop(moku_maker* m, const char* message) {
    moku_tree_free(&m->tree);
    m->running = false;
    snprintf(m->message, sizeof(m->message), "%s", message);
}
