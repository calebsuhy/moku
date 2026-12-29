// the bar at the top, and the windows over the board
#ifndef MOKU_MENU_H
#define MOKU_MENU_H

#include <raylib.h>
#include <stdbool.h>

#include "files.h"
#include "settings.h"
#include "ui.h"

#define MOKU_MENU_HEIGHT 40

typedef enum moku_menu_item {
    MOKU_MENU_NONE,
    MOKU_MENU_NEW,
    MOKU_MENU_OPEN,
    MOKU_MENU_SAVE,
    MOKU_MENU_SAVE_AS,
    MOKU_MENU_COUNT,
    MOKU_MENU_SETTINGS
} moku_menu_item;

// start with { 0 }
typedef struct moku_settings_window {
    bool open;
    moku_typing typing;
    bool asking;       // whether to really forget all progress
    bool reset;        // set when that was answered with yes
    moku_dialog dialog;
    char* choosing;    // the path in the settings that the dialog is for, or NULL
    bool human;    // whether the network for playing at a rank was found; set this before drawing
} moku_settings_window;

// draws the bar across a window of this width and returns what was clicked; message replaces the name unless it is "", and
// katago says what it is doing next to a light of this color, unless it is ""
moku_menu_item moku_menu_draw(float width, const char* name, bool changed, const char* message, const char* katago, Color light);

// draws the question about saving; returns true once it is answered
bool moku_menu_ask(const char* name, moku_answer* answer);

// draws the settings and changes s right away
void moku_menu_settings(moku_settings_window* w, moku_settings* s);

#define MOKU_INFO_FIELDS 5
#define MOKU_INFO_MAX 128

// the window for names, komi, and so on; start with { 0 }
typedef struct moku_info_window {
    bool open;
    int typing;    // the field that keys go to, or -1
    char text[MOKU_INFO_FIELDS][MOKU_INFO_MAX];
    double komi;
    int rules;     // index into moku_rules
} moku_info_window;

// opens the window with what t says
void moku_menu_open_info(moku_info_window* w, const moku_tree* t);

// draws the window, and puts the changes in t when it closes
void moku_menu_info(moku_info_window* w, moku_tree* t);

// opens the dialog for a path when one was asked for, and takes what was chosen; call once per frame outside of
// drawing, since a mac stops here until the dialog is closed
void moku_menu_update(moku_settings_window* w);

#endif
