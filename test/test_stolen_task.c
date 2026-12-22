/*
 * A stolen task keeps its function pointer, right after SPAWN and when it is
 * completed. The garbage collector of Sylvan relies on that: it marks the
 * result of a completed stolen task only if t->f is still the function that
 * it read after the SPAWN.
 */
#include <lace.h>
#include <stdio.h>

static atomic_int stolen, lost;

TASK(int, leaf, int, n)

int leaf_CALL(lace_worker* lw, int n)
{
    (void)lw;
    volatile int x = 0;
    for (int i = 0; i < n; i++) x += i;
    return n;
}

TASK(void, root, int, rounds)

void root_CALL(lace_worker* lw, int rounds)
{
    for (int r = 0; r < rounds; r++) {
        lace_task *t[8];
        void (*f[8])(lace_worker*, lace_task*);
        for (int i = 0; i < 8; i++) {
            t[i] = leaf_SPAWN(lw, 2000);
            f[i] = t[i]->f;
            for (volatile int d = 0; d < (r & 63) * 8; d++) {}
            if (t[i]->f != f[0]) atomic_fetch_add(&lost, 1);
        }
        for (volatile int d = 0; d < 40000; d++) {}
        for (int i = 0; i < 8; i++) {
            if (!lace_is_stolen_task(t[i])) continue;
            atomic_fetch_add(&stolen, 1);
            if (lace_is_completed_task(t[i]) && t[i]->f != f[0]) atomic_fetch_add(&lost, 1);
        }
        for (int i = 0; i < 8; i++) leaf_SYNC(lw);
    }
}

int main(void)
{
    lace_start(4, 0, 0);
    root(2000);
    lace_stop();
    printf("%d stolen tasks, function lost %d times\n", atomic_load(&stolen), atomic_load(&lost));
    return atomic_load(&lost) == 0 ? 0 : 1;
}
