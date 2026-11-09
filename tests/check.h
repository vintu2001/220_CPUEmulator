#ifndef CHECK_H
#define CHECK_H

/* Minimal test helper: failures are printed, passes are counted. */
#include <stdio.h>

static int checks_run    = 0;
static int checks_failed = 0;

#define CHECK(cond, msg) do {                                              \
    checks_run++;                                                          \
    if (!(cond)) {                                                         \
        checks_failed++;                                                   \
        printf("  FAIL  %s  (%s:%d)\n", (msg), __FILE__, __LINE__);         \
    }                                                                      \
} while (0)

static int check_summary(const char *suite) {
    printf("%-16s %4d/%-4d checks passed%s\n", suite, checks_run - checks_failed,
           checks_run, checks_failed ? "   <-- FAILURES ABOVE" : "");
    return checks_failed ? 1 : 0;
}

#endif /* CHECK_H */
