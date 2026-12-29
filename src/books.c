#define _XOPEN_SOURCE 700 // for opendir and strcasecmp
#include "books.h"
#include "io.h"
#include "puzzle.h"
#include "sgf.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#define FILE_LIMIT (64L << 20)
#define PATH_SIZE (MOKU_PATH_MAX + MOKU_NAME_MAX + 8)

// compares names so that 2 comes before 10
static int compare(const char* a, const char* b) {
    while (*a != '\0' && *b != '\0') {
        if (isdigit((unsigned char)*a) && isdigit((unsigned char)*b)) {
            while (*a == '0') a++;
            while (*b == '0') b++;
            size_t n = strspn(a, "0123456789");
            size_t m = strspn(b, "0123456789");
            int order = (n != m) ? ((n < m) ? -1 : 1) : strncmp(a, b, n);
            if (order != 0) {
                return order;
            }
            a += n;
            b += m;
            continue;
        }
        int order = tolower((unsigned char)*a) - tolower((unsigned char)*b);
        if (order != 0) {
            return order;
        }
        a++;
        b++;
    }

    return (*a != '\0') - (*b != '\0');
}

static int compare_books(const void* a, const void* b) {
    return compare(((const moku_book*)a)->name, ((const moku_book*)b)->name);
}

// fills list with the names of the game files in a folder, sorted and without their ending, which the caller frees
static int list_files(const char* folder, moku_book** list) {
    *list = NULL;
    int n = 0;
    DIR* dir = opendir(folder);
    for (struct dirent* entry; dir != NULL && (entry = readdir(dir)) != NULL;) {
        size_t length = strlen(entry->d_name);
        if (length <= 4 || length - 4 >= MOKU_NAME_MAX || entry->d_name[0] == '.' || strcasecmp(entry->d_name + length - 4, ".sgf") != 0) {
            continue;
        }
        moku_book* more = realloc(*list, ((size_t)n + 1) * sizeof(*more));
        if (more == NULL) {
            break;
        }
        *list = more;
        (*list)[n] = (moku_book){ 0 };
        memcpy((*list)[n++].name, entry->d_name, length - 4);
    }
    if (dir != NULL) closedir(dir);
    if (n > 0) qsort(*list, (size_t)n, sizeof(**list), compare_books);

    return n;
}

// where the file called name is in folder, or would be; its ending may be in capitals
static void find_file(char out[PATH_SIZE], const char* folder, const char* name) {
    snprintf(out, PATH_SIZE, "%s/%s.SGF", folder, name);
    if (access(out, F_OK) != 0) snprintf(out, PATH_SIZE, "%s/%s.sgf", folder, name);
}

// the contents of a file in folder, or NULL
static char* read_file(const char* folder, const char* name) {
    char path[PATH_SIZE];
    find_file(path, folder, name);

    return moku_io_read(path, FILE_LIMIT);
}

static void close_book(moku_books* b) {
    free(b->text);
    free(b->starts);
    b->text = NULL;
    b->starts = NULL;
    b->open = -1;
}

static void close_all(moku_books* b) {
    close_book(b);
    for (int i = 0; i < b->n; i++) free(b->list[i].keys);
    free(b->list);
    b->list = NULL;
    b->n = 0;
}

// counts the puzzles in the open set and finds their keys; false when out of memory
static bool find_keys(moku_books* b) {
    moku_book* book = &b->list[b->open];
    if (book->keys != NULL) {
        return true;
    }
    book->keys = calloc(book->n, sizeof(book->keys[0]));
    for (size_t i = 0; book->keys != NULL && i < book->n; i++) {
        moku_puzzle p;
        if (!moku_puzzle_open(&p, moku_books_puzzle(b, i))) {
            continue;
        }
        book->keys[i] = moku_puzzle_key(&p);
        moku_puzzle_close(&p);
    }

    return book->keys != NULL;
}

void moku_books_find(moku_books* b, const char* settings) {
    close_all(b);
    const char* slash = strrchr(settings, '/');
    int length = (slash != NULL) ? snprintf(b->folder, sizeof(b->folder), "%.*s/puzzles", (int)(slash - settings), settings) : 0;
    if (length <= 0 || (size_t)length >= sizeof(b->folder)) {
        b->folder[0] = '\0';
        return;
    }
    b->n = list_files(b->folder, &b->list);
    int kept = 0;
    for (int i = 0; i < b->n; i++) {
        if (moku_books_open(b, i)) b->list[kept++] = b->list[i]; // leave out the ones that can't be read
    }
    b->n = kept;
    close_book(b);
}

// a text that grows
typedef struct growing {
    char* text;
    size_t length;
} growing;

// adds a copy of the puzzles in text that can be played; false when out of memory
static bool add_puzzles(growing* g, const char* text) {
    size_t n = moku_sgf_games(text, NULL, 0);
    size_t* starts = malloc((n + 1) * sizeof(*starts));
    char* more = realloc(g->text, g->length + strlen(text) + n + 1); // with a line break after each
    if (more != NULL) g->text = more;
    if (starts == NULL || more == NULL) {
        free(starts);
        return false;
    }
    moku_sgf_games(text, starts, n);
    starts[n] = strlen(text);
    for (size_t i = 0; i < n; i++) {
        moku_puzzle puzzle;
        if (!moku_puzzle_open(&puzzle, text + starts[i])) {
            continue;
        }
        moku_puzzle_close(&puzzle);
        size_t length = starts[i + 1] - starts[i];
        while (length > 0 && text[starts[i] + length - 1] != ')') length--; // leave out what is between two games
        memcpy(g->text + g->length, text + starts[i], length);
        g->length += length;
        g->text[g->length++] = '\n';
    }
    free(starts);

    return true;
}

static void write_text(const void* what, FILE* file) {
    const growing* g = what;
    fwrite(g->text, 1, g->length, file);
}

int moku_books_named(const moku_books* b, const char* name) {
    int i = 0;
    while (i < b->n && strcasecmp(b->list[i].name, name) != 0) i++;

    return (i < b->n) ? i : -1;
}

bool moku_books_add(moku_books* b, const char* path) {
    // the name is the last part, without the ending
    size_t end = strlen(path);
    while (end > 1 && path[end - 1] == '/') end--;
    size_t from = end;
    while (from > 0 && path[from - 1] != '/') from--;
    struct stat info;
    bool folder = stat(path, &info) == 0 && S_ISDIR(info.st_mode);
    if (!folder && end - from > 4 && strncasecmp(path + end - 4, ".sgf", 4) == 0) end -= 4;
    char name[MOKU_NAME_MAX];
    snprintf(name, sizeof(name), "%.*s", (int)(end - from), path + from);
    if (moku_books_named(b, name) >= 0) {
        snprintf(b->message, sizeof(b->message), "You already have a set called %s", name);
        return false;
    }

    growing all = { 0 };
    bool ok = b->folder[0] != '\0';
    if (folder) {
        moku_book* files;
        int n = list_files(path, &files);
        for (int i = 0; ok && i < n; i++) {
            char* text = read_file(path, files[i].name);
            ok = text == NULL || add_puzzles(&all, text);
            free(text);
        }
        free(files);
    }
    else {
        char* text = moku_io_read(path, FILE_LIMIT);
        ok = ok && (text == NULL || add_puzzles(&all, text));
        free(text);
    }
    if (ok && all.length == 0) {
        snprintf(b->message, sizeof(b->message), "There are no puzzles in %s", name);
        free(all.text);
        return false;
    }
    char to[PATH_SIZE];
    snprintf(to, sizeof(to), "%s/%s.sgf", b->folder, name);
    if (ok) moku_io_make_folders(to);
    ok = ok && moku_io_replace(to, write_text, &all);
    free(all.text);
    snprintf(b->message, sizeof(b->message), ok ? "Added %s" : "Can't add %s", name);

    return ok;
}

bool moku_books_append(moku_books* b, const char* name, const char* text) {
    int i = moku_books_named(b, name);
    if (i >= 0) name = b->list[i].name;
    if (name[0] == '\0' || name[0] == '.' || strlen(name) >= MOKU_NAME_MAX - 4 || strpbrk(name, "/\\:") != NULL) {
        return false;
    }
    char path[PATH_SIZE];
    find_file(path, b->folder, name);
    bool there = access(path, F_OK) == 0;
    char* old = there ? moku_io_read(path, FILE_LIMIT) : NULL;
    growing all = { 0 };
    bool ok = b->folder[0] != '\0' && (!there || (old != NULL && add_puzzles(&all, old))) && add_puzzles(&all, text);
    free(old);
    if (ok) moku_io_make_folders(path);
    ok = ok && moku_io_replace(path, write_text, &all);
    free(all.text);

    return ok;
}

bool moku_books_cut(moku_books* b, size_t i) {
    int open = b->open;
    if (open == -1 || i >= b->list[open].n) {
        return false;
    }
    if (b->list[open].n == 1) {
        return moku_books_remove(b, open);
    }
    size_t from = b->starts[i];
    size_t to = (i + 1 < b->list[open].n) ? b->starts[i + 1] : strlen(b->text);
    size_t length = strlen(b->text) - (to - from);
    memmove(b->text + from, b->text + to, length - from);
    char path[PATH_SIZE];
    find_file(path, b->folder, b->list[open].name);
    bool ok = moku_io_replace(path, write_text, &(growing){ b->text, length });
    if (!ok) snprintf(b->message, sizeof(b->message), "Can't change %s", b->list[open].name);

    return moku_books_open(b, open) && ok;
}

bool moku_books_remove(moku_books* b, int i) {
    char path[PATH_SIZE];
    find_file(path, b->folder, b->list[i].name);
    if (remove(path) != 0 && access(path, F_OK) == 0) {
        snprintf(b->message, sizeof(b->message), "Can't remove %s", b->list[i].name);
        return false;
    }
    snprintf(b->message, sizeof(b->message), "Removed %s", b->list[i].name);
    close_book(b);
    free(b->list[i].keys);
    b->n--;
    memmove(&b->list[i], &b->list[i + 1], (size_t)(b->n - i) * sizeof(b->list[0]));

    return true;
}

bool moku_books_open(moku_books* b, int i) {
    close_book(b);
    if (i < 0 || i >= b->n) {
        return false;
    }
    b->text = read_file(b->folder, b->list[i].name);
    size_t n = (b->text != NULL) ? moku_sgf_games(b->text, NULL, 0) : 0;
    b->starts = malloc((n + 1) * sizeof(*b->starts));
    if (n == 0 || b->starts == NULL) {
        close_book(b);
        return false;
    }
    moku_sgf_games(b->text, b->starts, n);
    b->open = i;
    if (b->list[i].n != n) { // it is new, or the file changed
        free(b->list[i].keys);
        b->list[i].keys = NULL;
        b->list[i].n = n;
    }
    if (!find_keys(b)) {
        b->list[i].n = 0;
        close_book(b);
        return false;
    }

    return true;
}

bool moku_books_has(const moku_books* b, uint64_t key) {
    for (int i = 0; i < b->n; i++) {
        for (size_t k = 0; k < b->list[i].n; k++) {
            if (b->list[i].keys[k] == key) return true;
        }
    }

    return false;
}

const char* moku_books_puzzle(const moku_books* b, size_t i) {
    return b->text + b->starts[i];
}

void moku_books_free(moku_books* b) {
    close_all(b);
    *b = (moku_books){ .open = -1 };
}
