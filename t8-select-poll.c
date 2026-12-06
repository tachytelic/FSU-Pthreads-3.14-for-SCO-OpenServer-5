/*
 * t8-select-poll.c - what select() and poll() do once FSU is initialised.
 *
 * Both matter more than they look. CPython's select module reads the fd_sets
 * whenever select() does not fail, so a select() that returns 0 with the
 * sets untouched makes every idle descriptor look ready; and CPython reaches
 * for poll() for every socket timeout and inside selectors.py, so a poll()
 * that cannot wait takes out asyncio, subprocess and socketserver.
 *
 * FSU only takes over libc's _libc_select on its first pthread_* call, so
 * this test creates a thread before measuring anything. Without that it
 * would be testing libc's select, which is correct.
 *
 *   gcc-3.4.6 -melf -DDEF_RR -I<fsu>/include -o t8-select-poll \
 *       t8-select-poll.c <fsu>/lib/libgthreads.a -lsocket -lnsl
 *
 * Expected: every select line "ok", and poll correct for a ready descriptor
 * and for a zero timeout but NOT able to wait. The last stage is left
 * running with a 30 ms timeout, which does not return; the test prints what
 * it is about to do first so that a hang is legible.
 */
#include <pthread.h>
#include <stdio.h>
#include <errno.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <poll.h>

static int sv[2];
static int fails;

static void *warmup(void *a) { (void) a; return 0; }

static long ms_since(struct timeval *a)
{
  struct timeval b;
  gettimeofday(&b, 0);
  return (b.tv_sec - a->tv_sec) * 1000L + (b.tv_usec - a->tv_usec) / 1000L;
}

static void check(const char *what, int ok)
{
  printf("  %-52s %s\n", what, ok ? "ok" : "FAIL");
  if (!ok) fails++;
}

int main(void)
{
  pthread_t t;
  fd_set rd;
  struct timeval tv, t0;
  struct pollfd pfd;
  int rc;
  long ms;
  char c;

  setbuf(stdout, 0);
  printf("=== t8 select() and poll() under FSU pthreads\n");

  if (socketpair(AF_UNIX, SOCK_STREAM, 0, sv) != 0) {
    perror("socketpair");
    return 2;
  }

  /* Make FSU take over libc's I/O pointers. */
  if (pthread_create(&t, 0, warmup, 0) != 0) {
    printf("  pthread_create failed\n");
    return 2;
  }
  pthread_join(t, 0);
  printf("  (FSU initialised)\n");

  /* select, nothing ready. */
  FD_ZERO(&rd);
  FD_SET(sv[0], &rd);
  tv.tv_sec = 0;
  tv.tv_usec = 200000;
  gettimeofday(&t0, 0);
  rc = select(sv[0] + 1, &rd, 0, 0, &tv);
  ms = ms_since(&t0);
  check("select idle returns 0", rc == 0);
  check("select idle clears the fd_set", !FD_ISSET(sv[0], &rd));
  printf("     (waited %ldms of a 200ms timeout)\n", ms);

  /* select, one descriptor ready. */
  write(sv[1], "x", 1);
  FD_ZERO(&rd);
  FD_SET(sv[0], &rd);
  tv.tv_sec = 0;
  tv.tv_usec = 200000;
  rc = select(sv[0] + 1, &rd, 0, 0, &tv);
  check("select ready returns 1", rc == 1);
  check("select ready sets the fd_set", FD_ISSET(sv[0], &rd) != 0);
  read(sv[0], &c, 1);

  /* poll, descriptor already ready: correct. */
  write(sv[1], "y", 1);
  pfd.fd = sv[0];
  pfd.events = POLLIN;
  pfd.revents = 0;
  rc = poll(&pfd, 1, 200);
  check("poll with a ready descriptor returns 1", rc == 1);
  read(sv[0], &c, 1);

  /* poll, zero timeout: correct. */
  pfd.revents = 0;
  rc = poll(&pfd, 1, 0);
  check("poll idle with timeout 0 returns 0", rc == 0);

  /* poll that has to wait: does not return.  Not fixed; see README. */
  printf("\n  poll() cannot wait once FSU is initialised.  The call below\n");
  printf("  asks for 30ms and does not come back, so this test ends here\n");
  printf("  and has to be interrupted.  Anything that waits on\n");
  printf("  descriptors must be built to use select().\n");
  printf("\n  FAILURES: %d (of the checks above)\n", fails);
  printf("  calling poll(fd, 1, 30) now...\n");
  pfd.revents = 0;
  rc = poll(&pfd, 1, 30);
  printf("  poll returned rc=%d after all, errno=%d\n", rc, rc < 0 ? errno : 0);
  return fails ? 1 : 0;
}
