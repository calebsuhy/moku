#include "analysis.h"
#include "grid.h"
#include "../third_party/cJSON.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DELAY 0.1           // seconds a position is on screen before katago is asked, so holding an arrow asks once
#define MOVE_LENGTH 13      // characters write_move writes
#define QUESTION_LENGTH 512 // enough for a question without its stones and moves

// writes a move such as ["B","Q16"] and a comma, padded so every move is as long; returns where it ends
static char* write_move(char* out, const moku_board* b, int color, int p) {
    char point[24] = "\"pass\"";
    if (p != MOKU_NO_POINT) {
        snprintf(point, sizeof(point), "\"%c%d\"", moku_grid_col_letter(p % b->stride - 1), b->n + 1 - p / b->stride);
    }
    char move[48];
    snprintf(move, sizeof(move), "[\"%c\",%-6s],", (color == MOKU_BLACK) ? 'B' : 'W', point);
    memcpy(out, move, MOVE_LENGTH);

    return out + MOVE_LENGTH;
}

const char* moku_analysis_rules(const moku_node* root) {
    static const char* const names[][2] = {
        { "ch", "chinese" }, { "cn", "chinese" }, { "goe", "chinese" }, { "ing", "chinese" }, { "ko", "korean" },
        { "aga", "aga" }, { "new", "new-zealand" }, { "nz", "new-zealand" }, { "tromp", "tromp-taylor" }
    };
    const moku_prop* prop = moku_tree_prop(root, "RU");
    for (size_t i = 0; prop != NULL && i < sizeof(names) / sizeof(names[0]); i++) {
        const char* start = names[i][0];
        const char* text = prop->values->text;
        while (*start != '\0' && tolower((unsigned char)*text) == *start) {
            start++;
            text++;
        }
        if (*start == '\0') {
            return names[i][1];
        }
    }

    return "japanese";
}

double moku_analysis_komi(const moku_node* root) {
    const moku_prop* prop = moku_tree_prop(root, "KM");
    char* end = NULL;
    double komi = (prop != NULL) ? strtod(prop->values->text, &end) : 0.0;
    if (prop == NULL || end == prop->values->text) {
        return 6.5;
    }
    if (fabs(komi) >= 100.0) {
        komi /= 100.0; // some servers write 6.5 as 650
    }
    if (!(fabs(komi) <= 150.0)) {
        return 6.5; // written this way round, it catches nan too
    }
    if (fabs(fmod(komi, 0.5)) == 0.25) {
        komi *= 2.0; // 3.75 is how some chinese files write 7.5
    }

    return round(komi * 2.0) / 2.0;
}

char* moku_analysis_question(const moku_node* node, int id, int visits) {
    // go back to the last position that was set up instead of played, counting the moves since
    const moku_node* base = node;
    size_t n_moves = 0;
    while (base->parent != NULL) {
        const moku_board* before = &base->parent->board;
        if (base->color != MOKU_EMPTY) {
            n_moves++;
        }
        else if (base->board.hash != before->hash || base->board.to_move != before->to_move) {
            break;
        }
        base = base->parent;
    }
    const moku_node* root = base;
    while (root->parent != NULL) {
        root = root->parent;
    }

    const moku_board* b = &base->board;
    const char* rules = moku_analysis_rules(root);
    double komi = moku_analysis_komi(root);
    if (strcmp(rules, "japanese") == 0 || strcmp(rules, "korean") == 0) {
        komi += b->captures[MOKU_WHITE] - b->captures[MOKU_BLACK]; // earlier captures count here, and are not in the stones
    }
    size_t size = QUESTION_LENGTH + MOVE_LENGTH * ((size_t)(b->n * b->n) + n_moves);
    char* text = malloc(size);
    if (text == NULL) {
        return NULL;
    }
    char* out = text;
    char* end = text + size;
    out += snprintf(out, (size_t)(end - out), "{\"id\":\"%d\",\"rules\":\"%s\",\"komi\":%.1f,\"boardXSize\":%d,\"boardYSize\":%d,", id,
        rules, komi, b->n, b->n);
    out += snprintf(out, (size_t)(end - out), "\"maxVisits\":%d,\"reportDuringSearchEvery\":0.1,\"includeOwnership\":true,", visits);
    out += snprintf(out, (size_t)(end - out), "\"initialPlayer\":\"%c\",\"initialStones\":[", (b->to_move == MOKU_BLACK) ? 'B' : 'W');
    bool stones = false;
    for (int p = 0; p < b->stride * b->stride; p++) {
        if (b->cells[p] == MOKU_BLACK || b->cells[p] == MOKU_WHITE) {
            out = write_move(out, b, b->cells[p], p);
            stones = true;
        }
    }
    if (stones) out--; // no comma after the last one

    // the nodes only link backward, so the moves are filled in from the last to the first
    out += snprintf(out, (size_t)(end - out), "],\"moves\":[");
    size_t i = n_moves;
    for (const moku_node* move = node; move != base; move = move->parent) {
        if (move->color != MOKU_EMPTY) {
            i--;
            write_move(out + i * MOVE_LENGTH, b, move->color, move->point);
        }
    }
    out += n_moves * MOVE_LENGTH;
    if (n_moves > 0) out--;
    snprintf(out, (size_t)(end - out), "]}");

    return text;
}

// reads a number from low to high; false when item is anything else
static bool read_number(const cJSON* item, double low, double high, float* out) {
    if (!cJSON_IsNumber(item) || !(item->valuedouble >= low && item->valuedouble <= high)) {
        return false;
    }
    *out = (float)item->valuedouble;

    return true;
}

// reads a point such as "Q16", or "pass"; false when item is anything else
static bool read_point(const cJSON* item, const moku_board* b, int* p) {
    if (!cJSON_IsString(item)) {
        return false;
    }
    const char* text = item->valuestring;
    if (strcmp(text, "pass") == 0) {
        *p = MOKU_NO_POINT;
        return true;
    }

    int col = 0;
    while (col < b->n && moku_grid_col_letter(col) != text[0]) {
        col++;
    }
    if (col == b->n) {
        return false;
    }
    char* end;
    long number = strtol(text + 1, &end, 10); // 1 is the bottom row
    if (*end != '\0' || number < 1 || number > b->n) {
        return false;
    }
    *p = moku_board_point(b, col, b->n - (int)number);

    return true;
}

// reads the parsed answer; see moku_analysis_read
static bool read_answer(moku_analysis* out, const moku_board* b, const cJSON* answer) {
    *out = (moku_analysis){ 0 };
    const cJSON* during = cJSON_GetObjectItemCaseSensitive(answer, "isDuringSearch");
    const cJSON* whole = cJSON_GetObjectItemCaseSensitive(answer, "rootInfo");
    const cJSON* owner = cJSON_GetObjectItemCaseSensitive(answer, "ownership");
    const cJSON* moves = cJSON_GetObjectItemCaseSensitive(answer, "moveInfos");
    float visits;
    if (!cJSON_IsBool(during) || !cJSON_IsArray(moves) || !cJSON_IsArray(owner)
        || !read_number(cJSON_GetObjectItemCaseSensitive(whole, "winrate"), 0.0, 1.0, &out->winrate)
        || !read_number(cJSON_GetObjectItemCaseSensitive(whole, "scoreLead"), -1000.0, 1000.0, &out->lead)
        || !read_number(cJSON_GetObjectItemCaseSensitive(whole, "visits"), 0.0, 1e9, &visits)) {
        return false;
    }
    out->done = cJSON_IsFalse(during);
    out->visits = (int)visits;

    // one number per point, row by row from the top left
    int i = 0;
    const cJSON* item;
    cJSON_ArrayForEach(item, owner) {
        if (i == b->n * b->n || !read_number(item, -1.0, 1.0, &out->owner[moku_board_point(b, i % b->n, i / b->n)])) {
            return false;
        }
        i++;
    }
    if (i != b->n * b->n) {
        return false;
    }

    float best = 0.0f; // black's lead after the best move
    bool black = b->to_move == MOKU_BLACK;
    cJSON_ArrayForEach(item, moves) {
        moku_suggestion* move = &out->moves[out->n_moves];
        float move_visits;
        if (!read_point(cJSON_GetObjectItemCaseSensitive(item, "move"), b, &move->point)
            || !read_number(cJSON_GetObjectItemCaseSensitive(item, "winrate"), 0.0, 1.0, &move->winrate)
            || !read_number(cJSON_GetObjectItemCaseSensitive(item, "scoreLead"), -1000.0, 1000.0, &move->lead)
            || !read_number(cJSON_GetObjectItemCaseSensitive(item, "visits"), 0.0, 1e9, &move_visits)) {
            return false;
        }
        if (out->n_moves == 0) {
            best = move->lead;
        }
        else if (move_visits * 100.0f < visits) {
            continue; // too little thought to be worth showing
        }
        move->visits = (int)move_visits;
        move->lost = fmaxf(black ? best - move->lead : move->lead - best, 0.0f);
        if (!black) {
            move->winrate = 1.0f - move->winrate;
        }

        const cJSON* next;
        cJSON_ArrayForEach(next, cJSON_GetObjectItemCaseSensitive(item, "pv")) {
            if (move->n_line == MOKU_LINE_MAX || !read_point(next, b, &move->line[move->n_line])) {
                break;
            }
            move->n_line++;
        }
        out->n_moves++;
        if (out->n_moves == MOKU_SUGGESTIONS_MAX) {
            break;
        }
    }

    return true;
}

bool moku_analysis_read(moku_analysis* out, const moku_board* b, const char* text) {
    cJSON* answer = cJSON_Parse(text);
    bool ok = read_answer(out, b, answer);
    cJSON_Delete(answer);

    return ok;
}

// puts one line from katago into the tree when it answers the current question
static void take(moku_analyst* a, moku_tree* t, const char* line) {
    if (a->node == NULL) {
        return;
    }
    cJSON* answer = cJSON_Parse(line);
    const cJSON* id = cJSON_GetObjectItemCaseSensitive(answer, "id");
    char current[16];
    snprintf(current, sizeof(current), "%d", a->id);
    if (!cJSON_IsString(id) || strcmp(id->valuestring, current) != 0) {
        cJSON_Delete(answer);
        return;
    }

    moku_analysis read;
    if (cJSON_HasObjectItem(answer, "error")) {
        a->refused = true;
        a->running = false;
    }
    else if (read_answer(&read, &a->node->board, answer)) {
        a->running = !read.done;
        if (a->node->analysis == NULL) {
            a->node->analysis = moku_arena_push(&t->arena, sizeof(read));
        }
        // after coming back to a position, katago takes a moment to catch up with what it knew
        if (a->node->analysis != NULL && read.visits >= a->node->analysis->visits) {
            *a->node->analysis = read;
        }
    }
    cJSON_Delete(answer);
}

void moku_analyst_drop(moku_analyst* a, moku_engine* e) {
    if (a->node != NULL && a->running) {
        char text[96];
        snprintf(text, sizeof(text), "{\"id\":\"stop\",\"action\":\"terminate\",\"terminateId\":\"%d\"}", a->id);
        moku_engine_send(e, text);
    }
    a->node = NULL;
}

void moku_analyst_update(moku_analyst* a, moku_engine* e, moku_tree* t, double now) {
    const char* line;
    while ((line = moku_engine_line(e)) != NULL) {
        take(a, t, line);
    }

    if (e->state != MOKU_ENGINE_READY) {
        a->node = NULL; // a katago that stopped forgot the question
        return;
    }
    bool more = !a->running && !a->refused && a->visits > a->asked; // the limit went up after it finished
    if (a->node != NULL && (!a->on || a->node != t->cursor || a->version != t->version || more)) {
        moku_analyst_drop(a, e);
    }
    if (a->seen != t->cursor) {
        a->seen = t->cursor;
        a->since = now;
    }

    const moku_analysis* known = t->cursor->analysis;
    bool done = known != NULL && known->done && known->visits >= a->visits;
    if (!a->on || a->node != NULL || done || now - a->since < DELAY) {
        return;
    }
    char* question = moku_analysis_question(t->cursor, a->id + 1, a->visits);
    if (question != NULL && moku_engine_send(e, question)) {
        a->id++;
        a->asked = a->visits;
        a->version = t->version;
        a->node = t->cursor;
        a->running = true;
        a->refused = false;
    }
    free(question);
}
