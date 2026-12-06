/*
 * t9-thread-stack.c - how much stack a thread gets, and whether asking for
 * more works.
 *
 * The default turns out to be 12 KiB, which is enough for a thread that
 * calls a few libc routines and nothing like enough for an interpreter or
 * any recursive code. Overrunning it does not fault cleanly: the thread
 * finishes its work and the process then wedges inside the scheduler.
 *
 *   gcc-3.4.6 -melf -DDEF_RR -I<fsu>/include -o t9-thread-stack \
 *       t9-thread-stack.c <fsu>/lib/libgthreads.a
 *
 * Expected: the default reported as 12288, and 256 KiB of recursion
 * surviving inside a 1 MiB stack. The default stack is deliberately NOT
 * overrun here, because that hangs rather than failing.
 */
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static int fails;
static int burn_kb;
static volatile int reached;

static void check(const char *what, int ok)
{
  printf("  %-52s %s\n", what, ok ? "ok" : "FAIL");
  if (!ok) fails++;
}

/* Consume kb KiB of stack, one frame per KiB, then record arrival.  The pad
 * is written to so the compiler cannot discard the frame. */
static int burn(int kb)
{
  char pad[1024];
  memset(pad, kb & 0xff, sizeof pad);
  if (kb <= 1) {
    reached = 1;
    return pad[0];
  }
  return burn(kb - 1) + (pad[0] ? 0 : 0);
}

static void *body(void *a)
{
  (void) a;
  burn(burn_kb);
  return 0;
}

int main(void)
{
  pthread_t t;
  pthread_attr_t a;
  size_t def = 0, got = 0;
  int rc;

  setbuf(stdout, 0);
  printf("=== t9 thread stack size\n");

  pthread_attr_init(&a);
  rc = pthread_attr_getstacksize(&a, &def);
  check("pthread_attr_getstacksize on a fresh attribute", rc == 0);
  printf("     default thread stack: %lu bytes\n", (unsigned long) def);
  check("the default is the 12 KiB this platform reports", def == 12288);

  rc = pthread_attr_setstacksize(&a, 1024 * 1024);
  check("pthread_attr_setstacksize(1 MiB) accepted", rc == 0);
  pthread_attr_getstacksize(&a, &got);
  check("and the attribute reports it back", got == 1024 * 1024);

  burn_kb = 256;
  reached = 0;
  rc = pthread_create(&t, &a, body, 0);
  check("a thread starts with that stack", rc == 0);
  if (rc == 0) {
    pthread_join(t, 0);
    check("256 KiB of recursion inside it survives", reached == 1);
  }

  printf("\n  Note: 12 KiB is not enough for a real consumer.  A thread\n");
  printf("  given the default and made to use 32 KiB returned from its\n");
  printf("  work correctly and the process then wedged, spinning, inside\n");
  printf("  the scheduler.  That case is not run here because it hangs.\n");

  printf("\n  FAILURES: %d\n", fails);
  return fails ? 1 : 0;
}
