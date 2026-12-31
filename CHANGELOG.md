# Changelog

All notable changes to Lace will be documented in this file.

## [2.11.0] - 2026-12-31

### Changed

- Idle workers use less CPU time when many of them look for the work of a few:
  the more workers search, the sooner they sleep. A thief wakes other workers
  only for tasks that the searching workers cannot take already.
- A worker that waits long (1 ms) at a `SYNC` for a stolen task naps between
  its looks for work, instead of spinning. In the performance idle mode it
  still spins (`test_join_nap`).
- Bursts of tasks, and programs with a few large tasks, get more workers to
  work sooner: a worker that looks for work can ask another one to share all
  the tasks that it spawns until its next `SYNC`, instead of only the next one
  (`test_request`).

## [2.10.0] - 2026-12-22

### Changed

- A worker that waits at a `SYNC` for a stolen task finds more work to help
  with. If the thief had nothing to share, it only tried the worker that the
  thief itself waited for, and so on. Now it tries every worker that stole a
  part of the awaited task, also while the thief is busy. Programs in which
  many workers wait for each other take less time and less CPU time.
  Programs need no change (`test_stolen_task`).

### Fixed

- macOS: `lace_stop` could free the stack of a worker thread that had not
  completely ended, which crashed the program.

## [2.9.2] - 2026-12-17

### Changed

- `lace_start` returns once all workers are set up. It used to return after
  creating the first worker, while the others still started, so a program's
  first task, and any clock started right after `lace_start`, waited for
  them.

## [2.9.1] - 2026-12-11

### Fixed

- A task with a `long double` or another type that needs 16-byte alignment
  was misaligned when called from outside Lace or with NEWFRAME or TOGETHER,
  which put the task in an 8-byte aligned `lace_task` on the stack; the
  compiler may then use instructions that crash on a misaligned address. A
  `lace_task` is now aligned to 16 bytes, and a task that needs more no
  longer compiles (`test_align`).

## [2.9.0] - 2026-12-05

### Changed

- `TOGETHER` is only for void tasks. Every worker runs the same task, and
  the result of one overwrote the arguments that the others still read, so
  a `TOGETHER` of a task with a result gave wrong results; it no longer
  compiles. Make such a task void.
- `lace_stop` no longer waits for tasks that other threads called, as that
  wait made every call from outside Lace slower. A program that calls tasks
  from other threads must let those calls return before it calls
  `lace_stop`. It still waits for a `lace_release_memory` in progress
  (`test_stop_release`).
- `lace_start` with a deque size of 0 now gives deques of 1 048 576 tasks.
  2.3.0 announced that default, but `lace_start` still used 100 000. A
  program with very deep recursion now runs where it ran out of deque
  before; the deque is virtual memory, so only the pages in use take memory.
- Mistakes that hung or read freed memory now stop the program with an
  error: `lace_stop` while Lace does not run, calling a task from outside
  Lace while Lace does not run, and a NEWFRAME or TOGETHER after a worker
  left. `lace_worker_count` returns 0 after `lace_stop`.
- A task whose result or arguments need more alignment than a `lace_task`
  no longer compiles; such a task was misaligned in the deque. `lace_start`
  stops with an error for a deque too large for its 32-bit indices.
- NEWFRAME and TOGETHER, such as in Sylvan's garbage collection, take less
  time, and while one worker still runs its part of a TOGETHER, the others
  sleep instead of each keeping a CPU busy. Programs need no change.
- A NEWFRAME or TOGETHER no longer waits for a task that another thread
  called just before it: workers leave such tasks for after the frame.
- Idle workers use less CPU: no spinning after a missed external task, and
  no wake-up system calls when nobody sleeps.
- In the energy mode, a worker that has not worked yet searches no longer
  than in the balanced mode.
- The build puts `lace_config.h` in `include/` of the build directory, so a
  build configured inside `src` no longer leaks its options into other
  builds; `-march=native` is only used when building for the build machine.
- Windows: short sleeps no longer keep a CPU busy, and the default worker
  count follows the calling thread's affinity, as on Linux.

### Fixed

- `TASK(void *, name, ...)` declared nothing.
- `lace_is_completed_task` did not make the task's result visible.
- A NEWFRAME or TOGETHER could crash on a spurious CAS failure.
- `lace_release_memory` could return before all workers released, and
  could use freed memory when run during `lace_stop`.
- A buffer overflow with a `LACE_PIN` list that repeats CPUs; CPU numbers
  above 65535 are rejected.
- On 32-bit Linux with a 64-bit `time_t`, idle workers polled instead of
  sleeping.
- Two rare lost wake-ups of sleeping workers (idle loop and barrier).
- The tables of the workers' packages stayed allocated after `lace_stop`.
- The scratch arena's bounds checks could overflow.
- `lace_is_running` had a data race with `lace_start` and `lace_stop`.
- macOS: idle workers lost priority when they yielded, which could delay a
  NEWFRAME by up to 10 ms on a busy machine.
- Windows: the clock overflowed after 21 days of uptime, very long sleeps
  could become infinite, and ARM64EC builds failed.
- FreeBSD: the default worker count ignored the calling thread's affinity.

### Added

- CI cross-compiles for ARMv7.

## [2.8.1] - 2026-11-17

### Fixed

- A worker inside a NEWFRAME or TOGETHER started external tasks of other
  threads, so an operation could start in the middle of a stop-the-world
  frame such as Sylvan's garbage collection; workers in a frame now leave
  external tasks for after it (`test_frame_external`).

## [2.8.0] - 2026-11-17

### Changed

- Each sleeping worker waits on its own futex word, and a waker wakes chosen
  sleepers, the lowest-numbered first (with pinned workers on several
  packages, the packages in turn): one shared word caused wake storms at
  96-192 workers. The globals of the idle path have their own cache lines.
- An idle worker searches while its search balance is positive. Searching
  spends it; an external task that the steal loop takes, and a stolen task
  that is worthwhile (not a crumb), earns 8 times (in the balanced mode) its
  useful time: its run time without the search in leapfrog. NEWFRAME and
  TOGETHER interrupts count for neither, also not for a crumb: a NEWFRAME's
  own steal loop accounts for its time, and the TOGETHER task of an
  interrupted worker, as the initiator's wait for the others, earns nothing.
  The balance stays within 1 ms either way (in the balanced mode): workers
  that find work search through gaps, workers that find only crumbs soon
  sleep. A searching worker pauses between steal attempts and yields the CPU
  every 5 us. The steal loop also spends the search of its last round when it
  ends.
- With pinned workers on Linux, a thief with a peer on its own package
  (socket) picks a worker there for 75% of its random steal attempts, the
  rest pick from all workers; and
  wake-ups take the packages in turn.
- A thief whose previous steal was a crumb wakes no sleepers for its
  victim's remaining tasks (it still does when no sentinel watches), and
  does not prefer that victim next.

### Added

- Idle modes, chosen with `lace_set_idle_mode()` or the environment variable
  `LACE_IDLE`: `energy` searches less (16 us per other worker, at most 1 ms)
  and keeps one sentinel, for less CPU time; `performance` searches through
  gaps of up to 10 ms, for the fastest response; `balanced`, the default, is
  the idle path above.
- The benchmarks `dsyrk-lace` and `dsyrk-seq`: a tiled DSYRK (C = C - A A^T
  in b x b tiles), coarse regular tasks as in tiled linear algebra.

### Fixed

- `lace_stop()` and `lace_release_memory()` did not wake napping sentinels,
  so they waited for the naps to end, up to a timer tick on Windows, and a
  sentinel could start a nap just after a release. Lace now wakes them, and
  a sentinel does not start a nap while a release is pending.
- A worker that had just decided to sleep could miss the wake-up for an
  external task that another worker took, so the task ran without helpers
  until a futex timeout, up to 100 ms. The worker now checks again after it
  counts itself as sleeping.
- A worker that ran a TOGETHER task after it came from its idle loop still
  counted as idle, so sentinels could retire and sleeping workers miss the
  work that the task spawned. It now counts as busy.
- A worker that kept losing the race for waiting external tasks skipped its
  backoff: during a stream of external calls it could search without limit.
  It now backs off as after any failed steal (but not yet after a lookup
  that follows a sleep).

## [2.7.1] - 2026-11-15

### Fixed

- When the task of a NEWFRAME completed, Lace did not wake the workers that
  had fallen asleep inside the frame, so the frame waited for their futex
  timeouts: several milliseconds per frame, minutes for programs with frequent
  frames such as Sylvan's garbage collection. Lace now wakes them
  (`test_frame_wake`).
- When a NEWFRAME or TOGETHER started, or a NEWFRAME's task completed, Lace
  did not wake napping sentinels, so the frame waited for their nap to end: up
  to a timer tick on Windows, about 11 ms per frame. Lace now wakes them, and
  a sentinel does not start a nap while a frame is pending or ending.

## [2.7.0] - 2026-11-08

### Fixed

- In a NEWFRAME (also one started in a TOGETHER), a worker that went into deep
  idle in the frame's steal loop reset its scratch arena under the task it had
  interrupted, which still used it: a "leaked scratch" warning, then crashes
  or wrong data (seen in mCRL2 with Sylvan's garbage collection as the frame).
  The loop now resets only to the scratch it started with
  (`test_scratch_frame`).

### Removed

- `LACE_USE_HWLOC` and the hwloc code, deprecated in 2.6.0: Lace pins its
  workers itself on Linux, FreeBSD and Windows. CMake warns when the option
  is still set to ON, and ignores it.

## [2.6.0] - 2026-11-07

### Added

- `lace_start_external()`, `lace_worker_enter()`, `lace_worker_loop()` and
  `lace_worker_leave()` run Lace on the program's own threads, for example
  those of a runtime that creates its threads itself (`test_own_threads`,
  docs: "Your own threads").
- Lace pins its workers on FreeBSD (13.1 or later) as on Linux, with the CPU
  topology from the sysctl `kern.sched.topology_spec`.
- Lace pins its workers on Windows, within the processor group of the thread
  that calls `lace_start`, with the topology from
  `GetLogicalProcessorInformationEx`.

### Changed

- SPAWN no longer executes a memory fence: the tasks are published by a
  release store when the split point moves up. On ARM this removes a full
  barrier from every spawn (fib and nqueens 3-5% faster at 8 workers on an
  M1 Pro); on x86 the code is unchanged.
- `LACE_NATIVE_OPT` (`-march=native`) is ON by default only when Lace is the
  top-level project, so programs that include Lace stay portable.
- `lace_start` reads the cores and packages of the CPUs for pinning once per
  process (on Windows again when it runs in another processor group than the
  last time), and fewer files (one per core and one per package
  instead of two per CPU): on Linux machines with many CPUs a start took
  1-3 ms, mostly reading sysfs.
- Lace creates its worker threads as a tree: each worker creates two more, so
  n workers take about log2(n) thread creations instead of n in a row.

### Deprecated

- `LACE_USE_HWLOC`: Lace pins its workers itself on Linux, FreeBSD and
  Windows, and `lace_start` takes about 50 ms less without hwloc. Binding the
  memory of the workers to their NUMA node, as hwloc does, was not faster
  than first touch by the pinned worker.

### Fixed

- A worker set up its data and deque before Lace pinned it, so first touch
  could place them on another NUMA node than the worker's (half of the
  workers on a two-socket machine); Lace now pins first (`test_numa`).
- A worker could steal from a worker still being set up, and its request to
  move the split put that worker's data on the thief's NUMA node; the
  workers now start together, at a barrier.
- On MSVC, Lace read the clock with `rdtscp`, which some (virtual) CPUs
  lack; it now uses `rdtsc`.
- CMake failed when the build directory was the source directory.
- The configuration summary was also printed when Lace is a subproject, and
  its last lines (tests, benchmarks, sanitizers) were never printed.

## [2.5.0] - 2026-11-05

### Added

- Workers are pinned by default on Linux: each to its own CPU if the
  workers fill the available cores, otherwise to all of them.
  `lace_set_pinning()`, `lace_set_pin_cpus()` and the `LACE_PIN` environment
  variable choose other modes, and the CMake option `LACE_DEFAULT_PIN` sets
  the default (`test_pin`). With hwloc, the mode `off` turns pinning off.
- A ParlayLib scheduler plugin (`contrib/parlaylib`), to run ParlayLib
  programs such as the PBBS benchmarks on Lace.
- `lace_release_memory()` gives the memory that idle workers hold back to
  the operating system (`test_release`).
- Statistics builds report the stack high-water mark of each worker (Linux
  and macOS, and FreeBSD with hwloc), and with `LACE_COUNT_STEALS` count
  leap strays.
- A test for mixed SYNC and DROP, `test_drop`.
- A test that Lace starts under an address-space limit, `test_stack_limit`.
- A utsb benchmark: uts with budget trees (`-t 4`: exactly `-n` nodes, split
  among `-m` children per node by random weights, `-s` sets how unevenly) and
  a maximum depth for binomial trees (`-d`); uts keeps its trees. Sample
  trees T6/T6L and T7/T7L; `bench.py` runs them with utsb.
- uts and utsb take a sample tree by name: `-p T3L`.

### Changed

- A worker that waits at a join no longer steals random tasks. It steals
  only from its thief and, transitively, from the workers that thief waits
  for.
- Idle workers use much less CPU. Two idle workers stay awake as sentinels
  and wake the others when work appears, so sleeping workers back off to
  100 ms instead of 1 ms.
- Idle workers no longer fight over tasks that are too small to be worth
  stealing (steal storms).
- Cheaper calls from outside Lace: `lace_run_task` spins briefly before it
  sleeps, and wake-ups are only sent to threads that sleep.
- Lace's own targets are built without stack protector and stack clash
  protection, unless `LACE_HARDENING` is set.
- Leaner steal and leapfrog code. Random victims are picked without
  division.
- SPAWN, SYNC and DROP find the worker's public struct at a fixed offset
  instead of loading a pointer.
- DROP pops a task that was not stolen inline, like SYNC.
- Larger worker stacks: explicit stack sizes are no longer clamped to
  64 MB, and the default is a 1 GB reservation per worker on 64-bit
  systems (not with MinGW). With the new option `LACE_DONT_OVERCOMMIT` the
  default is the stack limit (`ulimit -s`) clamped to 16-64 MB, as before
  (16 MB on Windows); an explicit size is used either way, at least 16 MB
  (and at most 2 GB with MSVC) (`test_stack`).
- The benchmarks print a checksum of their result.

### Removed

- The `LACE_LEAP_RANDOM` macro (random steals while waiting at a join).

### Fixed

- A single worker kept a core busy while idle (`test_idle`).
- Without hwloc, Lace ignored the affinity mask on Linux (`taskset`,
  cgroups, SLURM) and started one worker per online CPU (`test_affinity`).
- With hwloc, Lace pinned workers to cores outside the affinity mask
  (`test_pin`).
- With hwloc, every worker printed errors where the system cannot pin
  threads or bind memory (macOS); Lace now says once that it cannot pin,
  and CMake warns about it on macOS.
- Newer Clang failed to build Lace (`-Wunused-but-set-global` with `-Werror`).
- Clang 18 failed to build Lace with `-march=native` on CPUs with AVX10.1.
- Parallel regions started while the workers slept ran almost serially.
- Lace no longer consumes the program's `rand()` sequence (`test_rand`).
- `lace_start` exited the program under an address-space limit
  (`ulimit -v`); the scratch arenas now fall back to 16 MiB per worker.
- The scratch arena was missing from the API reference.
- Workers waiting at a barrier now back off like idle workers instead of
  spinning; with more threads than CPUs, the spinning made TOGETHER and
  NEWFRAME take minutes.


## [2.4.0] - 2026-06-07

### Added

- **Per-worker scratch arena.** Each worker owns a private bump-allocated
  arena backed by a virtual-memory reservation. Tasks can use
  `lace_scratch_alloc` / `lace_scratch_mark` / `lace_scratch_reset` for
  fast, contention-free task-local temporary storage. The arena commits
  pages lazily on first use and releases them back to the OS during
  deep backoff. Designed as an alternative to `alloca`/VLAs (which
  overflow without warning and are unportable to MSVC) and
  `malloc`/`free` (allocator contention dominates fine-grained
  workloads). The default reservation is 1 GiB per worker on 64-bit
  systems and 16 MiB per worker on 32-bit systems. Configurable via
  `lace_set_scratch_size` and `lace_set_scratch_band`; set the size to
  0 to disable.
- **Idle leak detection for the scratch arena.** When a worker enters
  deep idle with `scratch_top != scratch_base`, Lace warns once and
  automatically resets the arena, protecting long-running programs
  from leaking missed `lace_scratch_reset` calls.


## [2.3.2] - 2026-04-25

### Added

- Added crash handler to the test programs to get better diagnostics on
  CI failures (except FreeBSD where it causes crashes).

### Changed

- Tests now check if Lace can be installed and used correctly with pkg-config
  and CMake.
- Small adjustments to futex handling: wake up all workers if there is a
  `NEWFRAME` or `TOGETHER` task; reset backoff after yielding to an external
  task.

### Fixed

- Fixed libraries in the pkg-config files on Windows systems.
- No longer allocate program stacks with `mmap` on FreeBSD (it crashes).


## [2.3.1] - 2026-04-04

### Changed

- Replaced nanosleep-based backoff with a futex-based progressive idle
  system. Workers yield briefly, then enter `futex_wait` with a ramping
  timeout (100 µs → 1 ms). Sleeping workers are woken promptly when
  work appears (external task submission, successful steal with
  remaining work). Uses platform-native futex primitives on Linux,
  FreeBSD, macOS, and Windows.
- Various changes to reduce external task overhead: per-task semaphore
  replaced by futex on `atomic_int`, spin-before-futex on the
  completion path, load-before-exchange in slot scanning, and
  `LACE_STOLEN_LAST` to avoid spurious wake signals.
- External-task-heavy workloads (e.g., JNI bridge of NDD): 77.8 s → 25.9 s
  (3× improvement) on NQueens-12 with 20 workers. Single-worker
  external task throughput improved from 80 s to 17 s. Standard Lace
  benchmarks show no regression.
- On Windows, now requires linking with `Synchronization.lib`.


## [2.3.0] - 2026-03-27

### Added

- Generic `TASK(rtype, name, ...)` macro that dispatches to `TASK_N` or
  `VOID_TASK_N` automatically. Use `TASK(void, name, ...)` for void tasks.
  The explicit `TASK_N` and `VOID_TASK_N` macros remain available.
- New stress test `test_external` exercising concurrent external task
  submission from 8 threads with simple tasks, fibonacci tasks, and
  tree-recursive mixed workloads.

### Changed

- Default task deque size increased from 100 000 to 1 048 576 entries.
  Since deques are backed by virtual memory (`mmap` / `VirtualAlloc`),
  only pages actually touched consume physical memory.
- Backoff tuning: reduced doublings from every 100 to every 50 steal
  attempts, and lowered the sleep cap from 5 ms to 1 ms. Workers reach
  full backoff in ~51 ms instead of ~819 ms, with lower worst-case
  wake-up latency.
- Checked return values of `pthread_create`, `pthread_attr_init`,
  `pthread_attr_setstacksize`, `pthread_attr_setstack`, `getrlimit`,
  and `lace_sem_init`. All failures now produce a diagnostic message
  and exit.
- Multi-threaded external task submission: `lace_run_task` can now be called
  concurrently from up to 64 non-Lace threads without contention on a single
  atomic slot.
- Worker thread stacks are now explicitly allocated with `mmap` (Unix) or
  `hwloc_alloc_membind` (when hwloc is enabled), with a guard page at the
  low end. On NUMA systems this ensures stack pages are placed on the
  correct memory node via first-touch policy or explicit hwloc binding.

### Removed

- Retired the `LACE_USE_MMAP` CMake option. Deques are now always
  allocated with `mmap` or `VirtualAlloc`.

### Fixed

- Removed unnecessary TLS lookups (`lace_get_worker()`) in the steal
  loop and worker thread where the worker pointer was already available
  as a local variable.


## [2.2.4] - 2026-03-25

### Added

-  The `BUILD_SHARED_LIBS` CMake option now controls if the library is shared or static.

## [2.2.3] - 2026-03-24

### Changed

- Improved GitHub actions, also added FreeBSD actions.

### Fixed

- Compilation error in FreeBSD.


## [2.2.2] - 2026-03-24

### Changed

- Documentation now via Doxygen and Sphinx.

### Fixed

- Fixed compilation on systems without `CLOCK_MONOTONIC_RAW`.
- Fixed several more compilation warnings and 32-bit systems.


## [2.2.1] - 2026-03-06

### Added

- Every task now comes with a `_DROP` function that discards the result of a stolen task
  or skips executing the task if it is not yet stolen (instead of `_SYNC`).

### Removed

- Removed the undocumented run-exclusive feature.

### Changed

- Minor changes to the core algorithm to bring it in line with earlier descriptions.
- Improvements to atomic memory ordering in the core algorithm.


## [2.2.0] - 2026-03-05

### Added

- Sanitize options for when Lace is the top project.

### Removed

- Using `lace_suspend` and `lace_resume` has worse outcomes than letting the
  threads sleep when idle (via `LACE_BACKOFF`). An attempt to redesign this
  functionality also exposed a race condition in the main worker loop, so it was
  easier to just remove the entire functionality as it's practically obsolete.

### Changed

- When building as a top project, will now default to `Release` build type.

### Fixed

- Fixed a lot of warnings from the compiler and from sanitizers.


## [2.1.0] - 2026-02-22

### Added

- Full support for Windows with the MSVC compiler, i.e., without MSYS2 or POSIX.
- Option `LACE_BACKOFF` (default `ON`) to let idle threads sleep if there is no work.
- Method `lace_is_running` returns `1` if Lace is running, or `0` if not.

### Changed

- Rewrote the `lace_rng` so it can be used on 32-bit systems.


## [2.0.3] - 2025-08-05

In addition to the API-breaking change in 2.0.2, since we're still barely into
2.0 anyway, I'm going to change the naming for lace14. Now, we have `lace.h`
which has 64-byte task structs, then `lace32.h` has 32-byte task structs and
`lace128.h` has 128-byte task structs. On a 64-bit system with 8-byte pointers,
it is likely that `lace32` is too small, but on 32-bit systems with 4-byte
pointers and maybe a 32-byte cache line, `lace32` might perform a bit better.

### Added

- By default, Lace will now build with `-march=native` and with no PIC. This
  can be controlled with CMake settings.
- A test program for `lace_barrier` called `test_barrier`.

### Changed

- Improved handling of different sizes of pointers and cache lines on different
  architectures, such as 32-bit vs 64-bit, and cache line sizes such as 32
  bytes, 64 bytes and 128 bytes.
- The `lace.h` header now allows tasks with up to 10 parameters, as long as
  they still fit in the 64-byte tasks. This is checked during compilation.

### Fixed

- The benchmarks now use an `int` for the return value of `getopt` rather than
  a `char`. On some systems, a `char` is `unsigned` by default, so we need to
  have `int` to compare to `-1`.
- Addressed potential problems with `lace_barrier` and weak memory systems.


## [2.0.2] - 2025-08-01

Technically this is an API-breaking change, but since we have practically few
users and this is rather quick after the release of 2.0.0 anyway, I'll mark it
as a patch update.

I realized when working on Sylvan that it is much better to use something like
`pfib_CALL` for calling a task from inside Lace (which is typically developer-
facing) and have `pfib(..)` instead of `pfib_RUN(..)` to run a task from a
non-Lace thread. This way, an API can look cleaner and a library user does not
need to concern themselves with adding `_RUN` to every call.

Also removed some of the CamelCase style structs in favor of more traditional
C-style: `lace_worker`, `lace_task`, etc.


## [2.0.1] - 2025-07-31

### Added

- the `_SPAWN` functions now return a pointer to the created task.


## [2.0.0] - 2025-07-28

This is a major rewrite of the Lace API. The goal is to make the framework more
intuitive to work with by reducing the amount of macro-style code. For example, 
instead of `SPAWN(fib, 40)` we write `fib_SPAWN(lace, 40)`. In most cases, the 
performance is not changed by this, except the `knapsack` benchmark, as in the 
new style the head of the deque is now stored in the worker struct in the heap, 
rather than as a register or on the program stack.
See also [#10](https://github.com/trolando/lace/pull/10).

### Added

- Documentation is much improved now.
- Added a more 'proper' Changelog (this file).
- Added a large number of benchmarks from the Nowa repository.

### Changed

- Significant API-breaking rewrite to be a bit more user-friendly.
- Changed algorithm for `lace_rng` from lcg to lehmer64.
- `lace_start` now takes three parameters: the number of workers, the size of
  the task deque, the size of the program stack. There are reasonable defaults
  for the size of the task deque (100K) and program stack (16M).
- Improved algorithm to determine which cores to pin threads to with `hwloc`

### Fixed

- The flags `LACE_USE_HWLOC` and `LACE_USE_MMAP` were ignored because they were
  not propagated in the config header. This is now fixed.
- Correctly set the program stack size to at least 16M


## [1.4.2] - 2023-11-18

### Added

- Once again install pkg-config files.


## [1.4.1] - 2023-10-25

### Added

- Allow installing Lace again.

### Fixed

- Several "pedantic" warnings are now solved.


## [1.4.0] - 2023-03-19

## Added

- Improved support for Windows and added windows tests to the GitHub CI script.
- When suspended and a task is queued (via `RUN`), Lace now automatically
  resumes until the task is finished, then suspends again.

## Changed

- Don't use `thread_local` from `threads.h` since it's reportedly unreliable.
- Now allocate memory with `aligned_alloc` instead of `posix_memalign`.
- The `pi` benchmark now uses a local rng rather than `rand_r`.

## Fixed

- If `mmap` is not found, automatically disable `LACE_USE_MMAP`.
- Fixed Windows implementation of getting the number of processors.


## [1.3.1] - 2022-09-04

Lace no longer automatically generates the header files when building; instead,
the generated header files are part of the repository.


## [1.3.0] - 2022-09-04


## [1.2] - 2021-06-19


## [1.1] - 2021-04-17

In this new version of Lace, it is no longer possible to use the current thread
as a Lace thread.

Instead, `lace_start` starts the worker threads, `lace_stop` stops the worker
threads.
Then use `RUN(...)` to run a Lace task from outside Lace.

Only use `LACE_ME` and `CALL` macros from inside a Lace thread, i.e., if you are
running deep inside some Lace task.init

To use Lace:
- make new tasks like in the benchmark examples: `VOID_TASK_n` for tasks that
  don't return values and have `n` parameters, and `TASK_n` otherwise
- you can separate the `TASK_DECL_n` for header files and `TASK_IMPL_n` for
  implementation files if you want that
- to have Lace run a Lace task, use `RUN(taskname, param1, param2, ...)`
- if `RUN` is used from a Lace thread, this is detected and the Lace thread runs
  the task
- when using `RUN`, the current thread halts until the task is completed
- use macros `SPAWN`, `SYNC`, `CALL` from inside a Lace task to spawn/sync/call other
  Lace tasks
- if you are in a Lace worker thread but not a Lace task, use `LACE_ME` before
  using `SPAWN`/`SYNC`/`CALL`
- use `lace_suspend` and `lace_resume` to temporarily halt Lace workers
- use `lace_stop` (not while threads are suspended) to end Lace workers and
  reclaim memory


## [1.0] - 2017-02-02
