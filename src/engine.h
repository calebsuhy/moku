// runs katago in the background and trades lines of text with it
#ifndef MOKU_ENGINE_H
#define MOKU_ENGINE_H

#include <stdbool.h>
#include <stddef.h>
#include <sys/types.h>

typedef enum moku_engine_state {
    MOKU_ENGINE_STOPPED,  // not started, or it quit
    MOKU_ENGINE_MISSING,  // katago could not be found
    MOKU_ENGINE_STARTING, // loading its network
    MOKU_ENGINE_READY     // answering
} moku_engine_state;

// where katago and its files are; NULL means where homebrew puts them
typedef struct moku_engine_paths {
    const char* katago;
    const char* model;
    const char* config;
} moku_engine_paths;

// start with { 0 }
typedef struct moku_engine {
    moku_engine_state state;
    pid_t pid;      // 0 when nothing is running
    int to;         // pipe into katago's stdin
    int from;       // pipe out of its stdout
    char* received; // text from katago, starting with lines that were already taken
    size_t n_received;
    size_t n_taken;
    bool skipping;  // whether to drop everything up to the next line break
    char* queue;    // text waiting to be sent
    size_t n_queue;
} moku_engine;

// starts katago, stopping it first if it is running; e->state says how it went
void moku_engine_start(moku_engine* e, const moku_engine_paths* paths);

// stops katago and frees everything; takes at most about a second
void moku_engine_stop(moku_engine* e);

// moves text to and from katago without waiting for it; call once per frame
void moku_engine_poll(moku_engine* e);

// queues one line, given without its line break; false when it was not accepted
bool moku_engine_send(moku_engine* e, const char* line);

// takes the next whole line from katago, or NULL; valid until the next poll, start, or stop
const char* moku_engine_line(moku_engine* e);

#endif
