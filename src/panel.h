// the panel beside the board: game info, suggestions, the variation tree, and the comment
#ifndef MOKU_PANEL_H
#define MOKU_PANEL_H

#include <raylib.h>
#include <stdbool.h>

#include "analysis.h"
#include "edit.h"
#include "layout.h"
#include "match.h"
#include "report.h"
#include "score.h"
#include "settings.h"
#include "shelf.h"
#include "tree.h"

// what a click on the board does while editing
typedef enum moku_tool {
    MOKU_TOOL_MOVE, // plays a move, as when not editing
    MOKU_TOOL_BLACK,
    MOKU_TOOL_WHITE,
    MOKU_TOOL_ERASE,
    MOKU_TOOL_TRIANGLE,
    MOKU_TOOL_SQUARE,
    MOKU_TOOL_CIRCLE,
    MOKU_TOOL_CROSS,
    MOKU_TOOL_LETTER,
    MOKU_TOOL_NUMBER,
    MOKU_N_TOOLS
} moku_tool;

typedef enum moku_tab {
    MOKU_TAB_ANALYZE,
    MOKU_TAB_EDIT,
    MOKU_TAB_REVIEW,
    MOKU_TAB_PLAY,
    MOKU_TAB_PUZZLES
} moku_tab;

typedef struct moku_panel {
    // set these before drawing
    bool waiting;     // whether katago is about to say something about this position
    bool blocked;     // whether a window is in front, so the mouse and keys are not for the panel
    moku_score* score; // the count to show in place of the tabs, or NULL
    bool can_accept;   // whether it is the count of the game, and not of a variation
    bool can_resume;   // whether the game goes on when it is closed

    moku_review* review;
    moku_play* play;

    int tab;          // the moku_tab
    int tool;         // the moku_tool, which only counts in the edit tab
    int making;       // whether the edit tab shows what is for making puzzles, 0 or 1
    char set[MOKU_NAME_MAX]; // the name of the set they go in
    bool naming;      // whether keys go to that
    char note[128];   // how adding the last one went, or ""
    const moku_node* noted; // the position on screen then
    bool add;         // set when the button for that is clicked
    moku_report report;
    moku_match match;
    moku_shelf shelf;
    moku_match_action action; // set to what was clicked in the play tab
    bool info;        // set when the button for the game info is clicked
    bool accept;      // set when the button that saves the count is
    bool resume;      // or the one that closes it

    Vector2 mouse;    // where it is, or off the screen when blocked
    float winrate;    // the last one shown, or -1
    float lead;             // the last one shown

    int hovered;      // row of the suggestions under the mouse, or -1

    moku_layout layout;
    Vector2 scroll;
    const moku_node* followed; // the node the tree was last scrolled to

    moku_edit edit;
    moku_node* node;  // whose comment is in edit, or NULL
    bool typing;      // whether keys go to the comment
    bool too_long;    // whether the comment didn't fit in edit, so it can only be read
    float edit_scroll;
} moku_panel;

// call once before the others
void moku_panel_init(moku_panel* p);

// width of the panel in a w x h window, or 0 when there is no room for it
int moku_panel_width(int w, int h);

// draws the panel in area and handles the mouse and keys used in it, which may move the cursor of t and change s; a
// may be NULL, and point is the suggestion under the mouse on the board, or MOKU_NO_POINT
void moku_panel_draw(moku_panel* p, Rectangle area, moku_tree* t, const moku_analysis* a, moku_settings* s, const char* katago, int point);

// does what the tool does at p; not for MOKU_TOOL_MOVE
void moku_panel_use_tool(const moku_panel* p, moku_tree* t, int point);

// puts a changed comment into t; call before t is saved, and before anything is undone
void moku_panel_commit(moku_panel* p, moku_tree* t);

// forgets the tree on screen; call before it is freed
void moku_panel_reset(moku_panel* p);

#endif
