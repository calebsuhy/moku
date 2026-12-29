#define _XOPEN_SOURCE 700 // for mkdir
#include "io.h"

#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

char* moku_io_read(const char* path, long limit) {
    FILE* file = fopen(path, "rb");
    if (file == NULL) {
        return NULL;
    }
    char* text = NULL;
    if (fseek(file, 0, SEEK_END) == 0) {
        long size = ftell(file); // a folder can say it is as large as a file can get
        rewind(file);
        if (size >= 0 && size <= limit) {
            text = malloc((size_t)size + 1);
        }
        if (text != NULL) {
            size_t got = fread(text, 1, (size_t)size, file);
            text[got] = '\0';
        }
        if (ferror(file)) {
            free(text);
            text = NULL;
        }
    }
    fclose(file);

    return text;
}

bool moku_io_replace(const char* path, void (*write)(const void* what, FILE* file), const void* what) {
    size_t size = strlen(path) + sizeof(".tmp");
    char* temp = malloc(size);
    if (temp == NULL) {
        return false;
    }
    snprintf(temp, size, "%s.tmp", path);

    FILE* file = fopen(temp, "wb");
    bool ok = (file != NULL);
    if (ok) {
        write(what, file);
        ok = !ferror(file);
        ok = (fclose(file) == 0) && ok; // a full disk may only show up here
        ok = ok && rename(temp, path) == 0;
        if (!ok) {
            remove(temp);
        }
    }
    free(temp);

    return ok;
}

void moku_io_make_folders(const char* path) {
    size_t size = strlen(path) + 1;
    char* folder = malloc(size);
    if (folder == NULL) {
        return;
    }
    memcpy(folder, path, size);
    for (char* slash = strchr(folder + 1, '/'); slash != NULL; slash = strchr(slash + 1, '/')) {
        *slash = '\0';
        mkdir(folder, 0755); // fails when it is there already, and any other problem shows up when the file is opened
        *slash = '/';
    }
    free(folder);
}
