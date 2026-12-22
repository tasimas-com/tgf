#pragma once
#include <cstdio>

inline int g_failures = 0;
#define CHECK(x)                                                        \
    do {                                                                \
        if (!(x)) {                                                     \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #x);    \
            ++g_failures;                                               \
        }                                                               \
    } while (0)
#define TEST_MAIN_END                                \
    if (g_failures == 0) std::puts("all passed");    \
    return g_failures == 0 ? 0 : 1
