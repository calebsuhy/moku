#define _XOPEN_SOURCE 700 // for the posix functions below
#include "engine.h"

#include <errno.h>
#include <fcntl.h>
#include <glob.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define RECEIVE_LIMIT ((size_t)4 * 1024 * 1024) // longest line kept; an ordinary reply is under 100 kB
#define QUEUE_LIMIT ((size_t)1024 * 1024)
#define POLL_LIMIT ((size_t)1024 * 1024) // most bytes read per poll, so a flood can't hold up a frame
#define QUIT_MS 1000 // how long katago gets to quit before it is killed

extern char** environ; // no header declares it

// finds a homebrew file, writing its path to out; pattern may hold a *, and the last match wins
static const char* find(char out[1024], const char* pattern) {
    const char* prefixes[] = { getenv("HOMEBREW_PREFIX"), "/opt/homebrew", "/usr/local" };
    for (int i = 0; i < 3; i++) {
        if (prefixes[i] == NULL) {
            continue;
        }
        snprintf(out, 1024, "%s/%s", prefixes[i], pattern);
        glob_t found;
        bool ok = glob(out, 0, NULL, &found) == 0;
        if (ok) {
            snprintf(out, 1024, "%s", found.gl_pathv[found.gl_pathc - 1]);
        }
        globfree(&found);
        if (ok) {
            return out;
        }
    }

    return NULL;
}

// opens a pipe that katago does not inherit; otherwise it would hold its own input open and never see it close
static bool open_pipe(int ends[2]) {
    if (pipe(ends) != 0) {
        return false;
    }
    fcntl(ends[0], F_SETFD, FD_CLOEXEC);
    fcntl(ends[1], F_SETFD, FD_CLOEXEC);

    return true;
}

// runs args with in and out as its stdin and stdout; returns 0 or an error number
static int spawn(pid_t* pid, const char** args, int in, int out) {
    posix_spawn_file_actions_t files;
    int error = posix_spawn_file_actions_init(&files);
    if (error != 0) {
        return error;
    }
    posix_spawnattr_t attr;
    error = posix_spawnattr_init(&attr);
    if (error != 0) {
        posix_spawn_file_actions_destroy(&files);
        return error;
    }

    // moku ignores SIGPIPE, and katago would inherit that
    sigset_t signals;
    sigemptyset(&signals);
    sigaddset(&signals, SIGPIPE);
    posix_spawnattr_setsigdefault(&attr, &signals);
    posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETSIGDEF);

    error = posix_spawn_file_actions_adddup2(&files, in, STDIN_FILENO);
    if (error == 0) {
        error = posix_spawn_file_actions_adddup2(&files, out, STDOUT_FILENO);
    }
    if (error == 0) {
        error = posix_spawnp(pid, args[0], &files, &attr, (char* const*)args, environ);
    }
    posix_spawnattr_destroy(&attr);
    posix_spawn_file_actions_destroy(&files);

    return error;
}

// milliseconds since some fixed time
static long now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);

    return (long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

// closes the pipes, which tells katago to quit, and kills it if it is still running after ms milliseconds
static void end_process(moku_engine* e, int ms) {
    close(e->to);
    close(e->from);
    long end = now_ms() + ms; // counting the sleeps instead would take too long, since a mac stretches them
    while (waitpid(e->pid, NULL, WNOHANG) == 0) {
        if (now_ms() >= end) {
            kill(e->pid, SIGKILL);
            waitpid(e->pid, NULL, 0);
            break;
        }
        nanosleep(&(struct timespec){ .tv_nsec = 1000000 }, NULL);
    }
    e->pid = 0;
    e->state = MOKU_ENGINE_STOPPED;
}

void moku_engine_start(moku_engine* e, const moku_engine_paths* paths) {
    moku_engine_stop(e);

    char found[3][1024];
    const char* katago = (paths->katago != NULL) ? paths->katago : find(found[0], "bin/katago");
    const char* model = (paths->model != NULL) ? paths->model : find(found[1], "share/katago/kata1-*.bin.gz");
    const char* config = (paths->config != NULL) ? paths->config : find(found[2], "share/katago/configs/analysis_example.cfg");

    // the example config writes a log file per run, so that is turned off; moku expects every number from black's side
    const char* args[10] = { (katago != NULL) ? katago : "katago", "analysis", "-quit-without-waiting", "-override-config", "logDir=,reportAnalysisWinratesAs=BLACK" };
    int n = 5;
    if (model != NULL) {
        args[n++] = "-model";
        args[n++] = model;
    }
    if (config != NULL) {
        args[n++] = "-config";
        args[n++] = config;
    }

    e->received = malloc(RECEIVE_LIMIT + QUEUE_LIMIT);
    if (e->received == NULL) {
        return;
    }
    e->queue = e->received + RECEIVE_LIMIT;

    int to[2];
    int from[2];
    if (!open_pipe(to)) {
        return;
    }
    if (!open_pipe(from)) {
        close(to[0]);
        close(to[1]);
        return;
    }
    int error = spawn(&e->pid, args, to[0], from[1]);
    close(to[0]);
    close(from[1]);
    if (error != 0) {
        close(to[1]);
        close(from[0]);
        e->pid = 0;
        e->state = MOKU_ENGINE_MISSING;
        return;
    }

    signal(SIGPIPE, SIG_IGN); // writing to a katago that quit is an error to handle, not a reason to die
    fcntl(to[1], F_SETFL, O_NONBLOCK);
    fcntl(from[0], F_SETFL, O_NONBLOCK);
    e->to = to[1];
    e->from = from[0];
    e->state = MOKU_ENGINE_STARTING;
    moku_engine_send(e, "{\"id\":\"moku\",\"action\":\"query_version\"}"); // answered once the network has loaded
}

void moku_engine_stop(moku_engine* e) {
    if (e->pid != 0) {
        end_process(e, QUIT_MS);
    }
    free(e->received); // the queue is part of the same block
    *e = (moku_engine){ 0 };
}

void moku_engine_poll(moku_engine* e) {
    if (e->pid == 0) {
        return;
    }

    if (e->n_queue > 0) {
        ssize_t sent = write(e->to, e->queue, e->n_queue);
        if (sent > 0) {
            e->n_queue -= (size_t)sent;
            memmove(e->queue, e->queue + sent, e->n_queue);
        }
    }

    // make room by dropping the lines that were taken
    e->n_received -= e->n_taken;
    memmove(e->received, e->received + e->n_taken, e->n_received);
    e->n_taken = 0;

    size_t total = 0;
    while (total < POLL_LIMIT && e->n_received < RECEIVE_LIMIT) {
        ssize_t got = read(e->from, e->received + e->n_received, RECEIVE_LIMIT - e->n_received);
        if (got < 0 && (errno == EAGAIN || errno == EINTR)) {
            break; // nothing more for now
        }
        if (got <= 0) {
            end_process(e, 0); // it closed its output, so it quit or is no use
            break;
        }
        e->n_received += (size_t)got;
        total += (size_t)got;
    }
}

bool moku_engine_send(moku_engine* e, const char* line) {
    size_t length = strlen(line);
    if (e->pid == 0 || length >= QUEUE_LIMIT - e->n_queue) {
        return false;
    }
    memcpy(e->queue + e->n_queue, line, length);
    e->n_queue += length;
    e->queue[e->n_queue++] = '\n';

    return true;
}

const char* moku_engine_line(moku_engine* e) {
    while (e->n_taken < e->n_received) {
        char* line = e->received + e->n_taken;
        char* end = memchr(line, '\n', e->n_received - e->n_taken);
        if (end == NULL) {
            break;
        }
        *end = '\0';
        e->n_taken = (size_t)(end + 1 - e->received);

        if (e->skipping) {
            e->skipping = false; // this was the end of a line that was too long
        }
        else if (strstr(line, "\"query_version\"") != NULL) {
            // the answer to our first question, unless katago has already quit
            if (e->state == MOKU_ENGINE_STARTING) e->state = MOKU_ENGINE_READY;
        }
        else {
            return line;
        }
    }

    // a full buffer with no line break in it is a line that is too long
    if (e->n_taken == 0 && e->n_received == RECEIVE_LIMIT) {
        e->n_received = 0;
        e->skipping = true;
    }

    return NULL;
}
