#define _XOPEN_SOURCE 700 // for the posix functions below
#include "process.h"

#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern char** environ; // no header declares it

// opens a pipe that the program does not inherit; otherwise it would hold its own input open and never see it close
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

    // moku ignores SIGPIPE, and the program would inherit that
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

bool moku_process_start(moku_process* p, const char** args) {
    int to[2];
    int from[2];
    if (!open_pipe(to)) {
        return false;
    }
    if (!open_pipe(from)) {
        close(to[0]);
        close(to[1]);
        return false;
    }
    int error = spawn(&p->pid, args, to[0], from[1]);
    close(to[0]);
    close(from[1]);
    if (error != 0) {
        close(to[1]);
        close(from[0]);
        p->pid = 0;
        return false;
    }

    signal(SIGPIPE, SIG_IGN); // writing to a program that quit is an error to handle, not a reason to die
    fcntl(to[1], F_SETFL, O_NONBLOCK);
    fcntl(from[0], F_SETFL, O_NONBLOCK);
    p->to = to[1];
    p->from = from[0];

    return true;
}

void moku_process_end(moku_process* p, int ms) {
    close(p->to);
    close(p->from);
    long end = now_ms() + ms; // counting the sleeps instead would take too long, since a mac stretches them
    while (waitpid(p->pid, NULL, WNOHANG) == 0) {
        if (now_ms() >= end) {
            kill(p->pid, SIGKILL);
            waitpid(p->pid, NULL, 0);
            break;
        }
        nanosleep(&(struct timespec){ .tv_nsec = 1000000 }, NULL);
    }
    p->pid = 0;
}
