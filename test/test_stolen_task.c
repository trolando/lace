/*
 * A stolen task keeps its function pointer, right after SPAWN and when it is
 * completed. The garbage collector of Sylvan relies on that: it marks the
 * result of a completed stolen task only if t->f is still the function that
 * it read after the SPAWN.
 */
#include <lace.h>
#include <stdio.h>

static atomic_int stolen, lost;

TASK_1(int, leaf, int, n)
{
    volatile int x = 0;
    for (int i = 0; i < n; i++) x += i;
    return n;
}

VOID_TASK_1(root, int, rounds)
{
    for (int r = 0; r < rounds; r++) {
        Task *t[8];
        for (int i = 0; i < 8; i++) {
            t[i] = __lace_dq_head;
            SPAWN(leaf, 2000);
            for (volatile int d = 0; d < (r & 63) * 8; d++) {}
            if (t[i]->f != leaf_WRAP) atomic_fetch_add(&lost, 1);
        }
        for (volatile int d = 0; d < 40000; d++) {}
        for (int i = 0; i < 8; i++) {
            if (!TASK_IS_STOLEN(t[i])) continue;
            atomic_fetch_add(&stolen, 1);
            if (TASK_IS_COMPLETED(t[i]) && t[i]->f != leaf_WRAP) atomic_fetch_add(&lost, 1);
        }
        for (int i = 0; i < 8; i++) SYNC(leaf);
    }
}

int main(void)
{
    lace_start(4, 0);
    RUN(root, 2000);
    lace_stop();
    printf("%d stolen tasks, function lost %d times\n", atomic_load(&stolen), atomic_load(&lost));
    return atomic_load(&lost) == 0 ? 0 : 1;
}
