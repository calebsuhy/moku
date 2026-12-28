// raygui keeps its code in its header, and this file is where it gets compiled
// cmd is the key for pasting on a mac, where raygui only knows ctrl
#define GUI_KEY_DOWN(key) (IsKeyDown(key) || ((key) == KEY_LEFT_CONTROL && IsKeyDown(KEY_LEFT_SUPER)))
#define RAYGUI_CORNER 5.0f // round corners, which is the one thing moku changed in raygui.h
#define RAYGUI_IMPLEMENTATION
#include "raygui.h"
