#define _XOPEN_SOURCE 700 // for glob
#include "engine.h"

#include <errno.h>
#include <glob.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define RECEIVE_LIMIT ((size_t)4 * 1024 * 1024) // longest line kept; an ordinary reply is under 100 kB
#define QUEUE_LIMIT ((size_t)1024 * 1024)
#define POLL_LIMIT ((size_t)1024 * 1024) // most bytes read per poll, so a flood can't hold up a frame
#define QUIT_MS 1000 // how long katago gets to quit before it is killed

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

void moku_engine_start(moku_engine* e, const moku_engine_paths* paths) {
    moku_engine_stop(e);

    char found[3][1024];
    const char* katago = (paths->katago != NULL) ? paths->katago : find(found[0], "bin/katago");
    const char* model = (paths->model != NULL) ? paths->model : find(found[1], "share/katago/kata1-*.bin.gz");
    const char* config = (paths->config != NULL) ? paths->config : find(found[2], "share/katago/configs/analysis_example.cfg");

    // the example config writes a log file per run, so that is turned off; moku expects every number from black's side
    const char* args[12] = { (katago != NULL) ? katago : "katago", "analysis", "-quit-without-waiting", "-override-config", "logDir=,reportAnalysisWinratesAs=BLACK" };
    int n = 5;
    if (model != NULL) {
        args[n++] = "-model";
        args[n++] = model;
    }
    if (config != NULL) {
        args[n++] = "-config";
        args[n++] = config;
    }
    if (paths->human != NULL) {
        args[n++] = "-human-model";
        args[n++] = paths->human;
    }

    e->received = malloc(RECEIVE_LIMIT + QUEUE_LIMIT);
    if (e->received == NULL) {
        return;
    }
    e->queue = e->received + RECEIVE_LIMIT;

    if (!moku_process_start(&e->process, args)) {
        e->state = MOKU_ENGINE_MISSING;
        return;
    }
    e->state = MOKU_ENGINE_STARTING;
    moku_engine_send(e, "{\"id\":\"moku\",\"action\":\"query_version\"}"); // answered once the network has loaded
}

void moku_engine_stop(moku_engine* e) {
    if (e->process.pid != 0) {
        moku_process_end(&e->process, QUIT_MS);
    }
    free(e->received); // the queue is part of the same block
    *e = (moku_engine){ 0 };
}

void moku_engine_poll(moku_engine* e) {
    if (e->process.pid == 0) {
        return;
    }

    if (e->n_queue > 0) {
        ssize_t sent = write(e->process.to, e->queue, e->n_queue);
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
        ssize_t got = read(e->process.from, e->received + e->n_received, RECEIVE_LIMIT - e->n_received);
        if (got < 0 && (errno == EAGAIN || errno == EINTR)) {
            break; // nothing more for now
        }
        if (got <= 0) {
            moku_process_end(&e->process, 0); // it closed its output, so it quit or is no use
            e->state = MOKU_ENGINE_STOPPED;
            break;
        }
        e->n_received += (size_t)got;
        total += (size_t)got;
    }
}

bool moku_engine_send(moku_engine* e, const char* line) {
    size_t length = strlen(line);
    if (e->process.pid == 0 || length >= QUEUE_LIMIT - e->n_queue) {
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
