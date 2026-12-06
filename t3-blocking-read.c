/* read() in a thread must block until data arrives and then return it.
 * The original t3 only checked that the reader returned, which it did
 * immediately with -1/EAGAIN, so it proved nothing. */
#include <pthread.h>
#include <stdio.h>
#include <errno.h>
#include <string.h>

static int pfd[2];
static int res = -99, err = 0;
static char c = 0;
static volatile int returned = 0;

static any_t reader(arg)
     any_t arg;
{
  errno = 0;
  res = read(pfd[0], &c, 1);
  err = errno;
  returned = 1;
  return (any_t) 0;
}

int main()
{
  pthread_t t;
  int fail = 0;

  setbuf(stdout, (char *) NULL);
  printf("=== t3 blocking read in a thread ===\n");
  pipe(pfd);
  pthread_create(&t, NULL, reader, (any_t) 0);
  sleep(3);
  if (returned) {
    printf("  FAIL: read() returned %d errno=%d (%s) before anything was written\n",
           res, err, strerror(err));
    fail = 1;
  } else {
    printf("  ok: read() is still blocked after 3s\n");
  }
  write(pfd[1], "x", 1);
  pthread_join(t, NULL);
  printf("  read() = %d errno = %d byte = '%c'\n", res, err, c ? c : '?');
  if (res != 1 || c != 'x') { printf("  FAIL: wrong result\n"); fail = 1; }
  printf("%s\n", fail ? "t3 FAIL" : "t3 PASS");
  fflush(stdout);
  _exit(fail);
}
