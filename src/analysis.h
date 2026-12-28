// asks katago about the position on screen and keeps the answers
#ifndef MOKU_ANALYSIS_H
#define MOKU_ANALYSIS_H

#include <stdbool.h>

#include "board.h"
#include "engine.h"
#include "tree.h"

#define MOKU_SUGGESTIONS_MAX 16
#define MOKU_LINE_MAX 10 // moves kept of an expected line

// a move katago looked at
typedef struct moku_suggestion {
    int point;               // MOKU_NO_POINT for a pass
    int visits;
    float winrate;           // chance that the side to move wins, 0 to 1
    float lead;              // points black is ahead by after it
    float lost;              // points worse than the best move, never below 0
    int n_line;
    int line[MOKU_LINE_MAX]; // how play is expected to go, starting with this move
} moku_suggestion;

// what katago thinks of a position
struct moku_analysis {
    int visits;                    // positions it has looked at
    int enough;                    // asking for no more visits than this changes nothing, as it can stop before the limit
    bool done;                     // whether it finished
    float winrate;                 // chance that black wins, 0 to 1
    float lead;                    // points black is ahead by
    float owner[MOKU_BOARD_CELLS]; // who gets each cell, from 1 for black to -1 for white
    int n_moves;
    moku_suggestion moves[MOKU_SUGGESTIONS_MAX]; // best first
};

// keeps katago working on the position on screen; start with { .on = true, .visits = 1000 }
typedef struct moku_analyst {
    bool on;
    int visits;            // when katago stops thinking about a position
    moku_node* next;       // a position to think about instead of the one on screen, or NULL
    int next_visits;       // and when to stop thinking about it, or 0 to leave it alone
    const char* profile;   // the kind of player whose moves to guess as well, such as rank_12k, or NULL
    const moku_node* guessed; // the position likely is about
    float likely[MOKU_BOARD_CELLS]; // how likely that player is to play each point there, from 0 to 1
    double speed;          // positions katago looks at in a second, or 0 when it isn't known yet
    moku_node* node;       // the position katago was asked about, or NULL
    bool running;          // whether it is still working on it
    int id;                // of the last question
    int asked;             // visits it asked for
    double sent;           // when it was asked, in seconds, or 0 when the answer won't tell how fast it is
    int version;           // of the tree when it was asked
    const moku_node* seen; // the position on screen
    double since;          // when it got there, in seconds
} moku_analyst;

// reads katago's answers into the tree and asks about the cursor, or the next position, when needed; call once per frame after the poll
void moku_analyst_update(moku_analyst* a, moku_engine* e, moku_tree* t, double now);

// stops working on the current position; call before its tree is freed
void moku_analyst_drop(moku_analyst* a, moku_engine* e);

// points the move to node lost compared to the best one, or -1 when it isn't known
float moku_analysis_lost(const moku_node* node);

// the question for katago about node, which the caller frees, or NULL when out of memory; profile can be NULL
char* moku_analysis_question(const moku_node* node, int id, int visits, const char* profile);

// reads an answer about the position b; false when anything needed is missing or makes no sense
bool moku_analysis_read(moku_analysis* out, const moku_board* b, const char* text);

#endif
