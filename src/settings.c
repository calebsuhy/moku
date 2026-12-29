#define _XOPEN_SOURCE 700 // for access
#include "settings.h"
#include "io.h"
#include "rules.h"
#include "sgf.h"
#include "../third_party/cJSON.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define FILE_LIMIT 65536 // far more than the settings need

moku_settings moku_settings_default(void) {
    return (moku_settings){ .visits = 1000, .size = 19, .komi = 6.5, .view = { true, true, false, true },
        .review = { .visits = 100, .mistakes = 5, .check = true, .taken = true, .least = 5, .most = 5 },
        .play = { .color = MOKU_BLACK, .rank = 8, .teach = true, .limit = 3 }, // 12 kyu
        .study = { .puzzles = 10, .kind = MOKU_KIND_BOTH, .turn = true, .again = true, .waits = { 1, 3, 7, 14, 30 }, .speed = 1 },
        .animate = true, .sound = true };
}

bool moku_settings_path(char out[MOKU_PATH_MAX]) {
    const char* home = getenv("HOME");
    const char* folder = "/.config";
#ifdef __APPLE__
    folder = "/Library/Application Support";
#else
    const char* config = getenv("XDG_CONFIG_HOME");
    if (config != NULL && config[0] == '/') {
        home = config;
        folder = "";
    }
#endif
    if (home == NULL || home[0] == '\0') {
        return false;
    }
    int length = snprintf(out, MOKU_PATH_MAX, "%s%s/moku/settings.json", home, folder);

    return length < MOKU_PATH_MAX;
}

static void read_path(const cJSON* json, const char* name, char out[MOKU_PATH_MAX]) {
    const cJSON* item = cJSON_GetObjectItemCaseSensitive(json, name);
    if (cJSON_IsString(item) && strlen(item->valuestring) < MOKU_PATH_MAX) {
        strcpy(out, item->valuestring);
    }
}

static void read_bool(const cJSON* json, const char* name, bool* out) {
    const cJSON* item = cJSON_GetObjectItemCaseSensitive(json, name);
    if (cJSON_IsBool(item)) {
        *out = cJSON_IsTrue(item);
    }
}

// reads a number from low to high that is a multiple of step
static void read_number(const cJSON* json, const char* name, double low, double high, double step, double* out) {
    const cJSON* item = cJSON_GetObjectItemCaseSensitive(json, name);
    if (cJSON_IsNumber(item) && item->valuedouble >= low && item->valuedouble <= high && fmod(item->valuedouble, step) == 0.0) {
        *out = item->valuedouble;
    }
}

bool moku_settings_load(moku_settings* s, const char* path) {
    *s = moku_settings_default();
    if (access(path, F_OK) != 0) {
        return true; // nothing was ever saved
    }
    char* text = moku_io_read(path, FILE_LIMIT);
    cJSON* json = cJSON_Parse(text);
    free(text);
    if (!cJSON_IsObject(json)) {
        cJSON_Delete(json);
        return false;
    }

    read_path(json, "katago", s->katago);
    read_path(json, "model", s->model);
    read_path(json, "config", s->config);
    read_path(json, "human", s->human);
    double visits = s->visits;
    double size = s->size;
    double review_visits = s->review.visits;
    double mistakes = s->review.mistakes;
    double least = s->review.least;
    double most = s->review.most;
    double speed = s->speed;
    double color = s->play.color;
    double rank = s->play.rank;
    double handicap = s->play.handicap;
    double limit = s->play.limit;
    double puzzles = s->study.puzzles;
    double kind = s->study.kind;
    double pace = s->study.speed;
    read_number(json, "visits", 1, 1000000, 1, &visits);
    read_number(json, "size", 9, 19, 1, &size);
    read_number(json, "komi", -150, 150, 0.5, &s->komi);
    read_number(json, "review_visits", 1, 1000000, 1, &review_visits);
    read_number(json, "review_mistakes", 1, MOKU_MISTAKES_MAX, 1, &mistakes);
    read_number(json, "puzzle_least", 1, MOKU_MISTAKES_MAX, 1, &least);
    read_number(json, "puzzle_most", 1, MOKU_MISTAKES_MAX, 1, &most);
    read_number(json, "speed", 0, 1e9, 1, &speed);
    read_number(json, "play_color", 0, 2, 1, &color);
    read_number(json, "play_rank", 0, MOKU_FULL_STRENGTH, 1, &rank);
    read_number(json, "play_handicap", 0, 9, 1, &handicap);
    read_number(json, "play_limit", 1, 50, 1, &limit);
    read_number(json, "practice_puzzles", 0, 1000, 1, &puzzles);
    read_number(json, "practice_kind", 0, 2, 1, &kind);
    read_number(json, "puzzle_speed", 0, 2, 1, &pace);
    const cJSON* waits = cJSON_GetObjectItemCaseSensitive(json, "puzzle_waits");
    for (int i = 0; i < MOKU_WAITS; i++) {
        const cJSON* wait = cJSON_GetArrayItem(waits, i);
        if (cJSON_IsNumber(wait) && wait->valueint >= 1 && wait->valueint <= MOKU_WAIT_MAX) s->study.waits[i] = wait->valueint;
    }
    s->study.puzzles = (int)puzzles;
    s->study.kind = (int)kind;
    s->study.speed = (int)pace;
    s->visits = (int)visits;
    s->review.visits = (int)review_visits;
    s->review.mistakes = (int)mistakes;
    s->review.least = (int)least;
    s->review.most = (int)most;
    s->speed = (int)speed;
    s->play.color = (int)color;
    s->play.rank = (int)rank;
    if (handicap != 1.0) s->play.handicap = (int)handicap;
    s->play.limit = (int)limit;
    if (size == 13.0 || size == 9.0) s->size = (int)size;
    const cJSON* rules = cJSON_GetObjectItemCaseSensitive(json, "rules");
    for (int i = 0; i < MOKU_N_RULES; i++) {
        if (cJSON_IsString(rules) && strcmp(rules->valuestring, moku_rules[i].name) == 0) s->rules = i;
    }
    read_bool(json, "suggestions", &s->view.suggestions);
    read_bool(json, "lines", &s->view.lines);
    read_bool(json, "territory", &s->view.territory);
    read_bool(json, "coordinates", &s->view.coordinates);
    read_bool(json, "review_check", &s->review.check);
    read_bool(json, "review_taken", &s->review.taken);
    read_bool(json, "play_teach", &s->play.teach);
    read_bool(json, "practice_turn", &s->study.turn);
    read_bool(json, "puzzle_again", &s->study.again);
    read_bool(json, "animate", &s->animate);
    read_bool(json, "sound", &s->sound);
    cJSON_Delete(json);

    return true;
}

static void write_text(const void* text, FILE* file) {
    fprintf(file, "%s\n", (const char*)text);
}

bool moku_settings_save(const moku_settings* s, const char* path) {
    cJSON* json = cJSON_CreateObject();
    bool ok = cJSON_AddStringToObject(json, "katago", s->katago) != NULL
        && cJSON_AddStringToObject(json, "model", s->model) != NULL
        && cJSON_AddStringToObject(json, "config", s->config) != NULL
        && cJSON_AddStringToObject(json, "human", s->human) != NULL
        && cJSON_AddNumberToObject(json, "visits", s->visits) != NULL
        && cJSON_AddNumberToObject(json, "size", s->size) != NULL
        && cJSON_AddStringToObject(json, "rules", moku_rules[s->rules].name) != NULL
        && cJSON_AddNumberToObject(json, "komi", s->komi) != NULL
        && cJSON_AddBoolToObject(json, "suggestions", s->view.suggestions) != NULL
        && cJSON_AddBoolToObject(json, "lines", s->view.lines) != NULL
        && cJSON_AddBoolToObject(json, "territory", s->view.territory) != NULL
        && cJSON_AddBoolToObject(json, "coordinates", s->view.coordinates) != NULL
        && cJSON_AddNumberToObject(json, "review_visits", s->review.visits) != NULL
        && cJSON_AddNumberToObject(json, "review_mistakes", s->review.mistakes) != NULL
        && cJSON_AddNumberToObject(json, "puzzle_least", s->review.least) != NULL
        && cJSON_AddNumberToObject(json, "puzzle_most", s->review.most) != NULL
        && cJSON_AddBoolToObject(json, "review_check", s->review.check) != NULL
        && cJSON_AddBoolToObject(json, "review_taken", s->review.taken) != NULL
        && cJSON_AddNumberToObject(json, "play_color", s->play.color) != NULL
        && cJSON_AddNumberToObject(json, "play_rank", s->play.rank) != NULL
        && cJSON_AddNumberToObject(json, "play_handicap", s->play.handicap) != NULL
        && cJSON_AddBoolToObject(json, "play_teach", s->play.teach) != NULL
        && cJSON_AddNumberToObject(json, "play_limit", s->play.limit) != NULL
        && cJSON_AddNumberToObject(json, "practice_puzzles", s->study.puzzles) != NULL
        && cJSON_AddNumberToObject(json, "practice_kind", s->study.kind) != NULL
        && cJSON_AddBoolToObject(json, "practice_turn", s->study.turn) != NULL
        && cJSON_AddBoolToObject(json, "puzzle_again", s->study.again) != NULL
        && cJSON_AddItemToObject(json, "puzzle_waits", cJSON_CreateIntArray(s->study.waits, MOKU_WAITS))
        && cJSON_AddNumberToObject(json, "puzzle_speed", s->study.speed) != NULL
        && cJSON_AddBoolToObject(json, "animate", s->animate) != NULL
        && cJSON_AddBoolToObject(json, "sound", s->sound) != NULL
        && cJSON_AddNumberToObject(json, "speed", s->speed) != NULL;
    char* text = ok ? cJSON_Print(json) : NULL;
    cJSON_Delete(json);
    if (text == NULL) {
        return false;
    }

    moku_io_make_folders(path);
    ok = moku_io_replace(path, write_text, text);
    cJSON_free(text);

    return ok;
}

bool moku_settings_new_game(const moku_settings* s, moku_tree* t) {
    if (!moku_tree_init(t, s->size)) {
        return false;
    }
    char komi[16];
    snprintf(komi, sizeof(komi), "%g", s->komi);
    if (!moku_sgf_set_text(t, t->root, "RU", moku_rules[s->rules].name) || !moku_sgf_set_text(t, t->root, "KM", komi)) {
        moku_tree_free(t);
        return false;
    }
    t->changed = false; // there is nothing worth saving yet

    return true;
}
