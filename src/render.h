// board drawing
#ifndef MOKU_RENDER_H
#define MOKU_RENDER_H

#include <raylib.h>
#include <stdbool.h>

#include "analysis.h"
#include "board.h"
#include "grid.h"
#include "score.h"
#include "setup.h"
#include "tree.h"

// color for a move that loses this many points, from green to red
Color moku_render_loss_color(float lost);

// a grid in the middle of a w x h window that leaves room around it for stones on the edge and the labels
moku_grid moku_render_grid(int w, int h, int n);

// draws the board, grid lines, star points, and, when coordinates is true, their labels for g
void moku_render_board(const moku_grid* g, bool coordinates);

#define MOKU_BAD (Color){ 232, 102, 74, 255 } // for bad moves

// how long the parts of a move take on screen, in seconds
#define MOKU_DROP 0.09f   // a stone that was just played, until it lands
#define MOKU_LIFT 0.2f    // the stones it captured, after that
#define MOKU_HOLD 0.45f   // a pass, in the middle of the board
#define MOKU_END 1.3f     // the end of the game, in the same place
#define MOKU_SHRINK 0.2f  // and on its way to the edge

// draws every stone on b, and a marker on last_point unless it is MOKU_NO_POINT, which is red for a bad move; before is
// the board that the last move changed since seconds ago, or NULL to draw nothing moving; all must have the same n
void moku_render_stones(const moku_grid* g, const moku_board* b, const moku_board* before, float since, int last_point, bool bad);

// draws the stones with the dead ones see-through, and a small square on each point that is someone's
void moku_render_score(const moku_grid* g, const moku_score* s);

// says under the grid that color passed, or that the game is over, with a red outline when that was a bad move; that was
// since seconds ago, and at first it is large
void moku_render_pass(const moku_grid* g, int color, bool over, bool bad, float since);

// draws a see-through stone of color at p, previewing a move
void moku_render_ghost(const moku_grid* g, int p, int color);

// the same, but held a little above the board, from where moku_render_stones lets it fall
void moku_render_held(const moku_grid* g, int p, int color);

// height in pixels of the strip the status needs at the top of the window
float moku_render_status_height(void);

// draws the move number, whose turn it is (or "Both passed" when over is true), both capture counts, and what katago is
// doing on one line starting at y, made smaller when it doesn't fit
void moku_render_status(const moku_board* b, int move, bool over, const char* katago, float y);

// marks the moves that come after node: a white ring when there is only one, or else a letter on each, A for the first;
// passes keep their letter but are not drawn, and letters move to a corner of the suggestions in a, which may be NULL
void moku_render_variations(const moku_grid* g, const moku_node* node, const moku_analysis* a);

// draws a shape such as MOKU_TRIANGLE that reaches radius away from pos
void moku_render_mark(int shape, Vector2 pos, float radius, Color color);

// draws every mark in m; b has the stones under them
void moku_render_marks(const moku_grid* g, const moku_board* b, const moku_marks* m);

// draws a circle on each move katago suggests, with its win rate and the points it loses
void moku_render_suggestions(const moku_grid* g, const moku_analysis* a);

// draws how play is expected to go after move, as numbered stones; color moves first
void moku_render_line(const moku_grid* g, const moku_suggestion* move, int color);

// shades every point by who is likely to get it; call before the stones, which go on top
void moku_render_territory(const moku_grid* g, const moku_board* b, const moku_analysis* a);

// marks the stones on b that are likely dead; call after the stones
void moku_render_dead(const moku_grid* g, const moku_board* b, const moku_analysis* a);

#endif
