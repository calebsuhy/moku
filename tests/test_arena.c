// --- arena tests ---
#include "../src/arena.h"
#include "miniunit.h"

#include <stdint.h>

// whether all size bytes at p equal value
static int all_bytes(const unsigned char* p, size_t size, unsigned char value) {
    for (size_t i = 0; i < size; i++) {
        if (p[i] != value) return 0;
    }
    return 1;
}

// --- small pushes ---
static int test_push(void) {
    mu_start();
    moku_arena a = { 0 };
    unsigned char* p[4];
    size_t sizes[4] = { 1, 24, 7, 500 };
    for (int i = 0; i < 4; i++) {
        p[i] = moku_arena_push(&a, sizes[i]);
        mu_check(p[i] != NULL);
        mu_check((uintptr_t)p[i] % _Alignof(max_align_t) == 0); // fits any type
        mu_check(all_bytes(p[i], sizes[i], 0));                 // zeroed
        memset(p[i], i + 1, sizes[i]);
    }
    for (int i = 0; i < 4; i++) {
        mu_check(all_bytes(p[i], sizes[i], (unsigned char)(i + 1))); // no piece overlaps another
    }
    moku_arena_free(&a);
    mu_end();
}

// --- more than one block ---
static int test_many_blocks(void) {
    mu_start();
    moku_arena a = { 0 };
    unsigned char* p[300];
    for (int i = 0; i < 300; i++) { // 300 x 1000 bytes needs several blocks
        p[i] = moku_arena_push(&a, 1000);
        mu_check(p[i] != NULL && all_bytes(p[i], 1000, 0));
        memset(p[i], i % 251, 1000);
    }
    for (int i = 0; i < 300; i++) {
        mu_check(all_bytes(p[i], 1000, (unsigned char)(i % 251))); // older blocks stay valid
    }
    moku_arena_free(&a);
    mu_end();
}

// --- a push larger than a block ---
static int test_large_push(void) {
    mu_start();
    moku_arena a = { 0 };
    size_t size = 3 * MOKU_ARENA_BLOCK;
    unsigned char* small = moku_arena_push(&a, 100);
    unsigned char* large = moku_arena_push(&a, size);
    mu_check(small != NULL && large != NULL);
    memset(large, 9, size); // the sanitizer stops the test if the block is too small
    mu_check(all_bytes(small, 100, 0));
    moku_arena_free(&a);
    mu_end();
}

// --- free and reuse ---
static int test_free(void) {
    mu_start();
    moku_arena a = { 0 };
    moku_arena_free(&a); // an empty arena is fine to free
    memset(moku_arena_push(&a, 100), 5, 100);
    moku_arena_free(&a);
    mu_check(a.head == NULL);
    unsigned char* p = moku_arena_push(&a, 100); // usable again
    mu_check(p != NULL && all_bytes(p, 100, 0));
    moku_arena_free(&a);
    moku_arena_free(&a); // freeing twice is harmless
    mu_end();
}

int main(void) {
    int failed = 0;
    failed += mu_run(test_push);
    failed += mu_run(test_many_blocks);
    failed += mu_run(test_large_push);
    failed += mu_run(test_free);
    return failed != 0;
}
