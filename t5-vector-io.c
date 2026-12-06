/* t5: readv()/writev() through the library's own wrappers.
 *
 * io.c routes these through pthread_sys_readv / pthread_sys_writev, which
 * sco/io.S supplies only once patched.  Checks the data path, the scatter
 * boundaries, and that a failure reports errno rather than leaving it stale.
 */
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <sys/uio.h>
#include <fcntl.h>

static int pfd[2];
static int failures = 0;

static void check(what, ok) char *what; int ok;
{
  printf("  %-44s %s\n", what, ok ? "ok" : "FAIL");
  if (!ok) failures++;
}

static any_t worker(arg) any_t arg;
{
  struct iovec wv[3], rv[2];
  char a[5], b[7], c[3];
  char r1[7], r2[5];
  int n;

  strcpy(a, "abcd"); strcpy(b, "efghij"); strcpy(c, "kl");
  wv[0].iov_base = a; wv[0].iov_len = 4;
  wv[1].iov_base = b; wv[1].iov_len = 6;
  wv[2].iov_base = c; wv[2].iov_len = 2;

  n = writev(pfd[1], wv, 3);
  check("writev of 4+6+2 returns 12", n == 12);

  memset(r1, 0, sizeof r1); memset(r2, 0, sizeof r2);
  rv[0].iov_base = r1; rv[0].iov_len = 7;
  rv[1].iov_base = r2; rv[1].iov_len = 5;
  n = readv(pfd[0], rv, 2);
  check("readv into 7+5 returns 12", n == 12);
  check("first 7 bytes are abcdefg", memcmp(r1, "abcdefg", 7) == 0);
  check("next 5 bytes are hijkl", memcmp(r2, "hijkl", 5) == 0);

  /* A failure must report errno.  Without the raw stubs this either does not
   * link or silently returns a stale value. */
  errno = 0;
  rv[0].iov_base = r1; rv[0].iov_len = 1;
  n = readv(77, rv, 1);
  check("readv on a closed fd returns -1", n == -1);
  check("and sets errno to EBADF", errno == EBADF);

  errno = 0;
  wv[0].iov_base = a; wv[0].iov_len = 1;
  n = writev(77, wv, 1);
  check("writev on a closed fd returns -1", n == -1);
  check("and sets errno to EBADF", errno == EBADF);

  return (any_t) 0;
}

int main()
{
  pthread_t t;

  printf("=== t5 vector IO ===\n");
  if (pipe(pfd) < 0) { perror("pipe"); return 1; }

  /* From a thread, not main, so the library's wrappers are really in play. */
  if (pthread_create(&t, NULL, worker, (any_t) 0)) {
    printf("pthread_create failed\n"); return 1;
  }
  pthread_join(t, NULL);

  printf("%s\n", failures ? "t5 FAIL" : "t5 PASS");
  fflush(stdout);
  _exit(failures ? 1 : 0);
}
