// rules and komi as game files give them
#ifndef MOKU_RULES_H
#define MOKU_RULES_H

#include "tree.h"

#define MOKU_N_RULES 6

typedef struct moku_rule_set {
    const char* name;   // as it goes in game files
    const char* katago; // what katago calls it
    bool captures;      // whether captured stones count
    int handicap;       // the handicap stone from which on each gives white a point, or 0 for none
} moku_rule_set;

extern const moku_rule_set moku_rules[MOKU_N_RULES];

// index of the rules in the file, or of the japanese ones when it has none that moku knows
int moku_rules_find(const moku_node* root);

// komi in the file, rounded to the half points katago takes, or 6.5
double moku_rules_komi(const moku_node* root);

#endif
