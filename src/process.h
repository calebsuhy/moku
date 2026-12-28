// runs another program with pipes to its input and from its output
#ifndef MOKU_PROCESS_H
#define MOKU_PROCESS_H

#include <stdbool.h>
#include <sys/types.h>

typedef struct moku_process {
    pid_t pid; // 0 when nothing is running
    int to;    // pipe into its stdin
    int from;  // pipe out of its stdout; neither pipe ever waits
} moku_process;

// runs args, which ends with NULL; returns false when it can't be started
bool moku_process_start(moku_process* p, const char** args);

// closes the pipes and waits for the program to quit; kills it if it is still running after ms milliseconds
void moku_process_end(moku_process* p, int ms);

#endif
