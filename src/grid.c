#include "grid.h"

moku_grid moku_grid_make(int w, int h, int n, float margin) {
    int side = (w < h) ? w : h;
    float span = side - 2 * margin;
    float cell = span / (n - 1);
    moku_grid g = {
        .n = n,
        .cell = cell,
        .x0 = (w - span) / 2,
        .y0 = (h - span) / 2
    };

    return g;
}

float moku_grid_px(const moku_grid* g, int col) {
    return g->x0 + (col * g->cell);
}

float moku_grid_py(const moku_grid* g, int row) {
    return g->y0 + (row * g->cell);
}

int moku_grid_star_lines(int n, int* out) {
    if (n < 7) {
        return 0;
    }

    int offset = (n >= 13) ? 3 : 2;
    int count = 0;
    out[count++] = offset;
    if (n % 2 == 1 && n != 7) { // 7x7 gets corner points only
        out[count++] = (n - 1) / 2;
    }
    out[count++] = n - 1 - offset;

    return count;
}

char moku_grid_col_letter(int col) {
    if (col < 0 || col > 24) {
        return 0;
    }

    int offset = 0;
    if (col > 7) {
        offset = 1;
    }

    return 'A' + col + offset;
}

