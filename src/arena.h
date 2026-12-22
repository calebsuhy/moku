// --- arena allocator ---
#ifndef MOKU_ARENA_H
#define MOKU_ARENA_H

#include <stddef.h>

#define MOKU_ARENA_BLOCK ((size_t)64 * 1024) // usable bytes in an ordinary block

typedef struct moku_arena_block moku_arena_block; // defined in arena.c

// memory handed out piece by piece and freed all at once; start with { 0 }
typedef struct moku_arena {
    moku_arena_block* head; // newest block, linked to the older ones; NULL when nothing is allocated
} moku_arena;

// size zeroed bytes aligned for any type, valid until moku_arena_free; size must be above 0
// returns NULL when out of memory
void* moku_arena_push(moku_arena* a, size_t size);

// frees everything pushed so far and leaves a empty, ready to use again
void moku_arena_free(moku_arena* a);

#endif
