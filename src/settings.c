#define _XOPEN_SOURCE 700 // for mkdir
#include "settings.h"
#include "sgf.h"
#include "../third_party/cJSON.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define FILE_LIMIT 65536 // far more than the settings need

const char* const moku_rules[MOKU_N_RULES] = { "Japanese", "Chinese", "Korean", "AGA", "New Zealand", "Tromp-Taylor" };

moku_settings moku_settings_default(void) {
    return (moku_settings){ .visits = 1000, .size = 19, .komi = 6.5, .view = { true, true, false, true } };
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
    FILE* file = fopen(path, "rb");
    if (file == NULL) {
        return true; // nothing was ever saved
    }
    char* text = calloc(FILE_LIMIT + 1, 1);
    size_t length = (text != NULL) ? fread(text, 1, FILE_LIMIT, file) : 0;
    fclose(file);
    cJSON* json = (length < FILE_LIMIT) ? cJSON_Parse(text) : NULL;
    free(text);
    if (!cJSON_IsObject(json)) {
        cJSON_Delete(json);
        return false;
    }

    read_path(json, "katago", s->katago);
    read_path(json, "model", s->model);
    read_path(json, "config", s->config);
    double visits = s->visits;
    double size = s->size;
    read_number(json, "visits", 1, 1000000, 1, &visits);
    read_number(json, "size", 9, 19, 1, &size);
    read_number(json, "komi", -150, 150, 0.5, &s->komi);
    s->visits = (int)visits;
    if (size == 13.0 || size == 9.0) s->size = (int)size;
    const cJSON* rules = cJSON_GetObjectItemCaseSensitive(json, "rules");
    for (int i = 0; i < MOKU_N_RULES; i++) {
        if (cJSON_IsString(rules) && strcmp(rules->valuestring, moku_rules[i]) == 0) s->rules = i;
    }
    read_bool(json, "suggestions", &s->view.suggestions);
    read_bool(json, "lines", &s->view.lines);
    read_bool(json, "territory", &s->view.territory);
    read_bool(json, "coordinates", &s->view.coordinates);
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

bool moku_settings_save(const moku_settings* s, const char* path) {
    cJSON* json = cJSON_CreateObject();
    bool ok = cJSON_AddStringToObject(json, "katago", s->katago) != NULL
        && cJSON_AddStringToObject(json, "model", s->model) != NULL
        && cJSON_AddStringToObject(json, "config", s->config) != NULL
        && cJSON_AddNumberToObject(json, "visits", s->visits) != NULL
        && cJSON_AddNumberToObject(json, "size", s->size) != NULL
        && cJSON_AddStringToObject(json, "rules", moku_rules[s->rules]) != NULL
        && cJSON_AddNumberToObject(json, "komi", s->komi) != NULL
        && cJSON_AddBoolToObject(json, "suggestions", s->view.suggestions) != NULL
        && cJSON_AddBoolToObject(json, "lines", s->view.lines) != NULL
        && cJSON_AddBoolToObject(json, "territory", s->view.territory) != NULL
        && cJSON_AddBoolToObject(json, "coordinates", s->view.coordinates) != NULL;
    char* text = ok ? cJSON_Print(json) : NULL;
    cJSON_Delete(json);
    if (text == NULL) {
        return false;
    }

    // written next to the old file and moved over it, so a crash can't leave half a file
    char temporary[MOKU_PATH_MAX + 4];
    snprintf(temporary, sizeof(temporary), "%s.tmp", path);
    make_folders(path);
    FILE* file = fopen(temporary, "wb");
    ok = file != NULL && fprintf(file, "%s\n", text) > 0;
    if (file != NULL) ok = fclose(file) == 0 && ok;
    ok = ok && rename(temporary, path) == 0;
    if (!ok && file != NULL) remove(temporary);
    cJSON_free(text);

    return ok;
}

bool moku_settings_new_game(const moku_settings* s, moku_tree* t) {
    if (!moku_tree_init(t, s->size)) {
        return false;
    }
    char komi[16];
    snprintf(komi, sizeof(komi), "%g", s->komi);
    if (!moku_sgf_set_text(t, t->root, "RU", moku_rules[s->rules]) || !moku_sgf_set_text(t, t->root, "KM", komi)) {
        moku_tree_free(t);
        return false;
    }
    t->changed = false; // there is nothing worth saving yet

    return true;
}
