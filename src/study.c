#define _XOPEN_SOURCE 700 // for localtime_r
#include "study.h"
#include "io.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define FILE_LIMIT (16L << 20)
#define HEADER "moku progress 1"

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
        if (sscanf(line, "%16llx %1d %1d %9d", &key, &solved, &step, &due) != 4 || step > MOKU_WAITS || due < 0) {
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

bool moku_study_try(moku_study* s, uint64_t key, bool right, int today, const int waits[MOKU_WAITS]) {
    moku_record* r = record(s, key);
    if (r == NULL) {
        return false;
    }
    if (!right) r->step = 1;
    else if (r->step > 0 && r->due <= today) r->step = (r->step < MOKU_WAITS) ? r->step + 1 : 0;
    else if (r->step > 0) return moku_study_solve(s, key); // it wasn't due, so it still comes back then
    r->due = (r->step > 0) ? today + waits[r->step - 1] : 0;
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

bool moku_study_drop(moku_study* s, uint64_t key) {
    moku_record* r = record(s, key);
    if (r == NULL) {
        return false;
    }
    r->solved = false; // which a puzzle that was tried never is without a step
    r->step = 0;

    return save(s);
}

bool moku_study_dropped(const moku_study* s, uint64_t key) {
    const moku_record* r = moku_study_find(s, key);
    return r != NULL && !r->solved && r->step == 0;
}

// the choice for a set is kept like a puzzle, with a key made from its name
static uint64_t set_key(const moku_book* book) {
    uint64_t hash = 0xcbf29ce484222325; // fnv
    for (const char* c = book->name; *c != '\0'; c++) hash = (hash ^ (unsigned char)*c) * 0x100000001b3;

    return hash;
}

bool moku_study_uses(const moku_study* s, const moku_book* book) {
    const moku_record* r = moku_study_find(s, set_key(book));
    for (size_t i = 0; r == NULL && i < book->n; i++) {
        if (moku_study_find(s, book->keys[i]) != NULL) return true;
    }

    return r != NULL && r->solved;
}

bool moku_study_use(moku_study* s, const moku_book* book, bool use) {
    moku_record* r = record(s, set_key(book));
    if (r == NULL) {
        return false;
    }
    r->solved = use;

    return save(s);
}

static void forget(moku_study* s, uint64_t key) {
    size_t i = place(s, key);
    if (i == s->n || s->list[i].key != key) {
        return;
    }
    s->n--;
    memmove(&s->list[i], &s->list[i + 1], (s->n - i) * sizeof(s->list[0]));
}

bool moku_study_return(moku_study* s, uint64_t key) {
    if (!moku_study_dropped(s, key)) {
        return true;
    }
    forget(s, key);

    return save(s);
}

bool moku_study_reset(moku_study* s, const moku_book* book) {
    if (book == NULL) {
        s->n = 0;
        return save(s);
    }
    forget(s, set_key(book));
    for (size_t i = 0; i < book->n; i++) forget(s, book->keys[i]);

    return save(s);
}

static bool is_due(const moku_record* r, int today) {
    return r != NULL && r->step > 0 && r->due <= today;
}

moku_waiting moku_study_waiting(const moku_study* s, const moku_books* b, int today) {
    moku_waiting w = { 0 };
    for (int i = 0; i < b->n; i++) {
        if (!moku_study_uses(s, &b->list[i])) continue;
        w.sets++;
        for (size_t k = 0; k < b->list[i].n; k++) {
            const moku_record* r = moku_study_find(s, b->list[i].keys[k]);
            w.due += is_due(r, today);
            w.new += r == NULL && b->list[i].keys[k] != 0;
        }
    }

    return w;
}

// in the order they are due, and otherwise in the order of the sets
static int compare(const void* a, const void* b) {
    const moku_pick* p = a;
    const moku_pick* q = b;
    if (p->due != q->due) return (p->due < q->due) ? -1 : 1;
    if (p->book != q->book) return (p->book < q->book) ? -1 : 1;

    return (p->at > q->at) - (p->at < q->at);
}

int moku_study_pick(const moku_study* s, const moku_books* b, const moku_study_options* o, int today, moku_pick** out) {
    size_t total = 0;
    for (int i = 0; i < b->n; i++) total += b->list[i].n;
    moku_pick* picks = malloc((total + 1) * sizeof(*picks));
    *out = picks;
    if (picks == NULL) {
        return 0;
    }

    size_t n = 0;
    size_t most = (o->puzzles > 0) ? (size_t)o->puzzles : total;
    for (int i = 0; o->again && (o->kind != MOKU_KIND_NEW || o->puzzles == 0) && i < b->n; i++) {
        if (!moku_study_uses(s, &b->list[i])) continue;
        for (size_t k = 0; k < b->list[i].n; k++) {
            const moku_record* r = moku_study_find(s, b->list[i].keys[k]);
            if (is_due(r, today)) picks[n++] = (moku_pick){ i, k, r->due };
        }
    }
    qsort(picks, n, sizeof(*picks), compare);
    if (n > most) n = most;
    if (o->puzzles == 0 || (o->again && o->kind == MOKU_KIND_MISSED)) {
        return (int)n;
    }

    // one new puzzle from each set in turn, in their order
    for (size_t round = 0, added = 1; added > 0 && n < most; round++) {
        added = 0;
        for (int i = 0; i < b->n && n < most; i++) {
            const moku_book* book = &b->list[i];
            size_t new = 0;
            size_t k = 0;
            while (k < book->n && (book->keys[k] == 0 || moku_study_find(s, book->keys[k]) != NULL || new++ < round)) k++;
            if (k == book->n || !moku_study_uses(s, book)) continue;
            picks[n++] = (moku_pick){ i, k, 0 };
            added++;
        }
    }

    return (int)n;
}

void moku_study_free(moku_study* s) {
    free(s->list);
    *s = (moku_study){ 0 };
}
