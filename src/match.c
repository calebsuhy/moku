#include "match.h"
#include "sgf.h"
#include "ui.h"
#include "../third_party/raygui.h"

#include <math.h>

// sizes in pixels
static const float pad = 14.0f;
static const float gap = 8.0f;
static const float height = 26.0f; // of a control
static const float label = 82.0f;

// button number i of n in a row of buttons
static bool button(Rectangle row, int i, int n, const char* text, bool main) {
    float width = (row.width - (float)(n - 1) * gap) / (float)n;
    return moku_ui_button((Rectangle){ row.x + (float)i * (width + gap), row.y, width, row.height }, text, main);
}

// whether to stop after bad moves, and what counts as one
static void draw_teach(Rectangle row, moku_play_options* o) {
    moku_ui_check(row.x, row.y + 5.0f, "Stop me when a move loses", &o->teach);
    float x = row.x + 200.0f;
    o->limit += moku_ui_steps((Rectangle){ x, row.y, 84.0f, height }, "-", TextFormat("%d", o->limit), "+");
    o->limit = (o->limit < 1) ? 1 : (o->limit > 50) ? 50 : o->limit;
    moku_ui_text("points", x + 92.0f, row.y + 6.0f, 60.0f, MOKU_BODY, MOKU_TEXT);
}

// how to play, before a game
static moku_match_action draw_options(const moku_match* m, Rectangle row, moku_play_options* o) {
    float x = row.x + label;
    float width = row.width - label;
    moku_ui_text("You play", row.x, row.y + 6.0f, label, MOKU_BODY, MOKU_MUTED);
    int side = (o->color == MOKU_BLACK) ? 0 : (o->color == MOKU_WHITE) ? 1 : 2;
    moku_ui_choice((Rectangle){ x, row.y, width, height }, "Black;White;Random", &side);
    o->color = (side == 0) ? MOKU_BLACK : (side == 1) ? MOKU_WHITE : MOKU_EMPTY;

    row.y += height + gap;
    moku_ui_text("Opponent", row.x, row.y + 6.0f, label, MOKU_BODY, MOKU_MUTED);
    float rank = (float)o->rank;
    GuiSlider((Rectangle){ x, row.y + 3.0f, width - 104.0f, 20.0f }, NULL, NULL, &rank, 0.0f, (float)MOKU_FULL_STRENGTH);
    o->rank = (int)roundf(rank);
    moku_ui_text(moku_play_rank(o->rank), x + width - 94.0f, row.y + 6.0f, 94.0f, MOKU_BODY, MOKU_TEXT);

    row.y += height + gap;
    moku_ui_text("Handicap", row.x, row.y + 6.0f, label, MOKU_BODY, MOKU_MUTED);
    int step = moku_ui_steps((Rectangle){ x, row.y, 84.0f, height }, "-", TextFormat("%d", o->handicap), "+");
    o->handicap += step;
    if (o->handicap == 1) o->handicap += step; // one stone is just the first move
    o->handicap = (o->handicap < 0) ? 0 : (o->handicap > 9) ? 9 : o->handicap;
    moku_ui_text("stones, in a new game", x + 94.0f, row.y + 6.0f, width - 94.0f, MOKU_SMALL, MOKU_MUTED);

    row.y += height + gap;
    draw_teach(row, o);

    row.y += height + gap;
    row.height = 30.0f;
    const char* problem = m->katago;
    if (problem == NULL && !m->human && o->rank != MOKU_FULL_STRENGTH) problem = "Ranks need another network, see the README";
    if (problem != NULL) GuiDisable();
    bool new = button(row, 0, 2, "New game", true);
    bool here = button(row, 1, 2, "Play from here", false);
    GuiEnable();
    moku_ui_text((problem != NULL) ? problem : "", row.x, row.y + 34.0f, row.width, MOKU_SMALL, MOKU_MUTED);

    return new ? MOKU_MATCH_NEW : here ? MOKU_MATCH_HERE : MOKU_MATCH_NOTHING;
}

// after a bad move
static moku_match_action draw_bad(Rectangle row, const moku_play* p) {
    static const char* const looks[] = {
        "Look at the reply, or try to find a better move yourself", "How KataGo would answer, in order",
        "What KataGo would have played, and how it might go on"
    };
    bool black = p->color == MOKU_BLACK;
    float before = p->at->parent->analysis->winrate * 100.0f;
    float after = p->at->analysis->winrate * 100.0f;
    moku_ui_title(TextFormat("That move loses about %.0f points", moku_analysis_lost(p->at)), row.x, row.y, row.width, 18.0f, MOKU_ACCENT);
    moku_ui_text(TextFormat("Your win rate went from %.0f%% to %.0f%%", black ? before : 100.0f - before, black ? after : 100.0f - after),
        row.x, row.y + 26.0f, row.width, MOKU_BODY, MOKU_TEXT);

    row.y += 54.0f;
    row.height = 30.0f;
    bool why = button(row, 0, 2, "Show the reply", false);
    bool better = button(row, 1, 2, "Show a better move", false);
    row.y += row.height + gap;
    bool again = button(row, 0, 2, "Try again", true);
    bool keep = button(row, 1, 2, "Keep it", false);
    moku_ui_text(looks[p->look], row.x, row.y + 40.0f, row.width, MOKU_SMALL, MOKU_MUTED);

    return why ? MOKU_MATCH_WHY : better ? MOKU_MATCH_BETTER : again ? MOKU_MATCH_TAKE_BACK : keep ? MOKU_MATCH_KEEP : MOKU_MATCH_NOTHING;
}

// during a game
static moku_match_action draw_game(moku_match* m, Rectangle row, moku_play* p, moku_play_options* o, const moku_tree* t) {
    bool away = t->cursor != p->at;
    const char* status = away ? "This is an earlier move. You can play on from it" : (p->at->board.to_move == p->color) ? "Your turn" : "KataGo's turn";
    if (away && t->cursor->board.to_move != p->color) status = "This is an earlier move";
    if (p->at->refused) status = "KataGo can't analyze this position";
    if (m->katago != NULL) status = m->katago;
    moku_ui_title(TextFormat("You are %s, and KataGo is %s", (p->color == MOKU_BLACK) ? "Black" : "White", moku_play_rank(p->rank)),
        row.x, row.y, row.width, MOKU_BODY, MOKU_TEXT);
    moku_ui_text(status, row.x, row.y + 22.0f, row.width, MOKU_BODY, MOKU_ACCENT);

    row.y += 54.0f;
    moku_ui_check(row.x, row.y, "Show analysis", &p->show);
    row.y += height;
    draw_teach(row, o);

    row.y += height + 14.0f;
    row.height = 30.0f;
    if (away) {
        return button(row, 0, 1, "Back to the game", true) ? MOKU_MATCH_RETURN : MOKU_MATCH_NOTHING;
    }
    if (p->at->board.to_move != p->color) GuiDisable();
    bool pass = button(row, 0, 3, "Pass", false);
    GuiEnable();
    bool back = button(row, 1, 3, "Take back", false);
    bool resign = button(row, 2, 3, (m->resigning == p->at) ? "Really?" : "Resign", false);
    if (resign && m->resigning != p->at) {
        m->resigning = p->at;
        return MOKU_MATCH_NOTHING;
    }

    return pass ? MOKU_MATCH_PASS : back ? MOKU_MATCH_TAKE_BACK : resign ? MOKU_MATCH_RESIGN : MOKU_MATCH_NOTHING;
}

moku_match_action moku_match_draw(moku_match* m, Rectangle area, moku_play* p, moku_play_options* o, const moku_tree* t) {
    moku_ui_card(area);
    Rectangle row = { area.x + pad, area.y + pad, area.width - 2.0f * pad, height };
    if (p->on) {
        return p->bad ? draw_bad(row, p) : draw_game(m, row, p, o, t);
    }
    m->resigning = NULL;
    if (!p->over) {
        return draw_options(m, row, o);
    }

    char result[32];
    bool known = moku_sgf_info(result, sizeof(result), t, "RE") > 0;
    moku_ui_title(known ? TextFormat("The game is over: %s", result) : "The game is over", row.x, row.y, row.width, 18.0f, MOKU_ACCENT);
    row.y += 36.0f;
    row.height = 30.0f;
    bool review = button(row, 0, 2, "Review it", true);
    if (button(row, 1, 2, "Play another", false)) p->over = false;

    return review ? MOKU_MATCH_REVIEW : MOKU_MATCH_NOTHING;
}
