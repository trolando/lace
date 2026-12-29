/*
 * A worker that waits long at a SYNC naps: it uses little CPU time, still
 * finds work that the thief shares later, and still takes part in a new
 * frame. In the performance idle mode it spins.
 */
#include <lace.h>
#include <stdio.h>
#include <time.h>
#if defined(_WIN32)
#include <windows.h>
#endif

static double cpu_ms(void)
{
#if defined(_WIN32)
    FILETIME created, ended, kernel, user;
    GetProcessTimes(GetCurrentProcess(), &created, &ended, &kernel, &user);
    return ((double)(((uint64_t)kernel.dwHighDateTime << 32) + kernel.dwLowDateTime) +
            (double)(((uint64_t)user.dwHighDateTime << 32) + user.dwLowDateTime)) / 1e4;
#else
    struct timespec t;
    clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &t);
    return (double)t.tv_sec * 1e3 + (double)t.tv_nsec / 1e6;
#endif
}

static atomic_int helped, framed;

VOID_TASK_1(work, int, owner)
{
    if ((int)LACE_WORKER_ID != owner) atomic_fetch_add(&helped, 1);
    lace_sleep_us(2000);
}

VOID_TASK_0(frame)
{
    atomic_fetch_add(&framed, 1);
}

/* Sleeps, so that all CPU time is that of the worker that waits */
VOID_TASK_0(stolen)
{
    lace_sleep_us(300000);
    TOGETHER(frame);
    for (int i = 0; i < 40; i++) SPAWN(work, (int)LACE_WORKER_ID);
    for (int i = 0; i < 40; i++) SYNC(work);
}

VOID_TASK_0(root)
{
    Task *t = __lace_dq_head;
    SPAWN(stolen);
    LACE_MAKE_ALL_SHARED(); // it is private until then
    while (!TASK_IS_STOLEN(t)) {}
    SYNC(stolen);
}

static double run(lace_idle_mode mode)
{
    atomic_store(&helped, 0);
    atomic_store(&framed, 0);
    lace_set_idle_mode(mode);
    lace_start(2, 0);
    const double start = cpu_ms();
    RUN(root);
    const double used = cpu_ms() - start;
    lace_stop();
    return used;
}

int main(void)
{
    int failed = 0;
    const double naps = run(LACE_IDLE_BALANCED);
    if (atomic_load(&helped) == 0) { printf("the waiting worker found no work\n"); failed = 1; }
    if (atomic_load(&framed) != 2) { printf("%d workers in the frame, expected 2\n", atomic_load(&framed)); failed = 1; }
    const double spins = run(LACE_IDLE_PERFORMANCE);
    printf("CPU time: %.0f ms with naps, %.0f ms without\n", naps, spins);
#if LACE_BACKOFF && !defined(_WIN32) /* without a high-resolution timer, Windows spins for short sleeps */
    if (naps > 150) { printf("the waiting worker does not nap\n"); failed = 1; }
#endif
    return failed;
}
