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

TASK(void, work, int, owner)

void work_CALL(lace_worker* lw, int owner)
{
    if ((int)lw->worker != owner) atomic_fetch_add(&helped, 1);
    lace_sleep_us(2000);
}

TASK(void, frame)

void frame_CALL(lace_worker* lw)
{
    (void)lw;
    atomic_fetch_add(&framed, 1);
}

/* Sleeps, so that all CPU time is that of the worker that waits */
TASK(void, stolen)

void stolen_CALL(lace_worker* lw)
{
    lace_sleep_us(300000);
    frame_TOGETHER();
    for (int i = 0; i < 40; i++) work_SPAWN(lw, (int)lw->worker);
    for (int i = 0; i < 40; i++) work_SYNC(lw);
}

TASK(void, root)

void root_CALL(lace_worker* lw)
{
    lace_task *t = stolen_SPAWN(lw);
    lace_make_all_shared(); // it is private until then
    while (!lace_is_stolen_task(t)) {}
    stolen_SYNC(lw);
}

static double run(lace_idle_mode mode)
{
    atomic_store(&helped, 0);
    atomic_store(&framed, 0);
    lace_set_idle_mode(mode);
    lace_start(2, 0, 0);
    const double start = cpu_ms();
    root();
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
