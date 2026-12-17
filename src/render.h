// --- board drawing ---
#ifndef MOKU_RENDER_H
#define MOKU_RENDER_H

#include "grid.h"

// loads the label font; call once after InitWindow
void moku_render_init(void);

// frees what moku_render_init loaded; call once before CloseWindow
void moku_render_shutdown(void);

// draws the board, grid lines, star points and coordinate labels for g
void moku_render_board(const moku_grid* g);

#endif
