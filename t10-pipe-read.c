/*
 * t10-pipe-read.c - a read on a pipe that has to wait, sixty times over.
 *
 * This is the regression test for the stray errno described in README.md:
 * OpenServer's poll leaves EINVAL in errno even when it returns 0 for a
 * plain timeout, the scheduler runs that poll in whichever thread's context
 * the signal handler lands on, and a thread waiting for a descriptor read
 * the leftover as its own failure. Three reads in every hundred came back
 * -1/EINVAL with the data still sitting in the pipe. Nothing in the first
 * nine tests caught it, because they all wait on sockets or do their waiting
 * once rather than sixty times.
 *
 * It also reports whether a failed read lost the data, which is how the
 * cause was narrowed down: the data surviving means the read failed rather
 * than succeeding and having its result discarded.
 *
 *   gcc-3.4.6 -melf -DDEF_RR -I<fsu>/include -o t10-pipe-read \
 *       t10-pipe-read.c <fsu>/lib/libgthreads.a -lsocket -lnsl
 *
 * Expected: 60 ok, 0 failed.
 */
#include <pthread.h>
#include <stdio.h>
#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>

#define ROUNDS 60

static void *warmup(void *a) { (void) a; return 0; }

int main(void)
{
  pthread_t t;
  int fd[2], i, rc, rc2, ok = 0, failed = 0, kept = 0, lost = 0;
  char buf[64];
  pid_t pid;

  setbuf(stdout, 0);
  printf("=== t10 waiting reads on a pipe\n");

  /* FSU only takes over libc's I/O entry points on its first pthread_*
   * call, so without a thread this would be testing libc. */
  if (pthread_create(&t, 0, warmup, 0) != 0) {
    printf("  pthread_create failed\n");
    return 2;
  }
  pthread_join(t, 0);

  for (i = 0; i < ROUNDS; i++) {
    if (pipe(fd)) {
      perror("pipe");
      return 2;
    }
    if ((pid = fork()) == 0) {
      /* Write late enough that the parent must wait for it. */
      close(fd[0]);
      usleep(60000);
      write(fd[1], "hello", 5);
      close(fd[1]);
      _exit(0);
    }
    close(fd[1]);

    errno = 0;
    rc = read(fd[0], buf, sizeof buf);
    if (rc == 5) {
      ok++;
    }
    else {
      failed++;
      printf("  round %2d: read returned %d, errno %d (%s)\n",
             i, rc, errno, strerror(errno));
      errno = 0;
      rc2 = read(fd[0], buf, sizeof buf);
      if (rc2 == 5) {
        kept++;
        printf("            a retry read the data, so the read failed\n");
      }
      else {
        lost++;
        printf("            the retry returned %d, so the data was lost\n", rc2);
      }
    }
    close(fd[0]);
    waitpid(pid, 0, 0);
  }

  printf("\n  %d ok, %d failed", ok, failed);
  if (failed)
    printf(" (%d with the data still queued, %d with it lost)", kept, lost);
  printf("\n");
  return failed ? 1 : 0;
}
