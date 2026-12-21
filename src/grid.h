// --- board grid layout ---
#ifndef MOKU_GRID_H
#define MOKU_GRID_H

#include <stdbool.h>

// where an n x n grid of lines sits inside a window, in pixels
typedef struct moku_grid {
    int n;        // lines per side
    float cell;   // distance between neighboring lines
    float x0, y0; // the top-left intersection
} moku_grid;

// layout for a w x h window: square, centered, margin pixels free on the short side; n must be at least 2
moku_grid moku_grid_make(int w, int h, int n, float margin);

// pixel x of a column and pixel y of a row, both counted from 0 at the top-left
float moku_grid_px(const moku_grid* g, int col);
float moku_grid_py(const moku_grid* g, int row);

// star point lines for an n x n board, in increasing order: 2 or 3 lines, or 0 when n < 7
int moku_grid_star_lines(int n, int* out);

// column letter for a column counted from 0 on the left (I is skipped); returns '\0' when col is not between 0 and 24
char moku_grid_col_letter(int col);

// the point nearest pixel (x, y): sets *col and *row and returns true when that point is on the board and
// (x, y) is within 0.45 cells of it; otherwise returns false and leaves *col and *row unchanged
bool moku_grid_hit(const moku_grid* g, float x, float y, int* col, int* row);

#endif
