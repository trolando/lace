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

TASK(int, leaf, int, n)

int leaf_CALL(lace_worker* lw, int n)
{
    (void)lw;
    return n;
}

static long shared(lace_worker *lw)
{
    return lw->split - lw->dq;
}

TASK(void, root)

void root_CALL(lace_worker* lw)
{
    lace_worker_public *wt = lace_worker_public_of(lw);
    lace_task *const base = lw->head;

    leaf_SPAWN(lw, 1);
    const long first = shared(lw);
    leaf_SPAWN(lw, 2);
    leaf_SPAWN(lw, 3);
    check("shared without a request", shared(lw), first);

    wt->movesplit = LACE_REQUEST_ONCE;
    leaf_SPAWN(lw, 4);
    check("the request after a SPAWN", wt->movesplit, 0);
    const long once = shared(lw);
    if (once <= first) { printf("a request shares nothing\n"); failed = 1; }
    leaf_SPAWN(lw, 5);
    check("shared after the request", shared(lw), once);

    wt->movesplit = LACE_REQUEST_STANDING;
    long before = once;
    for (int i = 6; i <= 9; i++) {
        leaf_SPAWN(lw, i);
        check("a standing request after a SPAWN", wt->movesplit, LACE_REQUEST_STANDING);
        if (shared(lw) <= before) { printf("SPAWN %d shares nothing\n", i); failed = 1; }
        before = shared(lw);
    }

    /* Newest first; the first SYNC ends the request */
    for (int i = 9; i >= 1; i--) {
        check("the result", leaf_SYNC(lw), i);
        check("a standing request after a SYNC", wt->movesplit, 0);
    }
    check("the head", lw->head - base, 0);
}

int main(void)
{
    lace_start(1, 0, 0);
    root();
    lace_stop();
    if (!failed) printf("ok\n");
    return failed;
}
