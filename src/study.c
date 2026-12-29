#define _XOPEN_SOURCE 700 // for localtime_r
#include "study.h"
#include "io.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define FILE_LIMIT (16L << 20)
#define HEADER "moku progress 1"

static const int days[] = { 1, 3, 7, 14, 30 }; // until a missed puzzle comes back, each time it is right
#define STEPS (int)(sizeof(days) / sizeof(days[0]))

int moku_study_today(void) {
    time_t now = time(NULL);
    struct tm t;
    if (localtime_r(&now, &t) == NULL) {
        return 0;
    }
    // counted with years that start in march, so a leap day comes last
    int year = t.tm_year + 1900 - (t.tm_mon < 2);
    int month = (t.tm_mon + 10) % 12;

    return 365 * year + year / 4 - year / 100 + year / 400 + (153 * month + 2) / 5 + t.tm_mday;
}

// where the record for key is, or belongs
static size_t place(const moku_study* s, uint64_t key) {
    size_t from = 0;
    size_t to = s->n;
    while (from < to) {
        size_t middle = (from + to) / 2;
        if (s->list[middle].key < key) from = middle + 1;
        else to = middle;
    }

    return from;
}

const moku_record* moku_study_find(const moku_study* s, uint64_t key) {
    size_t i = place(s, key);
    return (i < s->n && s->list[i].key == key) ? &s->list[i] : NULL;
}

// the record for key, which is a new one when there is none, or NULL when out of memory
static moku_record* record(moku_study* s, uint64_t key) {
    size_t i = place(s, key);
    if (i < s->n && s->list[i].key == key) {
        return &s->list[i];
    }
    if ((s->n & (s->n - 1)) == 0) { // room doubles at each power of two
        moku_record* more = realloc(s->list, ((s->n > 0) ? 2 * s->n : 1) * sizeof(*more));
        if (more == NULL) {
            return NULL;
        }
        s->list = more;
    }
    memmove(&s->list[i + 1], &s->list[i], (s->n - i) * sizeof(s->list[0]));
    s->list[i] = (moku_record){ .key = key };
    s->n++;

    return &s->list[i];
}

void moku_study_load(moku_study* s, const char* settings) {
    moku_study_free(s);
    const char* slash = strrchr(settings, '/');
    int length = (slash != NULL) ? snprintf(s->path, sizeof(s->path), "%.*s/progress.txt", (int)(slash - settings), settings) : 0;
    if (length <= 0 || (size_t)length >= sizeof(s->path)) {
        s->path[0] = '\0';
        return;
    }
    char* text = moku_io_read(s->path, FILE_LIMIT);
    char* line = (text != NULL && strncmp(text, HEADER, strlen(HEADER)) == 0) ? text + strlen(HEADER) : NULL;
    for (char* end; line != NULL && (end = strchr(line, '\n')) != NULL; line = end + 1) {
        *end = '\0';
        unsigned long long key;
        int solved, step, due;
        if (sscanf(line, "%16llx %1d %1d %9d", &key, &solved, &step, &due) != 4 || step > STEPS || due < 0) {
            continue;
        }
        moku_record* r = record(s, key);
        if (r != NULL) *r = (moku_record){ key, solved == 1, step, due };
    }
    free(text);
}

static void write_records(const void* what, FILE* file) {
    const moku_study* s = what;
    fprintf(file, HEADER "\n");
    for (size_t i = 0; i < s->n; i++) {
        const moku_record* r = &s->list[i];
        fprintf(file, "%016llx %d %d %d\n", (unsigned long long)r->key, r->solved, r->step, r->due);
    }
}

static bool save(const moku_study* s) {
    if (s->path[0] == '\0') {
        return false;
    }
    moku_io_make_folders(s->path);

    return moku_io_replace(s->path, write_records, s);
}

bool moku_study_try(moku_study* s, uint64_t key, bool right, int today) {
    moku_record* r = record(s, key);
    if (r == NULL) {
        return false;
    }
    if (!right) r->step = 1;
    else if (r->step > 0 && r->due <= today) r->step = (r->step < STEPS) ? r->step + 1 : 0;
    else if (r->step > 0) return moku_study_solve(s, key); // it wasn't due, so it still comes back then
    r->due = (r->step > 0) ? today + days[r->step - 1] : 0;
    r->solved = r->solved || right;

    return save(s);
}

bool moku_study_solve(moku_study* s, uint64_t key) {
    moku_record* r = record(s, key);
    if (r == NULL || r->solved) {
        return r != NULL;
    }
    r->solved = true;

    return save(s);
}

// adds a puzzle in the order they are due, dropping the last one when there are too many
static int add_due(moku_pick out[MOKU_PRACTICE], int n, moku_pick pick) {
    int at = n;
    while (at > 0 && out[at - 1].due > pick.due) at--;
    if (at == MOKU_PRACTICE) {
        return n;
    }
    if (n < MOKU_PRACTICE) n++;
    memmove(&out[at + 1], &out[at], (size_t)(n - 1 - at) * sizeof(out[0]));
    out[at] = pick;

    return n;
}

int moku_study_pick(const moku_study* s, const moku_books* b, int today, moku_pick out[MOKU_PRACTICE]) {
    int n = 0;
    for (int i = 0; i < b->n; i++) {
        for (size_t k = 0; k < b->list[i].n; k++) {
            const moku_record* r = moku_study_find(s, b->list[i].keys[k]);
            if (r != NULL && r->step > 0 && r->due <= today) n = add_due(out, n, (moku_pick){ i, k, r->due });
        }
    }

    // one new puzzle from each set in turn, in their order
    for (size_t round = 0, added = 1; added > 0 && n < MOKU_PRACTICE; round++) {
        added = 0;
        for (int i = 0; i < b->n && n < MOKU_PRACTICE; i++) {
            size_t new = 0;
            size_t k = 0;
            while (k < b->list[i].n && (b->list[i].keys[k] == 0 || moku_study_find(s, b->list[i].keys[k]) != NULL || new++ < round)) k++;
            if (k == b->list[i].n) continue;
            bool started = false;
            for (size_t j = 0; j < b->list[i].n && !started; j++) started = moku_study_find(s, b->list[i].keys[j]) != NULL;
            if (!started) continue;
            out[n++] = (moku_pick){ i, k, 0 };
            added++;
        }
    }

    return n;
}

void moku_study_free(moku_study* s) {
    free(s->list);
    *s = (moku_study){ 0 };
}
