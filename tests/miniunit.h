#ifndef MINIUNIT_H
#define MINIUNIT_H

#include <stdio.h>
#include <string.h>

// --- Defined Constants --- //

#define MU_SUCCESS    0
#define MU_ANSI_RED   "\x1b[31m"
#define MU_ANSI_GREEN "\x1b[32m"
#define MU_ANSI_RESET "\x1b[0m"

// --- Macros --- //

#define mu_start() int mu_first_failure = MU_SUCCESS

#define mu_check(condition) do { \
    mu_first_failure = mu_check_impl(!!(condition), mu_first_failure, __LINE__); \
} while (0)

#define mu_check_strings_equal(str1, str2) mu_check(strcmp((str1), (str2)) == 0)

// runs one test and prints its result; evaluates to 1 if it failed, 0 if it passed
#define mu_run(function) mu_run_impl((function)(), (#function))

#define mu_end() return mu_first_failure

// --- Helper Functions --- //

// keeps the line of the first failing check
static inline int mu_check_impl(int condition, int first_failure, int line_number) {
    if (!condition && first_failure == MU_SUCCESS) {
        return line_number;
    }
    return first_failure;
}

static inline int mu_run_impl(int return_value, const char* fn_name) {
    if (return_value != MU_SUCCESS) {
        printf("%sTest failed: %s at line %d%s\n", MU_ANSI_RED, fn_name, return_value, MU_ANSI_RESET);
        return 1;
    }
    printf("%sTest passed: %s%s\n", MU_ANSI_GREEN, fn_name, MU_ANSI_RESET);
    return 0;
}

#endif
