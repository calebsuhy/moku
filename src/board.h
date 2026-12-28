// --- board model and rules ---
#ifndef MOKU_BOARD_H
#define MOKU_BOARD_H

#include <stdbool.h>
#include <stdint.h>

#define MOKU_BOARD_MAX 19                                               // largest board side
#define MOKU_BOARD_CELLS ((MOKU_BOARD_MAX + 2) * (MOKU_BOARD_MAX + 2)) // padded cells on the largest board
#define MOKU_NO_POINT (-1)                                              // no point, for an empty ko point

// what a cell holds
enum { MOKU_EMPTY, MOKU_BLACK, MOKU_WHITE, MOKU_BORDER };

// an n x n position stored with a ring of border cells, so a neighbor lookup never leaves the array
typedef struct moku_board {
    int n;                           // lines per side, 2 to MOKU_BOARD_MAX
    int stride;                      // n + 2: cells per padded row
    uint8_t cells[MOKU_BOARD_CELLS]; // the first stride * stride hold the board and its border ring
    int to_move;                     // MOKU_BLACK or MOKU_WHITE
    int ko_point;                    // point the next move may not take, or MOKU_NO_POINT
    int captures[3];                 // stones taken by each color, indexed by MOKU_BLACK and MOKU_WHITE
    uint64_t hash;                   // Zobrist hash of the stones on the board; 0 when it is empty
} moku_board;

// the other player
static inline int moku_board_opponent(int color) {
    return (color == MOKU_BLACK) ? MOKU_WHITE : MOKU_BLACK;
}

// empty n x n board with black to move; n must be between 2 and MOKU_BOARD_MAX
void moku_board_init(moku_board* b, int n);

// cell index of a point, with col and row counted from 0 at the top-left like moku_grid
int moku_board_point(const moku_board* b, int col, int row);

// fills stones with the group at p and returns its liberties, each empty point counted once; p must hold a stone
int moku_board_group(const moku_board* b, int p, int stones[static MOKU_BOARD_CELLS], int* n_stones);

// plays color at p, removes what it captures and gives the move to the opponent; returns false and leaves b
// unchanged when p is off the board, occupied, the ko point, or suicide
bool moku_board_play(moku_board* b, int color, int p);

// whether moku_board_play would accept the move, without changing b
bool moku_board_legal(const moku_board* b, int color, int p);

// the side to move passes: clears the ko point and gives the move to the opponent
void moku_board_pass(moku_board* b);

// puts color, or MOKU_EMPTY, on the cell p, replacing what was there, and clears the ko point; nothing is captured
// and the turn does not change; p must be on the board
void moku_board_set(moku_board* b, int p, int color);

#endif
