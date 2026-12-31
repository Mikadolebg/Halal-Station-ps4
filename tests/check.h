#ifndef HALAL_CHECK_H
#define HALAL_CHECK_H

#include <stdio.h>

/* Minimal test support: CHECK counts and reports failures; a test program
   returns check_failures() as its exit status. */
static int g_check_failures;
static int g_check_count;

#define CHECK(cond)                                                                 \
    do                                                                              \
    {                                                                               \
        __atomic_fetch_add(&g_check_count, 1, __ATOMIC_RELAXED);                    \
        if(!(cond))                                                                 \
        {                                                                           \
            __atomic_fetch_add(&g_check_failures, 1, __ATOMIC_RELAXED);             \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
        }                                                                           \
    } while(0)

#define CHECK_EQ_INT(a, b)                                                                             \
    do                                                                                                 \
    {                                                                                                  \
        long long check_a = (long long)(a), check_b = (long long)(b);                                  \
        __atomic_fetch_add(&g_check_count, 1, __ATOMIC_RELAXED);                                       \
        if(check_a != check_b)                                                                         \
        {                                                                                              \
            __atomic_fetch_add(&g_check_failures, 1, __ATOMIC_RELAXED);                                \
            fprintf(stderr, "%s:%d: %s == %lld, expected %lld\n", __FILE__, __LINE__, #a, check_a, check_b); \
        }                                                                                              \
    } while(0)

static inline int check_report(const char* name)
{
    printf("%s: %d checks, %d failed\n", name, g_check_count, g_check_failures);
    return g_check_failures != 0;
}

#endif
