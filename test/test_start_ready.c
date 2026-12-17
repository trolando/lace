#if defined(__linux__)
#define _GNU_SOURCE
#endif

#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>

#include <lace.h>

#include "test_crash_handler.h"

#if defined(__linux__) || defined(__APPLE__)
#include <time.h>
#endif
#if defined(__linux__)
#include <dirent.h>
#include <sched.h>
#elif defined(__APPLE__)
#include <mach/mach.h>
#endif

/*
 * lace_start returns once all workers are set up. Before, it returned once
 * it had created their threads, while the last of them still set up (pinning
 * comes first, then the worker data, then the startup barrier): a window of
 * microseconds that this test cannot catch reliably. It checks the guarantee:
 * right after lace_start, all n worker threads exist (Linux, macOS), and on
 * Linux, with LACE_PIN_CPU and no more workers than CPUs, every one is pinned
 * to its CPU. Elsewhere it only starts and stops Lace repeatedly.
 */

/* The number of threads of this process, or -1 if the test cannot count them */
static int
count_threads(void)
{
#if defined(__linux__)
    DIR *d = opendir("/proc/self/task");
    if (d == NULL) return -1;
    int n = 0;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        if (e->d_name[0] != '.') n++;
    }
    closedir(d);
    return n;
#elif defined(__APPLE__)
    thread_act_array_t list;
    mach_msg_type_number_t n;
    if (task_threads(mach_task_self(), &list, &n) != KERN_SUCCESS) return -1;
    for (mach_msg_type_number_t i = 0; i < n; i++) mach_port_deallocate(mach_task_self(), list[i]);
    vm_deallocate(mach_task_self(), (vm_address_t)list, n * sizeof(*list));
    return (int)n;
#else
    return -1;
#endif
}

#if defined(__linux__)
static int
by_tid_desc(const void *a, const void *b)
{
    const int x = *(const int *)a, y = *(const int *)b;
    return (x < y) - (x > y);
}

/* The threads of this process whose affinity is a single CPU. The newest
 * threads (highest ids) are checked first: they are the last to set up. */
static int
count_pinned(void)
{
    int tids[1024], n = 0;
    DIR *d = opendir("/proc/self/task");
    if (d == NULL) return -1;
    struct dirent *e;
    while ((e = readdir(d)) != NULL && n < 1024) {
        if (e->d_name[0] != '.') tids[n++] = atoi(e->d_name);
    }
    closedir(d);
    qsort(tids, (size_t)n, sizeof(int), by_tid_desc);
    int pinned = 0;
    for (int i = 0; i < n; i++) {
        cpu_set_t cs;
        if (sched_getaffinity((pid_t)tids[i], sizeof(cs), &cs) == 0 && CPU_COUNT(&cs) == 1) pinned++;
    }
    return pinned;
}
#endif

/* A small deque: the default reserves more address space than 64 workers
 * have on a 32-bit system */
#define DQ_SIZE 4096
#if UINTPTR_MAX > 0xFFFFFFFFu
#define MAX_WORKERS 64
#else
#define MAX_WORKERS 16 /* address space */
#endif

TASK(int, one)
{
    return 1;
}

/* Wait (up to a second) until at most @p n threads are left: after
 * pthread_join, Linux may still list the thread that exited for a moment */
static void
wait_threads(int n)
{
#if defined(__linux__) || defined(__APPLE__)
    for (int i = 0; i < 10000 && count_threads() > n; i++) {
        struct timespec ts = {0, 100000};
        nanosleep(&ts, NULL);
    }
#else
    (void)n; /* the threads are not counted */
#endif
}

int
main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    crash_handler_install();

    /* The baseline after one start and stop: a sanitizer may start a thread
     * of its own when the program creates its first thread */
    const int initial = count_threads();
    lace_start(1, DQ_SIZE);
    lace_stop();
    wait_threads(initial);
    const int before = count_threads();
    const unsigned int sizes[] = {1, 2, 7, MAX_WORKERS};
    for (unsigned int s = 0; s < sizeof(sizes) / sizeof(sizes[0]); s++) {
        for (int cycle = 0; cycle < 20; cycle++) {
            wait_threads(before);
            lace_start(sizes[s], DQ_SIZE);
            const int now = count_threads();
            if (before >= 0 && now < before + (int)sizes[s]) {
                printf("after lace_start(%u): %d threads, expected at least %d (cycle %d)\n",
                    sizes[s], now, before + (int)sizes[s], cycle);
                return 1;
            }
            if (RUN(one) != 1) {
                printf("a task after lace_start(%u) failed\n", sizes[s]);
                return 1;
            }
            lace_stop();
        }
    }
#if defined(__linux__)
    /* With every worker pinned to its own CPU, all must be pinned right away */
    cpu_set_t cs;
    unsigned int ncpu = 0;
    if (sched_getaffinity(0, sizeof(cs), &cs) == 0) ncpu = (unsigned int)CPU_COUNT(&cs);
    if (ncpu > MAX_WORKERS) ncpu = MAX_WORKERS;
    if (ncpu >= 2) {
        lace_set_pinning(LACE_PIN_CPU);
        wait_threads(before);
        const int pinned_before = count_pinned();
        for (int cycle = 0; cycle < 20; cycle++) {
            wait_threads(before);
            lace_start(ncpu, DQ_SIZE);
            const int pinned = count_pinned() - pinned_before;
            if (pinned < (int)ncpu) {
                printf("after lace_start(%u): %d workers pinned, expected %u (cycle %d)\n", ncpu, pinned, ncpu, cycle);
                return 1;
            }
            lace_stop();
        }
    }
#endif
    printf("test_start_ready: ok%s\n", before < 0 ? " (threads not counted on this platform)" : "");
    return 0;
}
