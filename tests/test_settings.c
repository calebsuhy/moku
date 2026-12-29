// settings tests
#define _XOPEN_SOURCE 700 // for setenv and mkdir
#include "../src/settings.h"
#include "miniunit.h"

#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

#define FOLDER "build/settings"
#define FILE_PATH FOLDER "/a/b/settings.json"

// helpers

static moku_settings s; // static since it is large

static void clean(void) {
    remove(FILE_PATH ".tmp");
    remove(FILE_PATH);
    rmdir(FOLDER "/a/b");
    rmdir(FOLDER "/a");
    rmdir(FOLDER);
}

// loads settings from text; returns what loading said
static bool loaded(const char* text) {
    FILE* file = fopen(FILE_PATH, "wb");
    if (file == NULL) return false;
    fputs(text, file);
    fclose(file);
    return moku_settings_load(&s, FILE_PATH);
}

static bool is_default(void) {
    return s.human[0] == '\0' && s.play.color == MOKU_BLACK && s.play.rank == 8 && s.play.handicap == 0 && s.play.teach && s.play.limit == 3
        && s.review.visits == 100 && s.review.mistakes == 5 && s.review.check && s.review.taken && s.review.least == 5 && s.review.most == 5 && s.speed == 0 && s.visits == 1000 && s.size == 19 && s.rules == 0 && s.komi == 6.5 && s.katago[0] == '\0' && s.model[0] == '\0'
        && s.config[0] == '\0' && s.view.suggestions && s.view.lines && !s.view.territory && s.view.coordinates
        && s.study.puzzles == 10 && s.study.kind == MOKU_KIND_BOTH && s.study.turn && s.study.again && s.study.speed == 1
        && s.study.waits[0] == 1 && s.study.waits[1] == 3 && s.study.waits[2] == 7 && s.study.waits[3] == 14 && s.study.waits[4] == 30
        && s.animate && s.sound;
}

// tests

static int test_save_and_load(void) {
    mu_start();
    clean();
    mu_check(moku_settings_load(&s, FILE_PATH) && is_default()); // no file yet

    strcpy(s.katago, "/a \"quoted\" path/k\xc3\xa9");
    memset(s.model, 'm', MOKU_PATH_MAX - 1); // the longest there can be
    strcpy(s.config, "c\\d");
    s.review = (moku_review_options){ .visits = 400, .mistakes = 50, .check = false, .least = 1, .most = 50 };
    s.speed = 9000;
    strcpy(s.human, "/h/d.bin.gz");
    s.play = (moku_play_options){ .color = MOKU_EMPTY, .rank = MOKU_FULL_STRENGTH, .handicap = 9, .limit = 50 };
    s.study = (moku_study_options){ .puzzles = 0, .kind = MOKU_KIND_NEW, .waits = { 365, 2, 1, 4, 5 }, .speed = 2 };
    s.visits = 1000000;
    s.size = 9;
    s.rules = 5;
    s.komi = -7.5;
    s.view = (moku_view){ false, false, true, false };
    s.animate = false;
    s.sound = false;
    static moku_settings before;
    before = s;
    mu_check(moku_settings_save(&s, FILE_PATH)); // makes the folders
    mu_check(access(FILE_PATH ".tmp", F_OK) != 0);
    s = (moku_settings){ 0 };
    mu_check(moku_settings_load(&s, FILE_PATH));
    mu_check_strings_equal(s.katago, before.katago);
    mu_check_strings_equal(s.model, before.model);
    mu_check_strings_equal(s.config, before.config);
    mu_check(s.visits == 1000000 && s.size == 9 && s.rules == 5 && s.komi == -7.5);
    mu_check(s.review.visits == 400 && s.review.mistakes == 50 && !s.review.check && !s.review.taken && s.review.least == 1 && s.review.most == 50 && s.speed == 9000);
    mu_check(strcmp(s.human, "/h/d.bin.gz") == 0 && s.play.color == MOKU_EMPTY && s.play.rank == MOKU_FULL_STRENGTH);
    mu_check(s.play.handicap == 9 && !s.play.teach && s.play.limit == 50);
    mu_check(!s.view.suggestions && !s.view.lines && s.view.territory && !s.view.coordinates && !s.animate && !s.sound);
    mu_check(s.study.puzzles == 0 && s.study.kind == MOKU_KIND_NEW && !s.study.turn && !s.study.again && s.study.speed == 2);
    mu_check(memcmp(s.study.waits, before.study.waits, sizeof s.study.waits) == 0);
    mu_check(moku_settings_save(&s, FILE_PATH)); // over the old file
    mu_end();
}

static int test_damaged(void) {
    mu_start();
    const char* damaged[] = { "", "{", "[1]", "5", "null", "{\"visits\":", "\xff\xfe" };
    for (size_t i = 0; i < sizeof damaged / sizeof damaged[0]; i++) {
        mu_check(!loaded(damaged[i]) && is_default());
    }

    // one bad value only loses that value
    const char* ignored[] = {
        "{}", "{\"visits\":0}", "{\"review_visits\":0}", "{\"review_mistakes\":51}", "{\"review_mistakes\":0}", "{\"speed\":-1}", "{\"play_rank\":30}", "{\"play_color\":3}", "{\"play_handicap\":1}", "{\"play_handicap\":10}", "{\"play_limit\":0}", "{\"play_teach\":\"no\"}", "{\"review_check\":1}", "{\"visits\":1e99}", "{\"visits\":1.5}", "{\"visits\":\"5\"}", "{\"size\":10}", "{\"size\":-9}",
        "{\"rules\":\"chinese\"}", "{\"rules\":3}", "{\"komi\":6.3}", "{\"komi\":1000}", "{\"lines\":0}", "{\"katago\":7}", "{\"new\":1}",
        "{\"puzzle_least\":0}", "{\"puzzle_most\":51}", "{\"practice_puzzles\":-1}", "{\"practice_kind\":3}", "{\"puzzle_speed\":3}", "{\"puzzle_waits\":7}", "{\"puzzle_waits\":[0,366,\"7\",null]}", "{\"puzzle_waits\":[]}"
    };
    for (size_t i = 0; i < sizeof ignored / sizeof ignored[0]; i++) {
        mu_check(loaded(ignored[i]) && is_default());
    }
    mu_check(loaded("{\"visits\":0,\"size\":13,\"rules\":\"AGA\"}") && s.visits == 1000 && s.size == 13 && s.rules == 3);

    // a path or a file that is too long
    static char text[100000];
    int n = snprintf(text, sizeof text, "{\"size\":13,\"katago\":\"");
    memset(text + n, 'x', MOKU_PATH_MAX);
    strcpy(text + n + MOKU_PATH_MAX, "\"}");
    mu_check(loaded(text) && s.size == 13 && s.katago[0] == '\0');
    memset(text, ' ', sizeof text - 1);
    mu_check(!loaded(text) && is_default());
    mu_end();
}

static int test_unwritable(void) {
    mu_start();
    s = moku_settings_default();
    mu_check(!moku_settings_save(&s, FILE_PATH "/not/a/folder"));
    mu_check(!moku_settings_save(&s, FOLDER "/a/b")); // a folder is in the way
    mu_check(access(FOLDER "/a/b.tmp", F_OK) != 0);   // and nothing is left behind
    clean();
    mu_end();
}

static int test_path(void) {
    mu_start();
    static char path[MOKU_PATH_MAX];
    const char* home = getenv("HOME");
    char* old = (home != NULL) ? strdup(home) : NULL;
    unsetenv("XDG_CONFIG_HOME");
    setenv("HOME", "/home/me", 1);
#ifdef __APPLE__
    mu_check(moku_settings_path(path) && strcmp(path, "/home/me/Library/Application Support/moku/settings.json") == 0);
#else
    mu_check(moku_settings_path(path) && strcmp(path, "/home/me/.config/moku/settings.json") == 0);
    setenv("XDG_CONFIG_HOME", "/conf", 1);
    mu_check(moku_settings_path(path) && strcmp(path, "/conf/moku/settings.json") == 0);
    unsetenv("XDG_CONFIG_HOME");
#endif
    static char big[2 * MOKU_PATH_MAX];
    memset(big, 'x', sizeof big - 1);
    setenv("HOME", big, 1);
    mu_check(!moku_settings_path(path));
    unsetenv("HOME");
    mu_check(!moku_settings_path(path));
    if (old != NULL) setenv("HOME", old, 1);
    free(old);
    mu_end();
}

static int test_new_game(void) {
    mu_start();
    s = moku_settings_default();
    s.size = 13;
    s.rules = 1;
    s.komi = 7.5;
    moku_tree t;
    mu_check(moku_settings_new_game(&s, &t));
    mu_check(t.root->board.n == 13 && !t.changed);
    mu_check_strings_equal(moku_tree_prop(t.root, "RU")->values->text, "Chinese");
    mu_check_strings_equal(moku_tree_prop(t.root, "KM")->values->text, "7.5");
    moku_tree_free(&t);
    mu_end();
}

int main(void) {
    int failed = 0;
    failed += mu_run(test_save_and_load);
    failed += mu_run(test_damaged);
    failed += mu_run(test_unwritable);
    failed += mu_run(test_path);
    failed += mu_run(test_new_game);
    return failed != 0;
}
