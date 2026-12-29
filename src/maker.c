#define _XOPEN_SOURCE 700 // for open_memstream
#include "maker.h"
#include "puzzle.h"
#include "sgf.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// points a move can lose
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

bool moku_maker_takes(const moku_node* mistake, float least) {
    return moku_analysis_lost(mistake) >= least && mistake->point != MOKU_NO_POINT && mistake->parent->board.to_move == mistake->color
        && mistake->parent->analysis->n_moves > 0 && mistake->parent->analysis->moves[0].point != MOKU_NO_POINT;
}

static uint64_t key(const moku_node* mistake) {
    return moku_puzzle_key_of(&mistake->parent->board, mistake->color);
}

bool moku_maker_has(const moku_node* mistake, const moku_books* b) {
    return moku_books_has(b, key(mistake));
}

// whether an earlier one in the list is about the same position
static bool is_double(moku_node* const* mistakes, int i) {
    for (int k = 0; k < i; k++) {
        if (mistakes[k]->parent == mistakes[i]->parent) return true;
    }

    return false;
}

int moku_maker_room(const moku_review* r, const moku_review_options* o, const moku_books* b) {
    moku_node* mistakes[MOKU_MISTAKES_MAX];
    int n = moku_review_mistakes(r, &(moku_review_options){ .mistakes = MOKU_MISTAKES_MAX, .taken = true }, MOKU_EMPTY, mistakes);
    int room = o->most;
    for (int i = 0; i < n; i++) room -= !is_double(mistakes, i) && moku_maker_has(mistakes[i], b);

    return (room > 0) ? room : 0;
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

// gets ready for the mistakes in t
static void begin(moku_maker* m, const moku_tree* t) {
    moku_maker_stop(m, "");
    *m = (moku_maker){ 0 };
    name_game(m->game, sizeof(m->game), t);
    m->file = open_memstream(&m->text, &m->size);
    m->running = moku_tree_init(&m->tree, t->root->board.n) && m->file != NULL;
    if (m->running) m->tree.root->props = t->root->props; // the rules and komi
    else moku_maker_stop(m, "There is no memory for that");
}

static void add_source(moku_maker* m, const moku_node* mistake) {
    if (!m->running) {
        return;
    }
    m->tree.cursor = m->tree.root;
    bool ok = copy(&m->tree, mistake->parent, false);
    moku_source* source = &m->sources[m->n++];
    *source = (moku_source){ .before = m->tree.cursor, .last = mistake->parent->point };
    for (const moku_node* node = mistake; node != NULL; node = node->parent) source->number += node->color != MOKU_EMPTY;
    if (!ok || !copy(&m->tree, mistake, true)) moku_maker_stop(m, "There is no memory for that");
}

void moku_maker_start(moku_maker* m, moku_node* const* mistakes, int n, float least, int room, const moku_tree* t, const moku_books* b, const moku_study* s) {
    begin(m, t);
    m->least = least;
    m->room = room;
    for (int i = 0; i < n; i++) {
        if (!moku_maker_takes(mistakes[i], least) || is_double(mistakes, i)) continue;
        if (!moku_maker_has(mistakes[i], b) && !moku_study_dropped(s, key(mistakes[i]))) {
            add_source(m, mistakes[i]);
            continue;
        }
        m->known++;
        is_new_answer(m, mistakes[i]->color, mistakes[i]->parent->analysis->moves[0].point);
    }
}

void moku_maker_start_one(moku_maker* m, moku_node* mistake, const moku_tree* t) {
    begin(m, t);
    m->least = RIGHT;
    m->room = 1;
    m->one = true;
    if (moku_maker_takes(mistake, m->least)) add_source(m, mistake);
}

// adds the moves that may be better, if it is still a mistake
static void add_moves(moku_tree* t, moku_source* source, float least) {
    source->ready = true;
    const moku_node* played = source->before->first_child;
    const moku_analysis* a = source->before->analysis;
    for (int i = 0; moku_maker_takes(played, least) && i < a->n_moves; i++) {
        if (a->moves[i].lost >= CLOSE || a->moves[i].point == MOKU_NO_POINT || a->moves[i].point == played->point) continue;
        t->cursor = source->before;
        moku_tree_play(t, played->color, a->moves[i].point);
    }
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
    else if (move->lost < CLOSE && !move->played) fputs(MOKU_CLOSE "[1]", file); // the puzzle is about the mistake, so that is wrong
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

// writes the puzzle for the position before a mistake, or counts why not
static void write_puzzle(moku_maker* m, const moku_source* source) {
    FILE* file = m->file;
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
        lost = lost || (moves[i].played && moves[i].lost > RIGHT && moves[i].lost >= m->least);
    }
    if (!lost || (right > RIGHT_MAX && !m->one)) {
        m->unclear++;
        return;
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
        return;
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
    m->added++;
}

moku_node* moku_maker_next(moku_maker* m) {
    for (; m->at < m->n && m->added < m->room; m->at++) {
        moku_source* source = &m->sources[m->at];
        moku_node* node = source->before;
        while (node != NULL && !moku_review_lacks(node, MOKU_REVIEW_CHECK)) {
            if (node == source->before->first_child && !source->ready) add_moves(&m->tree, source, m->least);
            node = moku_tree_walk(node, source->before);
        }
        if (node != NULL) {
            return node;
        }
        write_puzzle(m, source);
    }

    return NULL;
}

bool moku_maker_finish(moku_maker* m, moku_books* b) {
    bool ok = fflush(m->file) == 0 && !ferror(m->file) && (m->added == 0 || moku_books_append(b, MOKU_MISTAKES, m->text));
    m->over = m->n - m->at;
    moku_maker_stop(m, "Can't save the puzzles");
    if (!ok) {
        return false;
    }
    if (m->one) {
        snprintf(m->message, sizeof(m->message), (m->added > 0) ? "Added it to " MOKU_MISTAKES : "Not added, as it was about as good as the best move");
        return m->added > 0;
    }

    // such as "Added 4, skipped 2 unclear, 1 repeated"
    const int counts[] = { m->unclear, m->repeated, m->known, m->over };
    static const char* const names[] = { "unclear", "repeated", "you have", "over the limit" };
    int length = snprintf(m->message, sizeof(m->message), "Added %d", m->added);
    bool first = true;
    for (int i = 0; i < 4; i++) {
        if (counts[i] == 0) continue;
        length += snprintf(m->message + length, sizeof(m->message) - (size_t)length, "%s%d %s", first ? ", skipped " : ", ", counts[i], names[i]);
        first = false;
    }

    return m->added > 0;
}

void moku_maker_stop(moku_maker* m, const char* message) {
    if (m->file != NULL) fclose(m->file);
    free(m->text);
    moku_tree_free(&m->tree);
    m->file = NULL;
    m->text = NULL;
    m->n = 0;
    m->at = 0;
    m->running = false;
    snprintf(m->message, sizeof(m->message), "%s", message);
}
