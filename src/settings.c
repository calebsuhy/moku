#define _XOPEN_SOURCE 700 // for mkdir and access
#include "settings.h"
#include "io.h"
#include "rules.h"
#include "sgf.h"
#include "../third_party/cJSON.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define FILE_LIMIT 65536 // far more than the settings need

moku_settings moku_settings_default(void) {
    return (moku_settings){ .visits = 1000, .size = 19, .komi = 6.5, .view = { true, true, false, true },
        .review = { .visits = 100, .mistakes = 5, .check = true, .taken = true },
        .play = { .color = MOKU_BLACK, .rank = 8, .teach = true, .limit = 3 }, // 12 kyu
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
    double speed = s->speed;
    double color = s->play.color;
    double rank = s->play.rank;
    double handicap = s->play.handicap;
    double limit = s->play.limit;
    read_number(json, "visits", 1, 1000000, 1, &visits);
    read_number(json, "size", 9, 19, 1, &size);
    read_number(json, "komi", -150, 150, 0.5, &s->komi);
    read_number(json, "review_visits", 1, 1000000, 1, &review_visits);
    read_number(json, "review_mistakes", 1, MOKU_MISTAKES_MAX, 1, &mistakes);
    read_number(json, "speed", 0, 1e9, 1, &speed);
    read_number(json, "play_color", 0, 2, 1, &color);
    read_number(json, "play_rank", 0, MOKU_FULL_STRENGTH, 1, &rank);
    read_number(json, "play_handicap", 0, 9, 1, &handicap);
    read_number(json, "play_limit", 1, 50, 1, &limit);
    s->visits = (int)visits;
    s->review.visits = (int)review_visits;
    s->review.mistakes = (int)mistakes;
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
    read_bool(json, "animate", &s->animate);
    read_bool(json, "sound", &s->sound);
    cJSON_Delete(json);

    return true;
}

// makes every folder on the way to path
static void make_folders(const char* path) {
    char folder[MOKU_PATH_MAX];
    snprintf(folder, sizeof(folder), "%s", path);
    for (char* slash = strchr(folder + 1, '/'); slash != NULL; slash = strchr(slash + 1, '/')) {
        *slash = '\0';
        mkdir(folder, 0755); // fails when it is there already, and any other problem shows up when the file is opened
        *slash = '/';
    }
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
        && cJSON_AddBoolToObject(json, "review_check", s->review.check) != NULL
        && cJSON_AddBoolToObject(json, "review_taken", s->review.taken) != NULL
        && cJSON_AddNumberToObject(json, "play_color", s->play.color) != NULL
        && cJSON_AddNumberToObject(json, "play_rank", s->play.rank) != NULL
        && cJSON_AddNumberToObject(json, "play_handicap", s->play.handicap) != NULL
        && cJSON_AddBoolToObject(json, "play_teach", s->play.teach) != NULL
        && cJSON_AddNumberToObject(json, "play_limit", s->play.limit) != NULL
        && cJSON_AddBoolToObject(json, "animate", s->animate) != NULL
        && cJSON_AddBoolToObject(json, "sound", s->sound) != NULL
        && cJSON_AddNumberToObject(json, "speed", s->speed) != NULL;
    char* text = ok ? cJSON_Print(json) : NULL;
    cJSON_Delete(json);
    if (text == NULL) {
        return false;
    }

    make_folders(path);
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
