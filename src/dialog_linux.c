#define _XOPEN_SOURCE 700 // for read
#include "dialog.h"

#include <errno.h>
#include <string.h>
#include <unistd.h>

// linux has no window of its own for this, so another program shows it: zenity comes with gnome and kdialog with kde
static void start(moku_dialog* d, const char** zenity, const char** kdialog) {
    bool ok = moku_process_start(&d->process, zenity) || moku_process_start(&d->process, kdialog);
    d->state = ok ? MOKU_DIALOG_OPEN : MOKU_DIALOG_FAILED;
    d->length = 0;
}

void moku_dialog_open(moku_dialog* d) {
    start(d, (const char*[]){ "zenity", "--file-selection", "--title=Open", NULL },
        (const char*[]){ "kdialog", "--getopenfilename", NULL });
}

void moku_dialog_save(moku_dialog* d, const char* path) {
    start(d, (const char*[]){ "zenity", "--file-selection", "--save", "--confirm-overwrite", "--title=Save as", "--filename", path, NULL },
        (const char*[]){ "kdialog", "--getsavefilename", path, NULL });
}

void moku_dialog_poll(moku_dialog* d) {
    if (d->state != MOKU_DIALOG_OPEN) {
        return;
    }
    ssize_t got = read(d->process.from, d->path + d->length, sizeof(d->path) - d->length);
    if (got < 0 && (errno == EAGAIN || errno == EINTR)) {
        return;
    }
    if (got > 0) {
        d->length += (size_t)got;
        if (d->length < sizeof(d->path)) {
            return; // there may be more
        }
    }

    // it prints the path and a line break, or nothing when it was cancelled
    moku_process_end(&d->process, 100);
    char* end = memchr(d->path, '\n', d->length);
    d->state = (end != NULL && end != d->path) ? MOKU_DIALOG_CHOSEN : MOKU_DIALOG_CLOSED;
    if (end != NULL) *end = '\0';
}

void moku_dialog_stop(moku_dialog* d) {
    if (d->state == MOKU_DIALOG_OPEN) {
        moku_process_end(&d->process, 0);
    }
    d->state = MOKU_DIALOG_CLOSED;
}
