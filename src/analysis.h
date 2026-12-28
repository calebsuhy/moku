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
    moku_node* node;       // the position katago was asked about, or NULL
    bool running;          // whether it is still working on it
    bool refused;          // whether it said it can't
    int id;                // of the last question
    int asked;             // visits it asked for
    int version;           // of the tree when it was asked
    const moku_node* seen; // the position on screen
    double since;          // when it got there, in seconds
} moku_analyst;

// reads katago's answers into the tree and asks about the cursor when needed; call once per frame after the poll
void moku_analyst_update(moku_analyst* a, moku_engine* e, moku_tree* t, double now);

// stops working on the current position; call before its tree is freed
void moku_analyst_drop(moku_analyst* a, moku_engine* e);

// katago's name for the rules in the file, or "japanese"
const char* moku_analysis_rules(const moku_node* root);

// komi in the file, rounded to the half points katago takes, or 6.5
double moku_analysis_komi(const moku_node* root);

// the question for katago about node, which the caller frees, or NULL when out of memory
char* moku_analysis_question(const moku_node* node, int id, int visits);

// reads an answer about the position b; false when anything needed is missing or makes no sense
bool moku_analysis_read(moku_analysis* out, const moku_board* b, const char* text);

#endif
