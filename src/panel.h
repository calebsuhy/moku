// the panel beside the board: game info, suggestions, the variation tree, and the comment
#ifndef MOKU_PANEL_H
#define MOKU_PANEL_H

#include <raylib.h>
#include <stdbool.h>

#include "analysis.h"
#include "edit.h"
#include "layout.h"
#include "tree.h"

typedef struct moku_panel {
    // what to draw on the board
    bool suggestions;
    bool line;        // how play is expected to go, while the mouse is on a suggestion
    bool territory;
    bool coordinates;

    bool waiting;     // whether katago is about to say something about this position; set before drawing
    float winrate;    // the last one shown, or -1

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

// call once after moku_render_init
void moku_panel_init(moku_panel* p);

// width of the panel in a w x h window, or 0 when there is no room for it
int moku_panel_width(int w, int h);

// draws the panel in area and handles the mouse and keys used in it, which may move the cursor of t; a may be NULL,
// and point is the suggestion under the mouse on the board, or MOKU_NO_POINT
void moku_panel_draw(moku_panel* p, Rectangle area, moku_tree* t, const moku_analysis* a, const char* katago, int point);

// puts a changed comment into t; call before t is saved
void moku_panel_commit(moku_panel* p, moku_tree* t);

// forgets the tree on screen; call before it is freed
void moku_panel_reset(moku_panel* p);

// whether ctrl, or cmd on a mac, is held
bool moku_command_held(void);

#endif
