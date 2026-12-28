#include "rules.h"

#include <ctype.h>
#include <math.h>
#include <stddef.h>
#include <stdlib.h>

const moku_rule_set moku_rules[MOKU_N_RULES] = {
    { "Japanese", "japanese", true, 0 }, { "Chinese", "chinese", false, 1 }, { "Korean", "korean", true, 0 },
    { "AGA", "aga", false, 2 }, { "New Zealand", "new-zealand", false, 0 }, { "Tromp-Taylor", "tromp-taylor", false, 0 }
};

int moku_rules_find(const moku_node* root) {
    // how the name starts in a file, in any case
    static const struct {
        const char* start;
        int rules;
    } names[] = { { "ch", 1 }, { "cn", 1 }, { "goe", 1 }, { "ing", 1 }, { "ko", 2 }, { "aga", 3 }, { "new", 4 }, { "nz", 4 }, { "tromp", 5 } };
    const moku_prop* prop = moku_tree_prop(root, "RU");
    for (size_t i = 0; prop != NULL && i < sizeof(names) / sizeof(names[0]); i++) {
        const char* start = names[i].start;
        const char* text = prop->values->text;
        while (*start != '\0' && tolower((unsigned char)*text) == *start) {
            start++;
            text++;
        }
        if (*start == '\0') {
            return names[i].rules;
        }
    }

    return 0;
}

double moku_rules_komi(const moku_node* root) {
    const moku_prop* prop = moku_tree_prop(root, "KM");
    char* end = NULL;
    double komi = (prop != NULL) ? strtod(prop->values->text, &end) : 0.0;
    if (prop == NULL || end == prop->values->text) {
        return 6.5;
    }
    if (fabs(komi) >= 100.0) {
        komi /= 100.0; // some servers write 6.5 as 650
    }
    if (!(fabs(komi) <= 150.0)) {
        return 6.5; // written this way round, it catches nan too
    }
    if (fabs(fmod(komi, 0.5)) == 0.25) {
        komi *= 2.0; // 3.75 is how some chinese files write 7.5
    }

    return round(komi * 2.0) / 2.0;
}
