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
#elif defined(__APPLE__)
#include <mach/mach.h>
#endif

/*
 * lace_start returns once all workers are set up. The workers create each
 * other as a tree (worker i creates 2i+1 and 2i+2), so before, lace_start
 * returned while most of them did not exist yet. Where the test can count
 * the threads of the process (Linux, macOS), all n workers must exist right
 * after lace_start; elsewhere it only starts and stops Lace repeatedly.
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

/* A small deque: the default reserves more address space than 64 workers
 * have on a 32-bit system */
#define DQ_SIZE 4096

TASK(int, one)
int one_CALL(lace_worker* lw)
{
    (void)lw;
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
    lace_start(1, DQ_SIZE, 0);
    lace_stop();
    wait_threads(initial);
    const int before = count_threads();
#if UINTPTR_MAX > 0xFFFFFFFFu
    const unsigned int sizes[] = {1, 2, 7, 64};
#else
    const unsigned int sizes[] = {1, 2, 7, 16}; /* address space */
#endif
    for (unsigned int s = 0; s < sizeof(sizes) / sizeof(sizes[0]); s++) {
        for (int cycle = 0; cycle < 20; cycle++) {
            wait_threads(before);
            lace_start(sizes[s], DQ_SIZE, 0);
            const int now = count_threads();
            if (before >= 0 && now < before + (int)sizes[s]) {
                printf("after lace_start(%u): %d threads, expected at least %d (cycle %d)\n",
                    sizes[s], now, before + (int)sizes[s], cycle);
                return 1;
            }
            if (one() != 1) {
                printf("a task after lace_start(%u) failed\n", sizes[s]);
                return 1;
            }
            lace_stop();
        }
    }
    printf("test_start_ready: ok%s\n", before < 0 ? " (threads not counted on this platform)" : "");
    return 0;
}
