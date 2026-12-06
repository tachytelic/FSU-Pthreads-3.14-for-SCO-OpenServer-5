# FSU pthreads 3.14 for OpenServer 5.0.7

**Real preemptive POSIX threads on OpenServer 5.0.7, with I/O that blocks only
the calling thread.** FSU pthreads 3.14 builds natively with GCC 3.4.6, needs
no special defines in the programs that use it, and gives the ratified
1003.1c interface.

Two patches are needed and both are here. The large one is the previous
maintainer's; the small one is ours, and fixes five bugs, four of which
stopped the library doing the one thing it exists for. **Python 3.7.17 runs
threaded against it**, which is the first real consumer and the thing that
turned up most of what follows.

## Start here

```sh
gunzip -c pthreads-3.14.tar.gz | gtar xf -     # SCO tar cannot create these dirs
cd threads
patch -p1 < patches/fsupthreads-3.14-sco507.patch
patch -p1 < patches/fsu-pthreads-3.14-sco507-extra.patch
cd src
cp Makefile.SC5 Makefile                        # header rules depend on "Makefile"
gmake CC="gcc-3.4.6 -melf -fpic -DDEF_RR" \
      CCAS="gcc-3.4.6 -melf -fpic -DDEF_RR" \
      RANLIB=":"
```

That produces `lib/libgthreads.a`, `lib/libgthreads.so` and `lib/libmalloc.a`.
Link a program with `-I threads/include` and `threads/lib/libgthreads.a`, and
nothing else: no `-D` flags, no shims.

**`-DDEF_RR` is not optional.** It is what compiles in round-robin time
slicing, and without it a CPU-bound thread is never taken off the CPU, which
also means a `sleep()` in another thread never returns. The makefile's own
option list documents it as "supports round-robin time-sliced scheduling,
only works properly when MALLOC is also defined", and `MALLOC` is already in
the shipped `CFLAGS`. The two other overrides are not the library's fault:
`CCAS` because upstream hardcodes `/usr/progressive/bin/gcc`, a compiler path
that no longer exists, and `RANLIB=":"` because OpenServer ships no `ranlib`
at all, its `ar` maintaining the archive index itself.

## Results

Eleven programmes in this directory, run on `sco` against the library built
as above. All pass.

| Test | What it establishes |
|---|---|
| `t1-correctness.c` | 4 threads, 10,000 mutex-guarded increments each: **40000 exactly** |
| `t2-preemption.c` | Two threads in **unbounded** loops both advance (a=932,307,728 b=843,741,997 in 5s), and `sleep()` in a third thread returns: **preemptive and fair** |
| `t3-blocking-read.c` | `read()` in a thread **blocks**, stays blocked for 3s, then returns the byte written: 1 byte, `'x'`, errno 0 |
| `t4-ratified-api.c` | Static `PTHREAD_MUTEX_INITIALIZER` and `PTHREAD_COND_INITIALIZER`, `pthread_cond_wait` on a statically initialised condvar, `pthread_sigmask`, `pthread_setcancelstate`, `sched_yield`, `pthread_detach` by value |
| `t5-vector-io.c` | `readv`/`writev` in a thread: scatter boundaries exact across 4+6+2 into 7+5, and a bad descriptor reports `EBADF` rather than a stale errno |
| `t6-socket-threads.c` | `sendto` from a thread; `recvfrom` returning a queued datagram; `recvfrom` blocking without stalling the process |
| `t7-fd-wake-under-load.c` | A thread blocked on a descriptor is woken and gets the right byte while another thread is runnable |
| `t8-select-poll.c` | `select` reports an idle descriptor as **not** ready and a ready one as ready, and records that `poll` cannot wait at all |
| `t9-thread-stack.c` | The default thread stack is 12,288 bytes, and `pthread_attr_setstacksize` is honoured: 256 KiB used inside a 1 MiB stack |
| `t10-pipe-read.c` | Sixty reads on a pipe that each have to wait: **60 ok, 0 failed**, which is the regression test for the stray errno in 5 below |
| `socksys-probe.c` | Platform probe: 5.0.7 still answers the `SIOCSOCKSYS` ioctl the library uses for sockets |

`t6` reports FAIL on its last stage, and that is the test's own doing rather
than the library's: its wakeup check is a busy loop in `main`, so the process
is never idle, and `t7` shows what then happens. See **Deferred I/O wakeup**
below.

### Two earlier results of ours were wrong

Worth saying plainly, because the earlier version of this file led with both.

- The old `t2` gave two CPU-bound threads a **fixed** iteration limit and
  concluded "preemptive" when both reached it. Sequential execution produces
  exactly the same output. The replacement uses unbounded loops, where a
  non-zero count for each can only mean the scheduler intervened. Run against
  a build without `-DDEF_RR` it reports *not* preemptive, which is what the
  old test should have found.
- The old `t3` concluded that a blocking `read()` does not stall the process,
  on the strength of the reader having returned. It had returned immediately
  with `-1` and `EAGAIN`, having never blocked at all. The replacement checks
  the return value and the byte.

Both now pass for real, but only because of the `errno` fix below. On the
library as the maintainer left it, neither would.

## Getting the source

The tarball is on neither Skunkware mirror. It came from
`https://fossies.org/linux/misc/old/pthreads-3.14.tar.gz`, 167,302 bytes,
SHA256 `12cf9524718f97d4777e8ab2809a3e3f9df7ecef95818dd33dd8465d74e5cc7a`,
matching the hash published independently of that mirror. The author's own
NCSU locations are dead.

`patches/fsupthreads-3.14-sco507.patch` is the previous maintainer's work,
dated June 2008, recovered from the Internet Archive's copy of
`monetra.com/~brad/sco/`. 480 lines over 11 files. Its `Makefile.SC5` hunk
repoints the install directories at `/usr/include` and `/usr/lib`, the same
paths Skunkware's 3.9 package used, so it looks like the basis of a 3.14
package that was never released.

3.5 and 3.9 are on `https://ftp2.scoexpert.com/skunkware/src/libraries/`.
3.9 works but implements a POSIX *draft*: no static initialisers, no
cancellation, no `pthread_sigmask`, and `pthread_detach` takes a pointer, so
nothing modern builds against it. Its SCO source package patches nothing but
install paths, 13 lines and one hunk, which is the best evidence that this
lineage suits the platform.

## What the maintainer's patch does

Six things we did not have, three we had found independently.

The one that matters most to anybody using the library is that it **fixes the
headers rather than working around them**. Upstream uses `__thread` as a
parameter name in prototypes, which GCC 3.3 made a reserved storage-class
keyword; the patch renames the parameters. Our earlier approach was to define
`__thread` away on the command line, which every consumer would then have
needed too. Likewise it adds a `_TIMESPEC` guard around upstream's
`struct timespec`, so no `-D_STRUCT_TIMESPEC` is needed either. Programs
compile against these headers with no flags at all.

The rest:

| File | Fix |
|---|---|
| `src/sco/io.S` | Raw syscall stubs for `readv` (121) and `writev` (122), which `sco/io.S` stopped short of although `io.c` calls `pthread_sys_readv`/`pthread_sys_writev`. Done properly, as `lcall $7` traps with the library's own per-thread `SET_ERRNO`, where we had routed them through libc's `_readv`/`_writev` aliases. |
| `src/io.c` | `recvfrom` and `sendto` converted from their select form to poll, as `USE_POLL` requires. Critically it also sets `p->wait_on_select`, which our version omitted; without it the scheduler never credits the ready descriptor. |
| `src/io.c` | `#ifdef F_SETOWN` around the descriptor-ownership calls, which 5.0.7 has not got. We had defined `F_SETOWN` to `F_GETFD` to make the call a harmless no-op; skipping it is plainly better. |
| `include/pthread.h` | `PTHREAD_MUTEX_INITIALIZER` was missing its last field, `prev_max_ceiling_prio`. |
| `src/pthread.c` | A stray `#endif;`. |
| `src/sco/signal.h`, `src/wait.c`, `src/signal_func.c` | Nested `/* /* ... */ */` comments and `#endif !SOLARIS`-style trailing tokens. GCC 3.4 warns where 2.95 did not. |

Found independently and identically by both: the `TDI_SUPPORT` guard in
`pthread_suspend_np` (without which 3.14 cannot build on **any** platform),
the `NAME(x)` identity macro in the `p_aux.S` `_M_UNIX` branch, and the empty
statement after `next:` in `signal.c`.

Two hunks of our old patch turned out to be unnecessary: a `sys/stat.h`
include and an `__FDS_BITS` definition. Both sit in `#if !defined(USE_POLL)`
code that the shipped configuration does not compile, and `io.c` defines
`__FDS_BITS` itself anyway. They were left over from a non-`USE_POLL`
configuration we tried and abandoned.

## What our patch adds

`patches/fsu-pthreads-3.14-sco507-extra.patch`, 26 hunks over five
files, in four groups.

### 1. `EWOULDBLOCK` is not `EAGAIN` on this platform

**`EAGAIN` is 11 and `EWOULDBLOCK` is 90** (`_TCPERR+0`) on OpenServer 5.0.7.
They are the same value almost everywhere else, and `io.c` assumes it: every
wrapper issues the operation non-blocking and tests

```c
if (errno != EWOULDBLOCK) { /* a real error: give up */ }
```

before parking the thread. A non-blocking operation reports `EWOULDBLOCK` on
a socket but **`EAGAIN` on a pipe, a FIFO or a file**, so for everything that
is not a socket the test fired, and `read()` in a thread returned `-1` and
`EAGAIN` immediately instead of blocking. The library's entire reason for
existing was broken for ordinary descriptors, and working for sockets, which
is why `recvfrom` behaved correctly while `read` did not.

The patch adds

```c
#define PTHREAD_WOULDBLOCK(e) ((e) == EWOULDBLOCK || (e) == EAGAIN)
```

and routes all 15 sites through it: 7 `if (errno != EWOULDBLOCK)` guards, and
8 `switch (get_errno())` statements where the errno is normalised to
`EWOULDBLOCK` on the way in rather than adding a duplicate `case`, which
would not compile on a platform where the two values are equal.

This is a general trap on this platform, not a pthreads one. **Any ported
code that treats `EWOULDBLOCK` and `EAGAIN` as interchangeable is wrong
here**, and the failure is silent: an operation that should have blocked
returns an error the caller may not check.

### 2. The idle path parked for an hour

`aio_wait()` in `signal.c` polled with a fixed **3,600,000 ms** timeout. When
every thread is blocked, one on a descriptor and another on a timer, the
process entered that poll and no longer serviced the timer, so a `sleep()`
elsewhere never returned and the program wedged. The non-`USE_POLL` sibling
has the same shape with a 24-hour timeout.

The patch makes it 50 ms. A blocked-on-I/O process therefore wakes twenty
times a second to re-check its timers, which is nothing on this class of
machine, and a timer can be at most 50 ms late. **The better fix, left
undone, is to pass the time remaining until the next timer expiry** rather
than any fixed interval. That needs the timer queue's earliest deadline,
which the scheduler has but does not expose to this function.

### 3. Four header and clock fixes, found by porting a real consumer

These came out of building Python 3.7 against the library, which is what
`-DDEF_RR` and the two fixes above were not enough for on their own.

* **`struct sched_param` was defined twice.** OpenServer declares it in
  `<sched.h>`, guarded by `_SCHED_H`; FSU declared its own unconditionally,
  so including both headers in either order was a hard error. On this
  platform FSU now uses the system one. The layouts are identical, a single
  `int`, so the library and its callers agree either way.
* **`clockid_t` is now guarded** by `_CLOCKID_T_DEFINED`, so a consumer that
  has to declare it itself can do so without colliding.
* **`clock_gettime` now supports `CLOCK_MONOTONIC`.** FSU already implements
  `clock_gettime`, which is a useful thing to know on a platform whose libc
  has no POSIX.1-2001 clocks at all, but it answered `EINVAL` to anything but
  `CLOCK_REALTIME`. The monotonic clock is `gettimeofday` measured from the
  first call, clamped so that it can never go backwards.

  `times()` is the textbook source here and it is the wrong one on this
  machine. It counts elapsed ticks and `settimeofday` cannot touch it, but
  what it counts is clock interrupts, and a virtual machine loses those.
  Measured against `gettimeofday` over a five-second busy wait on `sco`, an
  ESXi guest, `times()` advanced at **0.73 of real time**. Anything built on
  it inherits that: with the first version of this patch, which did use
  `times()`, every timed wait in Python looked as though it returned about a
  quarter early, and `time.sleep(1.0)` measured 0.72s. On the clock as it
  now stands the ratio is 1.0000 and no wait returns early, overshooting by
  one or two ticks as it should.
* **`clock_getres` is new.** 3.14 shipped `clock_gettime` without its
  companion, and code that uses one generally expects the other: CPython
  calls `clock_getres` wherever it has `clock_gettime`, with no separate
  guard, so a platform with only one of the pair does not link. It reports
  1 microsecond for both clocks, which is what `gettimeofday` offers.

### 4. `select` left the caller's fd_sets alone when it timed out

`select` returned 0 correctly when nothing became ready, but it returned
the caller's `fd_set`s **exactly as they arrived**. A caller that reads the
sets after a 0 return therefore sees every descriptor it asked about marked
ready. POSIX requires the sets be updated to show which descriptors are
ready, and on a timeout none are.

CPython's `select` module reads the sets whenever `select` does not fail, so
every idle `select.select` in Python 3.7 reported all its descriptors
readable. Reproduced in C: an idle 200 ms select on a socketpair comes back
with `rc=0` and the bit still set. The fix clears all three sets on the
no-descriptor-ready exit.

Note that the library has to be *initialised* to see this. FSU takes over
libc's `_libc_select` on its first `pthread_*` call, so a C program that
links `libgthreads.a` but never creates a thread exercises libc's own
`select` and looks fine.

### 5. The scheduler's own `poll` left its errno in a waiting thread

**OpenServer's `poll` sets `errno` to `EINVAL` even when it returns 0 for a
plain timeout.** That is harmless to an ordinary caller, which has no reason
to read `errno` after a successful call, and it is not harmless here.

The scheduler waits for descriptors by polling the union of the ones its
blocked threads asked about, and it does that from a signal handler, in
whichever thread's context the handler happens to land on. A thread waiting
in `fd_reader_wait` clears its own `errno` before blocking and treats any
`errno` it finds on waking as its own failure. So a thread that had done
nothing wrong but wait was handed someone else's `EINVAL` and reported a
failed read, with its data still sitting unread in the pipe.

It cost between five and ten reads in every hundred, measured as 3 failures
in 30 waits, then 3 in 60, then 5 in 60 with round-robin scheduling on. The
visible casualty was **pip**, which failed about one run in six:
`platform.uname` calls `os.popen('uname -p')` and reads the pipe, and
`rich`, vendored into pip, calls `platform.system()` while being imported.

The fix is in two places. `aio_select` saves and restores `errno` around its
own `poll`, since every outcome of that call is handled inside the
scheduler. The three thread wait paths in `io.c` then clear a stray `EINVAL`
rather than failing on it, because the scheduler's poll is not the only
thing that can dirty `errno` while a thread is parked. Neither change can
swallow a real error: a descriptor that is genuinely bad arrives as `EBADF`
through `POLLNVAL`, and an interrupted wait as `EINTR`. Clearing the
`EINVAL` reports no progress, which makes the caller retry its read.

`t10-pipe-read.c` is the regression test: 5 failures in 60 before, 0 in 120
after, and 0 in 60 again from the committed copy of the test. Nothing in `t1` to `t9` caught it, because they all wait on sockets,
and they wait once rather than sixty times.

Two things were ruled out along the way, and both are worth knowing. The
platform's own `read` on an empty `O_NDELAY` pipe returns 0 rather than
`EAGAIN`, two million times out of two million, so the error was never
coming from the read itself. And libc's `poll` handles a closed or
never-opened descriptor correctly, reporting `POLLNVAL` rather than failing
the call, so a stale descriptor in the scheduler's array was not the cause
either.

### The select-based configuration does not work here

The library has a second I/O implementation, selected by building without
`-DUSE_POLL`, in which the scheduler waits in `select` instead. It looked
like the better answer and it is not usable.

It does not compile as shipped, because those paths were written against
glibc: they reach into `fd_set` through glibc's `__FDS_BITS` accessor, which
on OpenServer is `fds_bits`; they use `struct stat` without including
`<sys/stat.h>`; they write the thread structure's errno as `p->errno`, which
is `p->terrno`; and they call an `aio_calculate` that only the poll half of
the file defines, although the two places that call it are guarded on the
platform rather than on the poll flag. Those four fixes are in our patch,
inert in the shipped configuration, so the experiment can be repeated.

With them it compiles and the I/O tests pass, including `t10` at 60 of 60.
But `t2` hangs: a `sleep()` in one thread never returns while two others are
CPU-bound, which is the whole point of the library. So the poll
configuration is the one to use, and the stray `errno` is fixed where it is
read instead.

### A limit with no fix here: `poll` cannot wait

**Once FSU is initialised, `poll()` never returns if it has to wait.** It is
correct whenever a descriptor is already ready, and correct with a timeout
of 0. Beyond about two or three clock ticks of waiting it hangs, and the
boundary is not deterministic: a 1 ms idle poll came back after 11 ms, a
5 ms one after 33 ms, a 20 ms one after 41 ms, and a 30 ms one never. The
pattern fits each round-robin timer tick restarting the wait rather than
decrementing it.

FSU does not wrap `poll` at all, so this is something its initialisation
does to libc's own. It is reproducible in C and is not fixed here. The
consequence for a consumer is that **anything which waits on descriptors
must be built to use `select`**, which is correct. CPython reaches for
`poll` in two places that matter, `socketmodule.c`'s `internal_select`,
which is every socket timeout, and `selectors.py`, which is asyncio,
subprocess and socketserver; building Python with `HAVE_POLL` undefined
sends both to `select` and they then work.

### A hazard left alone: the SCHED_* constants disagree

FSU and OpenServer permute the scheduling policy values:

| | FSU | OpenServer `<sched.h>` |
|---|---|---|
| `SCHED_FIFO` | 0 | 1 |
| `SCHED_RR` | 1 | 2 |
| `SCHED_OTHER` | 2 | 0 |

Including both headers produces a visible redefinition warning and FSU's
values win, which is right for `pthread_attr_setschedpolicy` and wrong for
OpenServer's own `sched_setscheduler`. Reconciling them means changing
values the compiled library compares against, so it is deliberately not
done here. **Code that calls both interfaces in one program has to say which
constants it means.** Python does not call either, so this did not have to be
settled.

## Deferred I/O wakeup

One characterised limitation, with a reproducer in
`t7-fd-wake-under-load.c`. A thread blocked on a descriptor **is** woken and
does get the right data, but not promptly: the wakeup arrives once the
runnable threads stop running, not when the data arrives. In `t7` the write
happens at 50 million spins and the reader returns at 400 million, when the
writer finishes.

So a CPU-bound thread delays its siblings' I/O completions. For software that
threads in order to block on I/O this is tolerable; for software that mixes
computation and latency-sensitive I/O in one process it is not. The likely
place to fix it is the round-robin timer handler, which could call the
non-blocking `aio_poll()` each quantum. Not attempted.

## Other limits

* **A blocking `connect()` in a thread does not complete.** FSU wraps
  `read`, `write` and `select`, and it does not wrap `connect`, so a socket
  left blocking takes the whole process into the kernel and no other thread
  can run. Measured with a listener and a connecting thread, three runs of
  each combination: a blocking connect hangs or the listener's `accept`
  times out, every time, whether or not the `accept` side has a timeout; a
  connect with a timeout works, every time, whether or not the `accept` side
  has one. So **set a timeout on a socket used from a thread** and the
  library's own `select` does the waiting. In Python that is
  `sock.settimeout(...)` or `socket.create_connection(addr, timeout=...)`,
  and it is why `t-threads.py` in `python37-sco` sets one. A blocking
  `accept` is fine on its own; it is the connect that has to be timed.
  Accordingly this is a rule for consumers rather than a bug fixed here,
  and fixing it properly means wrapping `connect` the way `read` is wrapped.
* `pthread_rwlock_*` and `pthread_mutexattr_settype` do not exist, so no
  reader-writer locks and no recursive mutexes. Both are textbook
  constructions over a mutex and a condition variable. Check whether the
  consumer needs them before building them: glib of this era implemented its
  own over plain mutexes.
* Including both `<pthread.h>` and the system `<signal.h>` gives
  `conflicting types for 'sigsuspend'`. The tests here omit `<signal.h>`.
  A real port should reconcile the declaration.
* Only the shared library's install path is compiled in, so link the static
  archive unless you install. `LD_LIBRARY_PATH` does not redirect an absolute
  compiled-in path on 5.0.7.
* **The default thread stack is 12,288 bytes.** `pthread_attr_getstacksize`
  on a fresh attribute reports 12 KiB, which is enough for a thread that
  calls a few libc routines and nothing like enough for an interpreter or
  any recursive code. Overrunning it does not fault cleanly: a thread that
  had consumed 32 KiB returned from its work correctly and the process then
  wedged, spinning, inside the scheduler. `pthread_attr_setstacksize` is
  honoured, verified at 1 MiB with 256 KiB actually used, so any real
  consumer should set it rather than take the default.
* Built from `/u1/fsu-verify` on `sco` and installed by hand to
  `/usr/local/fsu-pthreads-3.14/{include,lib}`, which leaves the SCO
  defaults alone. Do not use `gmake install`: the maintainer's patch points
  its install paths at `/usr/include` and `/usr/lib`.

## How this works at all: SCO's libc is thread-aware

Worth recording, because it is not in any of the documentation here and it
explains why the library does not need symbol interposition.

OpenServer 5.0.7's libc exports function **pointers** for the operations a
threads package has to take over: `_libc_read`, `_libc_write`,
`_libc_select`, and `_libc_stdlock` / `_libc_stdunlock` / `_libc_stdtrylock`
/ `_libc_stdtryunlock` for `FILE` locking. The library's SCO5 branch of
`fd_init` simply assigns its own implementations into them, which is why a
program calling plain `read()` reaches `pthread_read` with no header macros
and no linker tricks, and why `printf` from two threads does not corrupt the
stream.

That is a deliberate provision for threads in a 2005 libc, on an OS that
exports no `pthread_*` of its own. It also means the set of operations that
can be made thread-aware is fixed by libc: read, write and select, and no
more.

## What this unblocks, and what it does not

The platform now has real threads. That is what Python 3.7+, glib with gio
(and so cups-filters and CUPS 1.6+), and full open-vm-tools were waiting on,
since libc exports no `pthread_*` at all.

**Python 3.7.17 has been through**, and is the first consumer: it builds
natively with GCC 3.4.6 against this library, runs, and passes locks,
queues, events, timed waits, timers and concurrent sleeps, with a thread
blocking on `recv` while another thread computes. See
[the Python 3.7.17 port](https://github.com/tachytelic/Python-3.7.17-for-SCO-OpenServer-5). Three things it needed from here were the clock
functions, a thread stack larger than 12 KiB, and the stray `errno` fix,
and all three were found by trying to run it.

The other two, glib with gio (and so cups-filters and CUPS 1.6+) and full
open-vm-tools, have not been tried. Neither becomes easy: each needs its
own port, each will want the two missing primitives, and each will meet the
deferred-wakeup behaviour above. What has changed is that the answer is no
longer "the platform cannot do this".

## License

In two parts, because the patches are derivative works of FSU Pthreads and
the test programmes are not.

The two patches under `patches/` modify FSU Pthreads, which is
Copyright (C) 1992-2000 the Florida State University and is distributed by
them under the GNU Library General Public License version 2. Both patches
carry that same license, and its text is in `COPYING.LIB`. The maintainer's
2008 patch is reproduced here unchanged so that the build above can be
reproduced.

Everything else here, meaning this file and the test programmes, is MIT.
See `LICENSE`.

## See also

The SCO OpenServer 5 binaries hub: https://scoexpert.com/guides/sco-openserver-5-binaries/
