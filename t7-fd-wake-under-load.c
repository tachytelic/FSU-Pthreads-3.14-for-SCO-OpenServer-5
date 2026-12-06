/* Is a thread blocked on a descriptor woken when another thread is runnable,
 * rather than only when the process goes idle?
 *
 * No sleep() anywhere: the writer busy-waits, so there is always a runnable
 * thread, and main blocks in pthread_join.
 */
#include <pthread.h>
#include <stdio.h>
#include <errno.h>

static int pfd[2];
static volatile double spins = 0;
static volatile int wrote = 0;
static int res = -99, err = 0;
static char c = 0;

static any_t reader(arg)
     any_t arg;
{
  errno = 0;
  res = read(pfd[0], &c, 1);
  err = errno;
  printf("  reader returned %d (errno %d, byte '%c') at spins=%.0f\n",
         res, err, c ? c : '?', spins);
  fflush(stdout);
  return (any_t) 0;
}

static any_t writer(arg)
     any_t arg;
{
  while (spins < 50000000.0) spins++;
  printf("  writer writing at spins=%.0f\n", spins);
  fflush(stdout);
  write(pfd[1], "x", 1);
  wrote = 1;
  /* Stay runnable for a while so the process is never idle. */
  while (spins < 400000000.0) spins++;
  printf("  writer finished at spins=%.0f\n", spins);
  fflush(stdout);
  return (any_t) 0;
}

int main()
{
  pthread_t tr, tw;
  setbuf(stdout, (char *) NULL);
  printf("=== t7 fd wakeup with a runnable thread present ===\n");
  pipe(pfd);
  pthread_create(&tr, NULL, reader, (any_t) 0);
  pthread_create(&tw, NULL, writer, (any_t) 0);
  pthread_join(tw, NULL);
  pthread_join(tr, NULL);
  printf("%s\n", (res == 1 && c == 'x') ? "t7 PASS" : "t7 FAIL");
  fflush(stdout);
  _exit(0);
}
