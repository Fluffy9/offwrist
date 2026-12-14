#ifndef MINI_H
#define MINI_H
#include <stdio.h>
static int t_fails, t_checks;
#define CHECK(cond, name)                                                     \
    do {                                                                      \
        t_checks++;                                                           \
        if (!(cond)) { t_fails++; printf("FAIL %s (line %d)\n", name, __LINE__); } \
    } while (0)
#define DONE(suite)                                                           \
    do {                                                                      \
        printf("%s: %s, %d checks, %d failed\n", suite, t_fails ? "FAILED" : "ok", t_checks, t_fails); \
        return t_fails ? 1 : 0;                                               \
    } while (0)
#endif
