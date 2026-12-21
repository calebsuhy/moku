// --- board grid tests ---
#include <math.h>

#include "../src/grid.h"
#include "miniunit.h"

// equal within a thousandth of a pixel
static int feq(float a, float b) { return fabsf(a - b) < 1e-3f; }

// --- fixed layouts ---
static int test_square_window(void) {
    mu_start();
    moku_grid g = moku_grid_make(800, 800, 19, 40.0f);
    mu_check(g.n == 19);
    mu_check(feq(g.cell, 40.0f)); // (800 - 80) / 18
    mu_check(feq(g.x0, 40.0f));
    mu_check(feq(g.y0, 40.0f));
    mu_check(feq(moku_grid_px(&g, 18), 760.0f));
    mu_check(feq(moku_grid_py(&g, 18), 760.0f));
    mu_end();
}

static int test_wide_window(void) {
    mu_start();
    moku_grid g = moku_grid_make(1200, 800, 19, 40.0f);
    mu_check(feq(g.cell, 40.0f)); // height is the short side
    mu_check(feq(g.x0, 240.0f)); // (1200 - 720) / 2
    mu_check(feq(g.y0, 40.0f));
    mu_end();
}

static int test_tall_window(void) {
    mu_start();
    moku_grid g = moku_grid_make(600, 1000, 9, 50.0f);
    mu_check(feq(g.cell, 62.5f)); // (600 - 100) / 8
    mu_check(feq(g.x0, 50.0f));
    mu_check(feq(g.y0, 250.0f)); // (1000 - 500) / 2
    mu_end();
}

// --- properties over many windows ---
static int test_square_and_centered(void) {
    mu_start();
    const int sizes[] = {9, 13, 19};
    const int wins[][2] = {{640, 480}, {1280, 720}, {500, 900}, {901, 899}};
    for (int s = 0; s < 3; s++) {
        for (int k = 0; k < 4; k++) {
            int n = sizes[s], w = wins[k][0], h = wins[k][1];
            moku_grid g = moku_grid_make(w, h, n, 30.0f);
            float left = moku_grid_px(&g, 0), right = moku_grid_px(&g, n - 1);
            float top = moku_grid_py(&g, 0), bottom = moku_grid_py(&g, n - 1);
            mu_check(feq(right - left, bottom - top)); // square
            mu_check(feq(left + right, (float)w)); // centered across
            mu_check(feq(top + bottom, (float)h)); // centered down
            mu_check(left >= 30.0f - 1e-3f && top >= 30.0f - 1e-3f); // margin kept
        }
    }
    mu_end();
}

// --- star points ---
static int test_star_lines(void) {
    mu_start();
    int out[3];
    mu_check(moku_grid_star_lines(19, out) == 3 && out[0] == 3 && out[1] == 9 && out[2] == 15);
    mu_check(moku_grid_star_lines(13, out) == 3 && out[0] == 3 && out[1] == 6 && out[2] == 9);
    mu_check(moku_grid_star_lines(9, out) == 3 && out[0] == 2 && out[1] == 4 && out[2] == 6);
    mu_check(moku_grid_star_lines(10, out) == 2 && out[0] == 2 && out[1] == 7); // even: no middle line
    mu_check(moku_grid_star_lines(7, out) == 2 && out[0] == 2 && out[1] == 4); // 7x7: corners only
    mu_check(moku_grid_star_lines(6, out) == 0); // too small for star points
    mu_end();
}

// --- column letters ---
static int test_col_letters(void) {
    mu_start();
    mu_check(moku_grid_col_letter(0) == 'A');
    mu_check(moku_grid_col_letter(7) == 'H');
    mu_check(moku_grid_col_letter(8) == 'J'); // I is skipped
    mu_check(moku_grid_col_letter(18) == 'T');
    mu_check(moku_grid_col_letter(24) == 'Z'); // last column with a letter
    mu_check(moku_grid_col_letter(25) == '\0');
    mu_check(moku_grid_col_letter(-1) == '\0');
    mu_end();
}

// --- hit testing ---
static int test_hit(void) {
    mu_start();
    moku_grid g = moku_grid_make(800, 800, 19, 40.0f); // cell 40, first intersection at (40, 40)
    int col = -7, row = -7;
    mu_check(moku_grid_hit(&g, 40.0f, 40.0f, &col, &row) && col == 0 && row == 0); // on the intersection
    mu_check(moku_grid_hit(&g, 161.0f, 239.0f, &col, &row) && col == 3 && row == 5); // near (160, 240)
    mu_check(moku_grid_hit(&g, 57.6f, 40.0f, &col, &row) && col == 0 && row == 0); // 0.44 cells away
    mu_check(moku_grid_hit(&g, 52.0f, 52.0f, &col, &row) && col == 0 && row == 0); // 0.42 cells, diagonally
    mu_check(moku_grid_hit(&g, 775.0f, 40.0f, &col, &row) && col == 18 && row == 0); // last column

    col = row = -7;
    mu_check(!moku_grid_hit(&g, 58.4f, 40.0f, &col, &row)); // 0.46 cells away
    mu_check(!moku_grid_hit(&g, 54.0f, 54.0f, &col, &row)); // 0.49 cells diagonally, though each axis is only 0.35
    mu_check(!moku_grid_hit(&g, 60.0f, 60.0f, &col, &row)); // halfway between four points
    mu_check(!moku_grid_hit(&g, 10.0f, 10.0f, &col, &row)); // nearest point would be column -1
    mu_check(!moku_grid_hit(&g, 800.0f, 40.0f, &col, &row)); // nearest point would be column 19
    mu_check(col == -7 && row == -7); // a miss leaves the outputs alone

    moku_grid wide = moku_grid_make(1200, 800, 19, 40.0f); // first intersection at (240, 40), so x0 and y0 differ
    mu_check(moku_grid_hit(&wide, 241.0f, 41.0f, &col, &row) && col == 0 && row == 0);
    mu_check(moku_grid_hit(&wide, 360.0f, 200.0f, &col, &row) && col == 3 && row == 4);
    mu_end();
}


int main(void) {
    int failed = 0;
    failed += mu_run(test_square_window);
    failed += mu_run(test_wide_window);
    failed += mu_run(test_tall_window);
    failed += mu_run(test_square_and_centered);
    failed += mu_run(test_star_lines);
    failed += mu_run(test_col_letters);
    failed += mu_run(test_hit);
    return failed != 0;
}
