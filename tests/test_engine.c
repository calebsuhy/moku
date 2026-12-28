// engine tests; this program also plays the part of katago when it is started with "analysis"
#define _XOPEN_SOURCE 700 // for setenv, symlink, and nanosleep
#include "../src/engine.h"
#include "miniunit.h"

#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define TOO_LONG ((size_t)5 * 1024 * 1024) // more than the engine keeps

static const char* self; // path of this program

// the fake katago

static void put(const char* text) {
    size_t left = strlen(text);
    while (left > 0) {
        ssize_t n = write(STDOUT_FILENO, text, left);
        if (n <= 0) _exit(1);
        text += n;
        left -= (size_t)n;
    }
}

static void put_long_line(void) {
    char* text = malloc(TOO_LONG + 2);
    memset(text, 'x', TOO_LONG);
    memcpy(text + TOO_LONG, "\n", 2);
    put(text);
    free(text);
}

// echoes every line after answering the first; the model's name says how to misbehave
static int fake_katago(int argc, char** argv) {
    const char* mode = "";
    for (int i = 1; i + 1 < argc; i++) {
        if (strcmp(argv[i], "-model") == 0) mode = argv[i + 1];
    }

    if (strcmp(mode, "crash") == 0) abort();
    if (strcmp(mode, "deaf") == 0) for (;;) pause(); // reads and says nothing, even when asked to quit
    if (strcmp(mode, "flood") == 0) for (;;) put("noise\n");
    if (strcmp(mode, "endless") == 0) for (;;) put("noise");

    static char line[2 * 1024 * 1024];
    if (fgets(line, sizeof line, stdin) == NULL) _exit(1);
    if (strcmp(mode, "garbage") == 0) put("\n\x01\xff{{{\n");
    if (strcmp(mode, "long") == 0) put_long_line();
    put("{\"action\":\"query_version\",\"id\":\"moku\"}\n");
    if (strcmp(mode, "last words") == 0) {
        put("goodbye\nunfinished");
        _exit(0);
    }
    if (strstr(mode, "kata1") != NULL) { // a network found by the engine
        for (int i = 1; i < argc; i++) {
            put(argv[i]);
            put("\n");
        }
    }
    while (fgets(line, sizeof line, stdin) != NULL) put(line);
    _exit(0);
}

// helpers

static double now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}

static void nap(void) { nanosleep(&(struct timespec){ .tv_nsec = 1000000 }, NULL); }

static moku_engine started(const char* mode) {
    moku_engine e = { 0 };
    moku_engine_start(&e, &(moku_engine_paths){ .katago = self, .model = mode, .config = "cfg" });
    return e;
}

// polls until a line arrives; NULL once katago has stopped or 10 seconds have passed
static const char* wait_line(moku_engine* e) {
    double end = now() + 10.0;
    while (now() < end) {
        const char* line = moku_engine_line(e);
        if (line != NULL) return line;
        if (e->process.pid == 0) return NULL;
        moku_engine_poll(e);
        nap();
    }
    return NULL;
}

// polls until katago is ready; false if it stopped or 10 seconds have passed
static bool wait_ready(moku_engine* e) {
    double end = now() + 10.0;
    while (now() < end && e->state == MOKU_ENGINE_STARTING) {
        moku_engine_poll(e);
        moku_engine_line(e);
        nap();
    }
    return e->state == MOKU_ENGINE_READY;
}

static bool next_is(moku_engine* e, const char* expected) {
    const char* line = wait_line(e);
    return line != NULL && strcmp(line, expected) == 0;
}

static bool gone(pid_t pid) { return kill(pid, 0) != 0 && errno == ESRCH; }

// how many file descriptors are open, which goes up when one is leaked
static int open_fds(void) {
    int n = 0;
    for (int fd = 0; fd < 100; fd++) n += fcntl(fd, F_GETFD) != -1;
    return n;
}

// tests

static int test_talk(void) {
    mu_start();
    int fds = open_fds();
    moku_engine e = started("");
    mu_check(e.state == MOKU_ENGINE_STARTING);
    mu_check(moku_engine_send(&e, "one")); // sent early, so it waits for the network
    mu_check(moku_engine_send(&e, ""));
    mu_check(moku_engine_send(&e, "three"));
    mu_check(next_is(&e, "one"));
    mu_check(e.state == MOKU_ENGINE_READY);
    mu_check(next_is(&e, "") && next_is(&e, "three"));

    // more than a pipe holds at once
    size_t size = 1000 * 1000;
    char* text = calloc(size + 1, 1);
    memset(text, 'a', size);
    mu_check(moku_engine_send(&e, text) && next_is(&e, text));
    free(text);

    pid_t pid = e.process.pid;
    double start = now();
    moku_engine_stop(&e);
    mu_check(now() - start < 0.9); // it quit when asked instead of being killed
    mu_check(gone(pid) && e.state == MOKU_ENGINE_STOPPED);
    mu_check(open_fds() == fds);
    mu_end();
}

static int test_stopped(void) {
    mu_start();
    moku_engine e = { 0 };
    moku_engine_poll(&e);
    mu_check(!moku_engine_send(&e, "hello") && moku_engine_line(&e) == NULL);
    moku_engine_stop(&e);
    moku_engine_stop(&e);
    mu_check(e.state == MOKU_ENGINE_STOPPED);
    mu_end();
}

static int test_missing(void) {
    mu_start();
    int fds = open_fds();
    moku_engine e = { 0 };
    moku_engine_start(&e, &(moku_engine_paths){ .katago = "/no/such/katago", .model = "m", .config = "c" });
    mu_check(e.state == MOKU_ENGINE_MISSING && e.process.pid == 0);
    moku_engine_poll(&e);
    mu_check(!moku_engine_send(&e, "hello") && moku_engine_line(&e) == NULL);
    mu_check(open_fds() == fds);

    moku_engine_start(&e, &(moku_engine_paths){ .katago = self, .model = "", .config = "c" }); // installed since then
    mu_check(wait_ready(&e));
    moku_engine_stop(&e);
    mu_end();
}

static int test_crash(void) {
    mu_start();
    int fds = open_fds();
    moku_engine e = started("crash");
    pid_t pid = e.process.pid;
    mu_check(!wait_ready(&e));
    mu_check(e.state == MOKU_ENGINE_STOPPED && gone(pid) && open_fds() == fds);
    mu_check(!moku_engine_send(&e, "hello"));

    moku_engine_start(&e, &(moku_engine_paths){ .katago = self, .model = "", .config = "c" });
    mu_check(wait_ready(&e));

    // killed from outside while there is still something to send
    pid = e.process.pid;
    kill(pid, SIGKILL);
    for (int i = 0; i < 100; i++) nap(); // long enough for its end of the pipe to close
    moku_engine_send(&e, "hello");
    mu_check(wait_line(&e) == NULL && e.state == MOKU_ENGINE_STOPPED && gone(pid));
    moku_engine_stop(&e);
    mu_end();
}

static int test_last_words(void) {
    mu_start();
    moku_engine e = started("last words");
    mu_check(next_is(&e, "goodbye")); // lines sent before it quit still count
    mu_check(wait_line(&e) == NULL && e.state == MOKU_ENGINE_STOPPED);
    moku_engine_stop(&e);
    mu_end();
}

static int test_deaf(void) {
    mu_start();
    moku_engine e = started("deaf");
    char text[100 * 1000 + 1] = { 0 };
    memset(text, 'a', sizeof text - 1);
    int accepted = 0;
    double start = now();
    while (accepted < 1000 && moku_engine_send(&e, text)) {
        moku_engine_poll(&e);
        accepted++;
    }
    mu_check(accepted > 5 && accepted < 100); // the queue has a limit
    mu_check(now() - start < 0.5);            // and nothing waited for katago
    mu_check(e.state == MOKU_ENGINE_STARTING);

    pid_t pid = e.process.pid;
    start = now();
    moku_engine_stop(&e);
    mu_check(gone(pid) && now() - start < 3.0);
    mu_end();
}

static int test_noise(void) {
    mu_start();
    moku_engine e = started("garbage");
    mu_check(next_is(&e, "") && next_is(&e, "\x01\xff{{{"));
    mu_check(wait_ready(&e));
    moku_engine_stop(&e);

    e = started("long"); // the long line is dropped and the one after it is not
    mu_check(moku_engine_send(&e, "after") && next_is(&e, "after"));
    mu_check(e.state == MOKU_ENGINE_READY);
    moku_engine_stop(&e);

    const char* modes[2] = { "flood", "endless" };
    for (int i = 0; i < 2; i++) {
        e = started(modes[i]);
        double slowest = 0.0;
        for (int frame = 0; frame < 50; frame++) {
            double start = now();
            moku_engine_poll(&e);
            while (moku_engine_line(&e) != NULL) {}
            slowest = fmax(slowest, now() - start);
            nap();
        }
        mu_check(slowest < 0.5 && e.state == MOKU_ENGINE_STARTING);
        moku_engine_stop(&e);
    }
    mu_end();
}

// each katago has to see its own input close, even when another one was started later
static int test_two(void) {
    mu_start();
    moku_engine a = started("");
    moku_engine b = started("");
    mu_check(wait_ready(&a) && wait_ready(&b));
    double start = now();
    moku_engine_stop(&a);
    mu_check(now() - start < 0.9);
    mu_check(moku_engine_send(&b, "still here") && next_is(&b, "still here"));
    moku_engine_stop(&b);
    mu_end();
}

static int test_homebrew(void) {
    mu_start();
    const char* names[] = {
        "", "bin", "share", "share/katago", "share/katago/configs", "bin/katago",
        "share/katago/configs/analysis_example.cfg", "share/katago/g170-old.bin.gz",
        "share/katago/kata1-b18-s1.bin.gz", "share/katago/kata1-b18-s2.bin.gz"
    };
    char path[10][128];
    for (int i = 0; i < 10; i++) snprintf(path[i], sizeof path[i], "build/homebrew/%s", names[i]);
    for (int i = 9; i >= 0; i--) remove(path[i]); // left over when a run was interrupted
    for (int i = 0; i < 10; i++) mu_check((i < 5 ? mkdir(path[i], 0700) : symlink(self, path[i])) == 0);
    setenv("HOMEBREW_PREFIX", "build/homebrew", 1);

    moku_engine e = { 0 };
    moku_engine_start(&e, &(moku_engine_paths){ 0 });
    const char* expected[] = {
        "analysis", "-quit-without-waiting", "-override-config", "logDir=,reportAnalysisWinratesAs=BLACK", "-model", path[9], "-config", path[6]
    };
    for (int i = 0; i < 8; i++) {
        mu_check(next_is(&e, expected[i]));
    }
    moku_engine_stop(&e);

    unsetenv("HOMEBREW_PREFIX");
    for (int i = 9; i >= 0; i--) remove(path[i]);
    mu_end();
}

int main(int argc, char** argv) {
    self = realpath(argv[0], NULL);
    if (argc > 1 && strcmp(argv[1], "analysis") == 0) {
        return fake_katago(argc, argv);
    }
    int failed = 0;
    failed += mu_run(test_talk);
    failed += mu_run(test_stopped);
    failed += mu_run(test_missing);
    failed += mu_run(test_crash);
    failed += mu_run(test_last_words);
    failed += mu_run(test_deaf);
    failed += mu_run(test_noise);
    failed += mu_run(test_two);
    failed += mu_run(test_homebrew);
    free((char*)self);
    return failed != 0;
}
