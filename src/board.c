#include "board.h"
#include <string.h>

// zobrist table
static uint64_t zobrist[MOKU_BOARD_CELLS][2];
static bool zobrist_ready;

// splitmix64 by sebastiano vigna (prng.di.unimi.it/splitmix64.c), state passed in so callers keep their own
static uint64_t splitmix64(uint64_t* x) {
    uint64_t z = (*x += 0x9e3779b97f4a7c15);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9;
    z = (z ^ (z >> 27)) * 0x94d049bb133111eb;
    return z ^ (z >> 31);
}

// fills the table once from a fixed seed so hashes match between runs
static void zobrist_fill(void) {
    uint64_t seed = 78; // divine move
    for (int p = 0; p < MOKU_BOARD_CELLS; p++) {
        zobrist[p][MOKU_BLACK - 1] = splitmix64(&seed);
        zobrist[p][MOKU_WHITE - 1] = splitmix64(&seed);
    }

    zobrist_ready = true;
}

// table entry for a stone of color on cell p
static uint64_t zkey(int p, int color) {
    return zobrist[p][color - 1];
}

int moku_board_point(const moku_board* b, int col, int row) {
    return (row + 1) * b->stride + (col + 1);
}

void moku_board_init(moku_board* b, int n) {
    *b = (moku_board){
        .n = n,
        .stride = n + 2,
        .to_move = MOKU_BLACK,
        .ko_point = MOKU_NO_POINT
    };

    memset(b->cells, MOKU_BORDER, MOKU_BOARD_CELLS);
    for (int row = 0; row < n; row++) {
        for (int col = 0; col < n; col++) {
            b->cells[moku_board_point(b, col, row)] = MOKU_EMPTY;
        }
    }
    
    if (!zobrist_ready) {
        zobrist_fill();
    }
}

int moku_board_group(const moku_board* b, int p, int stones[static MOKU_BOARD_CELLS], int* n_stones) {
    bool seen[MOKU_BOARD_CELLS] = { false };
    int color = b->cells[p];
    int stride = b->stride;
    int count = 1;
    int libs = 0;
    int read = 0;
    int offsets[4] = { -stride, stride, -1, 1 }; // up, down, left, right
    stones[0] = p;
    seen[p] = true;
    
    while (read < count) {
        int stone = stones[read];
        for (int i = 0; i < 4; i++) {
            int check = stone + offsets[i];
            if (seen[check]) {
                continue;
            }

            if (b->cells[check] == color) {
                stones[count] = check;
                seen[check] = true;
                count++;
            }
            else if (b->cells[check] == MOKU_EMPTY) {
                seen[check] = true;
                libs++;
            }
        }

        read++;
    }
    
    *n_stones = count;
    return libs;
}

bool moku_board_play(moku_board* b, int color, int p) {
    // check if point is on the board
    if (p < 0 || p >= (b->stride * b->stride)) {
        return false;
    }
    
    // check if point is playable
    if (b->cells[p] != MOKU_EMPTY || p == b->ko_point) {
        return false;
    }

    // place stone and update board hash
    b->cells[p] = color;
    b->hash ^= zkey(p, color); // xor the stone's key into the existing board hash

    // check surrounding groups for captures
    int offsets[4] = { -b->stride, b->stride, -1, 1 }; // up, down, left, right
    int opp_color = moku_board_opponent(color);
    int capture_count = 0;
    int ko_point = MOKU_NO_POINT;
    for (int i = 0; i < 4; i++) {
        int check = p + offsets[i];
        int removed[MOKU_BOARD_CELLS];
        int check_count = 0;

        if (b->cells[check] == opp_color) {
            if (moku_board_group(b, check, removed, &check_count) == 0) {
                for (int j = 0; j < check_count; j++) {
                    int stone = removed[j];
                    b->hash ^= zkey(stone, opp_color); // xor it out of the hash
                    b->cells[stone] = MOKU_EMPTY; // make point empty
                    ko_point = stone;
                }

                capture_count += check_count;
            }
        }

    }

    // check for suicide
    int group[MOKU_BOARD_CELLS];
    int count;
    int libs = moku_board_group(b, p, group, &count);
    if (libs == 0) {
        b->cells[p] = MOKU_EMPTY;
        b->hash ^= zkey(p, color);

        return false;
    }

    // add the captures
    b->captures[color] += capture_count;
    
    // set the ko point
    if (capture_count == 1 && count == 1 && libs == 1) {
        b->ko_point = ko_point;
    }
    else {
        b->ko_point = MOKU_NO_POINT;
    }

    b->to_move = opp_color;

    return true;
}

bool moku_board_legal(const moku_board* b, int color, int p) {
    moku_board copy = *b;

    return moku_board_play(&copy, color, p);
}

void moku_board_pass(moku_board* b) {
    b->ko_point = MOKU_NO_POINT;
    b->to_move = moku_board_opponent(b->to_move);
}

void moku_board_set(moku_board* b, int p, int color) {
    int prev_color = b->cells[p];

    // remove old stone's hash
    if (prev_color == MOKU_BLACK || prev_color == MOKU_WHITE) {
        b->hash ^= zkey(p, prev_color);
    }

    b->cells[p] = color;
    if (color == MOKU_BLACK || color == MOKU_WHITE) {
        b->hash ^= zkey(p, color);
    }
    b->ko_point = MOKU_NO_POINT;
}
