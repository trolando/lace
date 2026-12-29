/*
 * Requests of thieves for work (movesplit): a request for one time makes the
 * next SPAWN share, a standing one all SPAWNs until the next SYNC. One worker,
 * so that nothing is stolen; the test sets the request itself.
 */
#include <lace.h>
#include <stdio.h>

static int failed;

static void check(const char *what, long got, long want)
{
    if (got == want) return;
    printf("%s: %ld, expected %ld\n", what, got, want);
    failed = 1;
}

TASK_1(int, leaf, int, n)
{
    return n;
}

static long shared(WorkerP *w)
{
    return w->split - w->dq;
}

VOID_TASK_0(root)
{
    Worker *wt = lace_worker_public_of(__lace_worker);
    Task *const base = __lace_dq_head;

    SPAWN(leaf, 1);
    const long first = shared(__lace_worker);
    SPAWN(leaf, 2);
    SPAWN(leaf, 3);
    check("shared without a request", shared(__lace_worker), first);

    wt->movesplit = LACE_REQUEST_ONCE;
    SPAWN(leaf, 4);
    check("the request after a SPAWN", wt->movesplit, 0);
    const long once = shared(__lace_worker);
    if (once <= first) { printf("a request shares nothing\n"); failed = 1; }
    SPAWN(leaf, 5);
    check("shared after the request", shared(__lace_worker), once);

    wt->movesplit = LACE_REQUEST_STANDING;
    long before = once;
    for (int i = 6; i <= 9; i++) {
        SPAWN(leaf, i);
        check("a standing request after a SPAWN", wt->movesplit, LACE_REQUEST_STANDING);
        if (shared(__lace_worker) <= before) { printf("SPAWN %d shares nothing\n", i); failed = 1; }
        before = shared(__lace_worker);
    }

    /* Newest first; the first SYNC ends the request */
    for (int i = 9; i >= 1; i--) {
        check("the result", SYNC(leaf), i);
        check("a standing request after a SYNC", wt->movesplit, 0);
    }
    check("the head", __lace_dq_head - base, 0);
}

int main(void)
{
    lace_start(1, 0);
    RUN(root);
    lace_stop();
    if (!failed) printf("ok\n");
    return failed;
}
