// analysis tests
#include "../src/analysis.h"
#include "../src/sgf.h"
#include "../third_party/cJSON.h"
#include "miniunit.h"

#include <math.h>
#include <stdlib.h>

#define MB ((size_t)1024 * 1024)

// an answer about an empty 3x3 board, with room for what comes during the search
#define OWNER "\"ownership\":[1,0.5,0,0,0,0,0,0,-1]"
#define ROOT "\"rootInfo\":{\"winrate\":0.6,\"scoreLead\":2.5,\"visits\":500}"
#define BEST "{\"move\":\"B2\",\"visits\":300,\"winrate\":0.6,\"scoreLead\":2.5,\"pv\":[\"B2\",\"pass\",\"C3\"]}"
#define WORSE "{\"move\":\"A1\",\"visits\":5,\"winrate\":0.4,\"scoreLead\":-1,\"pv\":[\"A1\"]}"
#define BARELY "{\"move\":\"A2\",\"visits\":4,\"winrate\":0.4,\"scoreLead\":-1,\"pv\":[\"A2\"]}"
#define ANSWER(during, moves) "{\"id\":\"1\",\"isDuringSearch\":" during ",\"moveInfos\":[" moves "]," ROOT "," OWNER "}"

// helpers

static moku_tree parsed(const char* text) {
    moku_tree t;
    moku_sgf_error error;
    if (!moku_sgf_parse(&t, text, &error)) {
        printf("%s\n", error.message);
        abort();
    }
    moku_tree_end(&t);
    return t;
}

// whether the question about the end of this game contains part, and is valid
static bool asks(const char* game, const char* part) {
    moku_tree t = parsed(game);
    char* question = moku_analysis_question(t.cursor, 7, 1000, NULL);
    cJSON* json = cJSON_Parse(question);
    bool ok = json != NULL && strstr(question, part) != NULL;
    if (!ok) printf("%s\n", question);
    cJSON_Delete(json);
    free(question);
    moku_tree_free(&t);
    return ok;
}

static bool near(float a, float b) { return fabsf(a - b) < 1e-4f; }

// an engine without a program behind it; the test reads what is queued and writes what is received
static moku_engine fake_engine(void) {
    moku_engine e = { .state = MOKU_ENGINE_READY, .process.pid = 1 };
    e.received = malloc(5 * MB);
    e.queue = e.received + 4 * MB;
    return e;
}

static void say(moku_engine* e, const char* line) {
    size_t length = strlen(line);
    memcpy(e->received + e->n_received, line, length);
    e->n_received += length;
    e->received[e->n_received++] = '\n';
}

// whether the lines sent since the last call contain part; "" means that nothing was sent
static bool sent(moku_engine* e, const char* part) {
    e->queue[e->n_queue] = '\0';
    bool ok = (part[0] == '\0') ? e->n_queue == 0 : strstr(e->queue, part) != NULL;
    e->n_queue = 0;
    return ok;
}

// tests

static int test_question(void) {
    mu_start();
    mu_check(asks("(;SZ[9])", "\"id\":\"7\""));
    mu_check(asks("(;SZ[9])", "\"boardXSize\":9,\"boardYSize\":9"));
    mu_check(asks("(;SZ[9])", "\"initialPlayer\":\"B\",\"initialStones\":[],\"moves\":[]"));
    mu_check(asks("(;SZ[19];B[pd];W[];B[as])", "\"moves\":[[\"B\",\"Q16\" ],[\"W\",\"pass\"],[\"B\",\"A1\"  ]]"));

    // stones that were set up, and who moves first
    mu_check(asks("(;SZ[9]AB[ai]AW[ia]PL[W])", "\"initialPlayer\":\"W\",\"initialStones\":[[\"W\",\"J9\"  ],[\"B\",\"A1\"  ]]"));
    mu_check(asks("(;SZ[9]HA[2]AB[cc][gg];W[ee])", "\"initialPlayer\":\"W\""));
    mu_check(asks("(;SZ[9]HA[2]AB[cc][gg];W[ee])", "\"moves\":[[\"W\",\"E5\"  ]]"));

    // a move that shares its node with added or removed stones comes after them
    mu_check(asks("(;SZ[9];B[aa];W[cc]AB[bb])", "[[\"B\",\"A9\"  ],[\"B\",\"B8\"  ]],\"moves\":[[\"W\",\"C7\"  ]]"));
    mu_check(asks("(;SZ[9];B[aa];W[cc]AE[aa])", "\"initialStones\":[],\"moves\":[[\"W\",\"C7\"  ]]"));

    // a setup in the middle starts over from there, and a comment does not
    mu_check(asks("(;SZ[9];B[aa];AW[bb];B[cc])", "[[\"B\",\"A9\"  ],[\"W\",\"B8\"  ]],\"moves\":[[\"B\",\"C7\"  ]]"));
    mu_check(asks("(;SZ[9];B[aa];PL[B];B[cc])", "\"initialPlayer\":\"B\",\"initialStones\":[[\"B\",\"A9\"  ]],\"moves\":[[\"B\",\"C7\"  ]]"));
    mu_check(asks("(;SZ[9];B[aa];C[hello];W[cc])", "\"moves\":[[\"B\",\"A9\"  ],[\"W\",\"C7\"  ]]"));
    mu_check(asks("(;SZ[9];B[aa];C[hello])", "\"moves\":[[\"B\",\"A9\"  ]]"));
    mu_end();
}

static int test_long_game(void) {
    mu_start();
    moku_tree t = parsed("(;SZ[2])");
    for (int i = 0; i < 5000; i++) moku_tree_pass(&t);
    char* question = moku_analysis_question(t.cursor, 1, 1000, NULL);
    cJSON* json = cJSON_Parse(question);
    mu_check(cJSON_GetArraySize(cJSON_GetObjectItem(json, "moves")) == 5000);
    cJSON_Delete(json);
    free(question);
    moku_tree_free(&t);
    mu_end();
}

static int test_rules_and_komi(void) {
    mu_start();
    const char* rules[][2] = {
        { "Japanese", "japanese" }, { "jp", "japanese" }, { "Chinese", "chinese" }, { "chinese", "chinese" },
        { "CN", "chinese" }, { "Korean", "korean" }, { "AGA", "aga" }, { "New Zealand", "new-zealand" },
        { "NZ", "new-zealand" }, { "Tromp-Taylor", "tromp-taylor" }, { "GOE", "chinese" }, { "", "japanese" },
        { "c", "japanese" }, { "house rules", "japanese" }
    };
    for (size_t i = 0; i < sizeof rules / sizeof rules[0]; i++) {
        char game[64];
        char part[64];
        snprintf(game, sizeof game, "(;SZ[9]RU[%s])", rules[i][0]);
        snprintf(part, sizeof part, "\"rules\":\"%s\"", rules[i][1]);
        mu_check(asks(game, part));
    }
    mu_check(asks("(;SZ[9])", "\"rules\":\"japanese\",\"komi\":6.5,"));

    // black takes one stone and white two before the turn is changed, which starts over from the stones on the board
#define FIGHT "AW[aa]AB[ba][ia][ib]AW[ha][hb];B[ab];W[ic];PL[W]"
    mu_check(asks("(;SZ[9]" FIGHT ")", "\"komi\":7.5,"));
    mu_check(asks("(;SZ[9]RU[Korean]KM[0]" FIGHT ")", "\"komi\":1.0,"));
    mu_check(asks("(;SZ[9]RU[Chinese]KM[7.5]" FIGHT ")", "\"komi\":7.5,")); // captures don't count

    const char* komi[][2] = {
        { "7.5", "7.5" }, { "7.500000", "7.5" }, { "0", "0.0" }, { "-5.5", "-5.5" }, { "7", "7.0" },
        { "650", "6.5" }, { "375", "7.5" }, { "325", "6.5" }, { "3.75", "7.5" }, { "2.75", "5.5" }, { "6.3", "6.5" },
        { "", "6.5" }, { "none", "6.5" }, { "nan", "6.5" }, { "inf", "6.5" }, { "1e99", "6.5" }, { "-99999999", "6.5" }
    };
    for (size_t i = 0; i < sizeof komi / sizeof komi[0]; i++) {
        char game[64];
        char part[64];
        snprintf(game, sizeof game, "(;SZ[9]KM[%s])", komi[i][0]);
        snprintf(part, sizeof part, "\"komi\":%s,", komi[i][1]);
        mu_check(asks(game, part));
    }
    mu_end();
}

static int test_read(void) {
    mu_start();
    moku_board b;
    moku_board_init(&b, 3);
    moku_analysis a;
    mu_check(moku_analysis_read(&a, &b, ANSWER("true", BEST "," WORSE "," BARELY)));
    mu_check(!a.done && a.visits == 500 && near(a.winrate, 0.6f) && near(a.lead, 2.5f));
    mu_check(near(a.owner[moku_board_point(&b, 0, 0)], 1.0f)); // the top left comes first
    mu_check(near(a.owner[moku_board_point(&b, 1, 0)], 0.5f));
    mu_check(near(a.owner[moku_board_point(&b, 2, 2)], -1.0f));

    mu_check(a.n_moves == 2); // one with less than a hundredth of the visits is left out
    mu_check(a.moves[0].point == moku_board_point(&b, 1, 1) && near(a.moves[0].lost, 0.0f));
    mu_check(a.moves[0].n_line == 3 && a.moves[0].line[1] == MOKU_NO_POINT);
    mu_check(a.moves[0].line[2] == moku_board_point(&b, 2, 0));
    mu_check(a.moves[1].point == moku_board_point(&b, 0, 2) && near(a.moves[1].lost, 3.5f));
    mu_check(near(a.moves[1].winrate, 0.4f));
    mu_check(a.moves[1].visits == 5 && near(a.moves[1].lead, -1.0f));

    // the same numbers for white, whose best move would be the other one
    b.to_move = MOKU_WHITE;
    mu_check(moku_analysis_read(&a, &b, ANSWER("false", WORSE "," BEST)));
    mu_check(a.done && near(a.winrate, 0.6f));
    mu_check(near(a.moves[0].winrate, 0.6f) && near(a.moves[0].lost, 0.0f));
    mu_check(near(a.moves[1].winrate, 0.4f) && near(a.moves[1].lost, 3.5f));
    mu_check(moku_analysis_read(&a, &b, ANSWER("false", BEST "," WORSE)));
    mu_check(near(a.moves[1].lost, 0.0f)); // better than the best move, which happens with few visits

    // no more moves than there is room for
    char text[8000] = "{\"isDuringSearch\":false," ROOT "," OWNER ",\"moveInfos\":[" BEST;
    for (int i = 0; i < 40; i++) strcat(text, "," BEST);
    strcat(text, "]}");
    mu_check(moku_analysis_read(&a, &b, text) && a.n_moves == MOKU_SUGGESTIONS_MAX);
    strcpy(text, "{\"isDuringSearch\":false," ROOT "," OWNER ",\"moveInfos\":[{\"move\":\"pass\",\"visits\":9,"
        "\"winrate\":0,\"scoreLead\":0,\"pv\":[\"pass\"");
    for (int i = 0; i < 40; i++) strcat(text, ",\"A1\"");
    strcat(text, "]}]}");
    mu_check(moku_analysis_read(&a, &b, text) && a.moves[0].n_line == MOKU_LINE_MAX);
    mu_check(a.moves[0].point == MOKU_NO_POINT);
    mu_end();
}

static int test_read_bad(void) {
    mu_start();
    moku_board b;
    moku_board_init(&b, 3);
    moku_analysis a;
    const char* good = ANSWER("false", BEST);
    mu_check(moku_analysis_read(&a, &b, good));

    // each of these replaces one part of the good answer
    const char* changes[][2] = {
        { "\"isDuringSearch\":false", "\"isDuringSearch\":0" }, { "isDuringSearch", "x" }, { "moveInfos", "x" },
        { "rootInfo", "x" }, { "ownership", "x" }, { "\"B2\"", "\"B4\"" }, { "\"B2\"", "\"D2\"" }, { "\"B2\"", "\"B0\"" },
        { "\"B2\"", "\"B\"" }, { "\"B2\"", "\"\"" }, { "\"B2\"", "\"b2\"" }, { "\"B2\"", "\"B2x\"" }, { "\"B2\"", "12" },
        { "\"B2\"", "\"B99999999999999999999\"" }, { "\"B2\"", "null" }, { "\"visits\":300", "\"visits\":-1" },
        { "\"visits\":300", "\"visits\":1e30" }, { "\"visits\":500", "\"visits\":1e30" }, { "\"visits\":500", "\"visits\":\"500\"" },
        { "\"winrate\":0.6", "\"winrate\":1.1" }, { "\"scoreLead\":2.5", "\"scoreLead\":1e999" }, { "[1,", "[" }, { "[1,", "[1,1," },
        { "[1,", "[2," }, { "[1,", "[\"1\"," }, { "0.5,", "[0.5]," }, { "}", "" }
    };
    for (size_t i = 0; i < sizeof changes / sizeof changes[0]; i++) {
        char text[1000];
        const char* at = strstr(good, changes[i][0]);
        snprintf(text, sizeof text, "%.*s%s%s", (int)(at - good), good, changes[i][1], at + strlen(changes[i][0]));
        bool read = moku_analysis_read(&a, &b, text);
        if (read) printf("read %s\n", text);
        mu_check(!read);
    }
    mu_check(!moku_analysis_read(&a, &b, "") && !moku_analysis_read(&a, &b, "[]") && !moku_analysis_read(&a, &b, "5"));

    // far more points than the board has
    char text[4000] = "{\"isDuringSearch\":false," ROOT ",\"moveInfos\":[],\"ownership\":[0";
    for (int i = 0; i < 1500; i++) strcat(text, ",0");
    strcat(text, "]}");
    mu_check(!moku_analysis_read(&a, &b, text));

    // cut off anywhere
    char cut[1000];
    for (size_t i = 0; i < strlen(good); i++) {
        snprintf(cut, i + 1, "%s", good);
        mu_check(!moku_analysis_read(&a, &b, cut));
    }
    mu_end();
}

// an answer from the real katago
static int test_read_real(void) {
    mu_start();
    FILE* file = fopen("testdata/t5_turns.jsonl", "r");
    static char line[200000];
    mu_check(file != NULL && fgets(line, sizeof line, file) != NULL);
    fclose(file);
    moku_board b;
    moku_board_init(&b, 19);
    moku_analysis a;
    mu_check(moku_analysis_read(&a, &b, line) && a.done);
    mu_check(a.moves[0].point == moku_board_point(&b, 16, 3)); // R16; the letters skip I
    mu_check(a.n_moves > 1 && a.moves[0].n_line == 6);
    moku_board_init(&b, 13);
    mu_check(!moku_analysis_read(&a, &b, line)); // wrong board size
    mu_end();
}

static int test_ask(void) {
    mu_start();
    moku_tree t = parsed("(;SZ[3];B[aa];W[bb];B[cc])");
    moku_tree_start(&t);
    moku_engine e = fake_engine();
    moku_analyst a = { .on = true, .visits = 900 };

    // nothing is asked until the position has been on screen for a moment
    moku_analyst_update(&a, &e, &t, 10.0);
    mu_check(sent(&e, ""));
    moku_analyst_update(&a, &e, &t, 10.2);
    mu_check(sent(&e, "\"id\":\"1\""));
    moku_analyst_update(&a, &e, &t, 10.3);
    mu_check(sent(&e, "")); // and only once

    say(&e, ANSWER("true", BEST));
    moku_analyst_update(&a, &e, &t, 10.4);
    mu_check(t.root->analysis != NULL && t.root->analysis->visits == 500);

    // stepping through quickly stops the first question and asks about the last position
    moku_tree_forward(&t);
    moku_analyst_update(&a, &e, &t, 11.0);
    mu_check(sent(&e, "\"terminateId\":\"1\""));
    moku_tree_forward(&t);
    moku_analyst_update(&a, &e, &t, 11.05);
    moku_tree_forward(&t);
    moku_analyst_update(&a, &e, &t, 11.12);
    mu_check(sent(&e, ""));
    say(&e, ANSWER("false", BEST)); // the last word on the first question, too late
    moku_analyst_update(&a, &e, &t, 11.3);
    mu_check(sent(&e, "\"id\":\"2\"") && t.cursor->analysis == NULL);
    say(&e, ANSWER("false", BEST));
    moku_analyst_update(&a, &e, &t, 11.4);
    mu_check(t.cursor->analysis == NULL && !t.root->analysis->done);

    // back at the start, less than what is known is ignored, and once it is done nothing more is asked
    moku_tree_start(&t);
    moku_analyst_update(&a, &e, &t, 12.0);
    moku_analyst_update(&a, &e, &t, 12.2);
    mu_check(sent(&e, "\"id\":\"3\""));
    say(&e, "{\"id\":\"3\",\"isDuringSearch\":true,\"moveInfos\":[],\"rootInfo\":{\"winrate\":0,\"scoreLead\":0,\"visits\":9}," OWNER "}");
    moku_analyst_update(&a, &e, &t, 12.3);
    mu_check(t.root->analysis->visits == 500);
    say(&e, "{\"id\":\"3\",\"isDuringSearch\":false,\"moveInfos\":[],\"rootInfo\":{\"winrate\":0,\"scoreLead\":0,\"visits\":999}," OWNER "}");
    moku_analyst_update(&a, &e, &t, 12.4);
    mu_check(t.root->analysis->visits == 999 && t.root->analysis->done);

    // a higher limit asks again, and a lower one doesn't
    a.visits = 500;
    moku_analyst_update(&a, &e, &t, 12.41);
    mu_check(sent(&e, ""));
    a.visits = 5000;
    moku_analyst_update(&a, &e, &t, 12.42);
    mu_check(sent(&e, "\"maxVisits\":5000"));
    say(&e, "{\"id\":\"4\",\"isDuringSearch\":false,\"moveInfos\":[],\"rootInfo\":{\"winrate\":0,\"scoreLead\":0,\"visits\":4000}," OWNER "}");
    moku_analyst_update(&a, &e, &t, 12.43);
    moku_analyst_update(&a, &e, &t, 12.6);
    mu_check(sent(&e, "") && t.root->analysis->visits == 4000); // katago stopped early, which is not asked again
    a.visits = 900;
    moku_tree_forward(&t);
    moku_analyst_update(&a, &e, &t, 12.5);
    moku_tree_back(&t);
    moku_analyst_update(&a, &e, &t, 13.0);
    moku_analyst_update(&a, &e, &t, 14.0);
    mu_check(sent(&e, ""));

    free(e.received);
    moku_tree_free(&t);
    mu_end();
}

static int test_interrupted(void) {
    mu_start();
    moku_tree t = parsed("(;SZ[3])");
    moku_engine e = fake_engine();
    moku_analyst a = { .on = true, .visits = 900 };
    moku_analyst_update(&a, &e, &t, 0.0);
    moku_analyst_update(&a, &e, &t, 1.0);
    mu_check(sent(&e, "\"id\":\"1\""));

    // broken lines and answers to someone else change nothing
    const char* lines[] = { "", "{", "null", "[]", "{\"id\":1}", "{\"error\":\"what\"}", "{\"id\":\"1x\",\"error\":\"what\"}",
        "{\"id\":\"1\",\"warning\":\"careful\"}", "{\"id\":\"1\"}", "{\"id\":\"99999999999999999999\",\"error\":\"what\"}" };
    for (size_t i = 0; i < sizeof lines / sizeof lines[0]; i++) say(&e, lines[i]);
    moku_analyst_update(&a, &e, &t, 1.1);
    mu_check(!t.root->refused && a.running && t.root->analysis == NULL);

    say(&e, "{\"id\":\"1\",\"error\":\"Illegal move 0: A1\",\"field\":\"moves\"}");
    moku_analyst_update(&a, &e, &t, 1.2);
    moku_analyst_update(&a, &e, &t, 2.0);
    mu_check(t.root->refused && a.node == t.root && sent(&e, "")); // not asked again

    // off and on
    a.on = false;
    moku_analyst_update(&a, &e, &t, 3.0);
    mu_check(a.node == NULL && sent(&e, ""));
    a.on = true;
    moku_analyst_update(&a, &e, &t, 3.1);
    mu_check(sent(&e, ""));
    moku_tree_forget_analysis(&t); // it may like other rules better
    moku_analyst_update(&a, &e, &t, 3.1);
    mu_check(!t.root->refused && sent(&e, "\"id\":\"2\""));
    a.on = false;
    moku_analyst_update(&a, &e, &t, 3.2);
    mu_check(sent(&e, "\"terminateId\":\"2\""));
    a.on = true;

    // the position on screen is changed in place
    moku_analyst_update(&a, &e, &t, 3.25);
    mu_check(sent(&e, "\"id\":\"3\""));
    moku_analyst_update(&a, &e, &t, 3.26);
    mu_check(sent(&e, ""));
    moku_tree_change(&t, false, &t.root->board, NULL, 0);
    moku_analyst_update(&a, &e, &t, 3.27);
    mu_check(sent(&e, "\"terminateId\":\"3\"") && a.id == 4);

    // katago stops and comes back
    e.state = MOKU_ENGINE_STOPPED;
    moku_analyst_update(&a, &e, &t, 3.4);
    mu_check(a.node == NULL && sent(&e, ""));
    e.state = MOKU_ENGINE_READY;
    moku_analyst_update(&a, &e, &t, 3.5);
    mu_check(sent(&e, "\"id\":\"5\""));

    // another game is opened while an answer is on its way
    moku_analyst_drop(&a, &e);
    mu_check(sent(&e, "\"terminateId\":\"5\""));
    moku_tree_free(&t);
    t = parsed("(;SZ[3];B[aa])");
    say(&e, "{\"id\":\"5\",\"error\":\"too late\"}");
    moku_analyst_update(&a, &e, &t, 4.0);
    mu_check(!t.cursor->refused && t.cursor->analysis == NULL);

    free(e.received);
    moku_tree_free(&t);
    mu_end();
}

// guessing what a player would do
static int test_likely(void) {
    mu_start();
    moku_tree t = parsed("(;SZ[3];B[aa])");
    moku_engine e = fake_engine();
    moku_analyst a = { .on = true, .next = t.cursor, .next_visits = 100, .profile = "rank_12k" };
    moku_analyst_update(&a, &e, &t, 0.0);
    moku_analyst_update(&a, &e, &t, 1.0);
    char* question = moku_analysis_question(t.cursor, 1, 100, "rank_12k");
    cJSON* json = cJSON_Parse(question);
    const cJSON* settings = cJSON_GetObjectItem(json, "overrideSettings");
    mu_check(sent(&e, question) && cJSON_IsTrue(cJSON_GetObjectItem(json, "includePolicy")));
    mu_check(strcmp(cJSON_GetStringValue(cJSON_GetObjectItem(settings, "humanSLProfile")), "rank_12k") == 0);
    cJSON_Delete(json);
    free(question);

    // one number for each point and one for a pass, or it isn't used
    static const char* const guesses[] = { "[]", "[0,0,0,0,0,0,0,0,0]", "[0,0,0,0,0,0,0,0,0,0,0]", "[-1,0,0,0,\"a\",0,0,0,0.7,0]", "[2,0,0,0,0,0,0,0,0,0]", "3" };
    char line[512];
    for (int i = 0; i < 6; i++) {
        snprintf(line, sizeof(line), "{\"id\":\"1\",\"isDuringSearch\":true,\"moveInfos\":[]," ROOT "," OWNER ",\"humanPolicy\":%s}", guesses[i]);
        say(&e, line);
        moku_analyst_update(&a, &e, &t, 2.0);
        mu_check(a.guessed == NULL && t.cursor->analysis != NULL);
    }
    say(&e, "{\"id\":\"1\",\"isDuringSearch\":false,\"moveInfos\":[]," ROOT "," OWNER ",\"humanPolicy\":[-1,0.2,0,0,0,0,0,0,0.7,0.1]}");
    moku_analyst_update(&a, &e, &t, 3.0);
    mu_check(a.guessed == t.cursor && near(a.likely[moku_board_point(&t.root->board, 1, 0)], 0.2f));
    mu_check(near(a.likely[moku_board_point(&t.root->board, 2, 2)], 0.7f) && sent(&e, ""));

    // another position needs its own guess, even when it has enough visits, and no visits means no question
    moku_node* last = t.cursor;
    a.next = t.root;
    a.next_visits = 0;
    moku_analyst_update(&a, &e, &t, 4.0);
    mu_check(a.guessed == NULL && a.node == NULL && sent(&e, ""));
    a.next = last;
    a.next_visits = 100;
    moku_analyst_update(&a, &e, &t, 5.0);
    mu_check(a.node == last && sent(&e, "humanSLProfile"));
    free(e.received);
    moku_tree_free(&t);
    mu_end();
}

// thinking about a position that isn't on screen, and finding out how fast katago is
static int test_next(void) {
    mu_start();
    moku_tree t = parsed("(;SZ[3];B[aa];W[bb];B[cc])");
    moku_tree_start(&t);
    moku_engine e = fake_engine();
    moku_analyst a = { .on = true, .visits = 900, .next = t.root->first_child, .next_visits = 500 };
    moku_analyst_update(&a, &e, &t, 10.0); // without a delay, as nobody is stepping through these
    mu_check(sent(&e, "\"maxVisits\":500") && a.node == t.root->first_child);
    say(&e, "{\"id\":\"1\",\"isDuringSearch\":true,\"moveInfos\":[],\"rootInfo\":{\"winrate\":0,\"scoreLead\":0,\"visits\":100}," OWNER "}");
    moku_analyst_update(&a, &e, &t, 10.5);
    mu_check(a.speed == 0.0); // too soon to tell
    say(&e, "{\"id\":\"1\",\"isDuringSearch\":true,\"moveInfos\":[],\"rootInfo\":{\"winrate\":0,\"scoreLead\":0,\"visits\":300}," OWNER "}");
    moku_analyst_update(&a, &e, &t, 12.0);
    mu_check(near((float)a.speed, 150.0f));
    say(&e, "{\"id\":\"1\",\"isDuringSearch\":false,\"moveInfos\":[],\"rootInfo\":{\"winrate\":0,\"scoreLead\":0,\"visits\":500}," OWNER "}");
    moku_analyst_update(&a, &e, &t, 15.0);
    mu_check(near((float)a.speed, 0.8f * 150.0f + 0.2f * 100.0f));
    mu_check(t.root->first_child->analysis->visits == 500 && t.root->analysis == NULL && sent(&e, ""));

    // a position it knows already is faster, so it doesn't count
    double speed = a.speed;
    a.next_visits = 1000;
    moku_analyst_update(&a, &e, &t, 16.0);
    mu_check(sent(&e, "\"id\":\"2\""));
    say(&e, "{\"id\":\"2\",\"isDuringSearch\":false,\"moveInfos\":[],\"rootInfo\":{\"winrate\":0,\"scoreLead\":0,\"visits\":1000}," OWNER "}");
    moku_analyst_update(&a, &e, &t, 16.1);
    mu_check(a.speed == speed);

    // and back to the one on screen
    a.next = NULL;
    moku_analyst_update(&a, &e, &t, 17.0);
    mu_check(sent(&e, "\"maxVisits\":900") && a.node == t.root);
    free(e.received);
    moku_tree_free(&t);
    mu_end();
}

int main(void) {
    int failed = 0;
    failed += mu_run(test_question);
    failed += mu_run(test_long_game);
    failed += mu_run(test_rules_and_komi);
    failed += mu_run(test_read);
    failed += mu_run(test_read_bad);
    failed += mu_run(test_read_real);
    failed += mu_run(test_ask);
    failed += mu_run(test_interrupted);
    failed += mu_run(test_likely);
    failed += mu_run(test_next);
    return failed != 0;
}
