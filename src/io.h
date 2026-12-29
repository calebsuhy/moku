// whole files at once
#ifndef MOKU_IO_H
#define MOKU_IO_H

#include <stdbool.h>
#include <stdio.h>

// the file at path as a string the caller frees, or NULL when it can't be read or is larger than limit bytes
char* moku_io_read(const char* path, long limit);

// has write put what in a new file, and then replaces the one at path with it, so that is never half written
// returns false and leaves the old file alone when anything fails
bool moku_io_replace(const char* path, void (*write)(const void* what, FILE* file), const void* what);

// makes the folders that the file at path goes in
void moku_io_make_folders(const char* path);

#endif
