#include "arena.h"
#include <stdlib.h>

struct moku_arena_block {
    moku_arena_block* next;
    size_t size; // usable bytes in data
    size_t used; // bytes of data handed out so far
    _Alignas(max_align_t) unsigned char data[];
};

void* moku_arena_push(moku_arena* a, size_t size) {
    // rounding size for alignment purposes
    size_t align = _Alignof(max_align_t);
    size = (size + align - 1) / align * align;

    if (a->head == NULL || a->head->size - a->head->used < size) {
        size_t capacity = (size > MOKU_ARENA_BLOCK) ? size : MOKU_ARENA_BLOCK;
        moku_arena_block* b = calloc(1, sizeof(*b) + capacity);
        if (b == NULL) {
            return NULL; // out of memory
        }
        b->next = a->head;
        b->size = capacity;
        a->head = b;
    }

    void* address = a->head->data + a->head->used; // first unused byte
    a->head->used += size;
    
    return address;
}

void moku_arena_free(moku_arena* a) {
    while (a->head != NULL) {
        moku_arena_block* next = a->head->next;
        free(a->head);
        a->head = next;
    }
}

