/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef TEST_FRAMEWORK_H
#define TEST_FRAMEWORK_H

#include <stdio.h>
#include <string.h>

extern int g_pass, g_fail;

#define TEST(name, cond) do { \
    if (cond) { g_pass++; } \
    else { \
        g_fail++; \
        fprintf(stderr, "  FAIL: %s (line %d)\n", name, __LINE__); \
    } \
} while(0)

#define TEST_STR(name, got, exp) do { \
    const char *__g = (got); const char *__e = (exp); \
    if (__g && __e && strcmp(__g, __e) == 0) { g_pass++; } \
    else { \
        g_fail++; \
        fprintf(stderr, "  FAIL: %s\n    got: '%s'\n    exp: '%s'\n", \
                name, __g ? __g : "(null)", __e ? __e : "(null)"); \
    } \
} while(0)

#define TEST_INT(name, got, exp) do { \
    long long __g = (long long)(got); \
    long long __e = (long long)(exp); \
    if (__g == __e) { g_pass++; } \
    else { \
        g_fail++; \
        fprintf(stderr, "  FAIL: %s\n    got: %lld\n    exp: %lld\n", \
                name, __g, __e); \
    } \
} while(0)

#define TEST_DBL(name, got, exp, eps) do { \
    double __g = (double)(got); \
    double __e = (double)(exp); \
    if (__g > __e - (eps) && __g < __e + (eps)) { g_pass++; } \
    else { \
        g_fail++; \
        fprintf(stderr, "  FAIL: %s\n    got: %f\n    exp: %f\n", \
                name, __g, __e); \
    } \
} while(0)

static inline void test_summary(const char *suite)
{
    printf("[%s] pass=%d fail=%d\n", suite, g_pass, g_fail);
}

#endif
