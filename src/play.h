// a game between the player and katago
#ifndef MOKU_PLAY_H
#define MOKU_PLAY_H

#include <stdbool.h>

#include "analysis.h"
#include "tree.h"

#define MOKU_FULL_STRENGTH 29 // the rank after 9 dan; 0 is 20 kyu

// how to play
typedef struct moku_play_options {
    int color;    // the player's, or MOKU_EMPTY to leave it to chance
    int rank;     // katago's
    int handicap; // stones, 0 or 2 to 9
    bool teach;   // whether to stop after a bad move
    int limit;    // points that make a move bad
} moku_play_options;

typedef enum moku_look {
    MOKU_LOOK_NONE,
    MOKU_LOOK_WHY,   // at how katago would answer the bad move
    MOKU_LOOK_BETTER // at what it would have played instead
} moku_look;

// start with { 0 }
typedef struct moku_play {
    bool on;                // whether a game is going on
    bool over;              // whether one has just ended
    bool settled;           // and the count at its end was accepted, so it can't go on
    int color;              // the player's
    int rank;
    bool main;              // whether the game is to be the main line
    moku_node* at;          // the last position of the game, which isn't always the one on screen
    bool bad;               // whether it waits because the player's move there was bad
    moku_look look;
    bool show;              // whether to show what katago thinks
    const moku_node* undone; // the move taken back last, which the one in its place goes before, or NULL
    const moku_node* fine;  // the last move that was checked, or that the player wants to keep
    double since;           // when the last move was made
    unsigned seed;          // for choosing moves
} moku_play;

// name of a rank such as 12 kyu, and what katago calls it, or NULL for full strength
const char* moku_play_rank(int rank);
const char* moku_play_profile(int rank);

// puts handicap stones on the empty board of a new game, with the komi that goes with them; false when out of memory
bool moku_play_handicap(moku_tree* t, int stones);

// starts a game from the position on screen; main is whether it is a new game
void moku_play_start(moku_play* p, const moku_tree* t, const moku_play_options* o, bool main, double now, unsigned seed);

// the position katago should think about, and for how many visits, which is 0 when it needn't; visits_shown is how many
// to use for what the player can see
moku_node* moku_play_next(const moku_play* p, const moku_tree* t, const moku_play_options* o, int visits_shown, int* visits);

// checks the player's move and makes katago's when it is ready; call once per frame, after the analyst's update
void moku_play_update(moku_play* p, moku_tree* t, const moku_analyst* a, const moku_play_options* o, double now);

// whether the player can make a move in the position on screen
bool moku_play_can_move(const moku_play* p, const moku_tree* t);

// call after the player made a move or passed, with the cursor on it
void moku_play_moved(moku_play* p, moku_tree* t, double now);

// goes back to the player's last turn
void moku_play_take_back(moku_play* p, moku_tree* t);

// goes on in spite of a bad move
void moku_play_keep(moku_play* p, moku_tree* t);

// shows one of the two on the board
void moku_play_look(moku_play* p, moku_tree* t, moku_look look);

void moku_play_resign(moku_play* p, moku_tree* t);

// goes on after the end, when the players don't agree about the count
void moku_play_resume(moku_play* p, const moku_tree* t);

#endif
