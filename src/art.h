// pictures of the wood and the stones, painted once when moku starts
#ifndef MOKU_ART_H
#define MOKU_ART_H

#include <raylib.h>

// paints them; call after the window opens, and the other one before it closes
void moku_art_init(void);
void moku_art_shutdown(void);

// a square board with rounded corners and a shadow around it
void moku_art_board(Rectangle r);

// a stone, or nothing when color isn't one; alpha makes it see-through
void moku_art_stone(Vector2 center, float radius, int color, float alpha);

// what a stone throws on the board, farther away the higher it is: 0 on the board, 1 in the hand; draw the shadows of
// all stones on the board before the stones
void moku_art_shadow(Vector2 center, float radius, float height, float alpha);

#endif
