#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include <lace.h>

#include "test_crash_handler.h"

/* Tasks with types that need 16-byte alignment on x86-64 and aarch64. RUN,
 * NEWFRAME and TOGETHER put such a task in a local lace_task, which must be
 * aligned for it: the compiler may copy these types with aligned SSE moves. */

TASK(long double, half, long double, x)
long double half_CALL(lace_worker* lw, long double x)
{
    (void)lw;
    return x / 2;
}

TASK(long double, sum_halves, int, n)
long double sum_halves_CALL(lace_worker* lw, int n)
{
    if (n == 0) return 0;
    half_SPAWN(lw, (long double)n);
    long double rest = sum_halves_CALL(lw, n - 1);
    return half_SYNC(lw) + rest;
}

TASK(long double, half_newframe, long double, x)
long double half_newframe_CALL(lace_worker* lw, long double x)
{
    (void)lw;
    return half_NEWFRAME(x);
}

/* On 32-bit targets, a type that needs more alignment than two pointers is
 * rejected (it would move the arguments in the task) */
#if UINTPTR_MAX > 0xFFFFFFFFu

typedef struct { alignas(16) double v[2]; } pair;

TASK(pair, swap, pair, p)
pair swap_CALL(lace_worker* lw, pair p)
{
    (void)lw;
    pair r = {{ p.v[1], p.v[0] }};
    return r;
}

TASK(pair, swap_newframe, pair, p)
pair swap_newframe_CALL(lace_worker* lw, pair p)
{
    (void)lw;
    return swap_NEWFRAME(p);
}

static _Atomic(int) together_count;

TASK(void, check_pair, pair, p)
void check_pair_CALL(lace_worker* lw, pair p)
{
    (void)lw;
    if (p.v[0] == 5.0 && p.v[1] == 6.0) atomic_fetch_add(&together_count, 1);
}

TASK(void, check_pair_together, pair, p)
void check_pair_together_CALL(lace_worker* lw, pair p)
{
    (void)lw;
    check_pair_TOGETHER(p);
}

#endif

static int failures = 0;

static void check(int ok, const char *what)
{
    if (!ok) {
        fprintf(stderr, "FAIL: %s\n", what);
        failures++;
    }
}

int main(void)
{
    crash_handler_install();

    lace_start(4, 0, 0);

    check(alignof(lace_task) >= 16, "lace_task is aligned to 16 bytes");

    check(half(3.0L) == 1.5L, "RUN with a long double");
    check(sum_halves(100) == 2525.0L, "SPAWN and SYNC with a long double");
    check(half_newframe(5.0L) == 2.5L, "NEWFRAME with a long double");

#if UINTPTR_MAX > 0xFFFFFFFFu
    pair p = {{ 1.0, 2.0 }};
    pair r = swap(p);
    check(r.v[0] == 2.0 && r.v[1] == 1.0, "RUN with a 16-byte aligned struct");

    pair q = {{ 3.0, 4.0 }};
    pair s = swap_newframe(q);
    check(s.v[0] == 4.0 && s.v[1] == 3.0, "NEWFRAME with a 16-byte aligned struct");

    pair t = {{ 5.0, 6.0 }};
    check_pair_together(t);
    check(atomic_load(&together_count) == (int)lace_worker_count(), "TOGETHER with a 16-byte aligned struct");
#endif

    lace_stop();

    if (failures) return 1;
    printf("test_align: all checks passed\n");
    return 0;
}
