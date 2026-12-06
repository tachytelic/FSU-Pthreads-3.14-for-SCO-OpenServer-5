/* A real preemption test.
 *
 * t2 was not one: it gave two threads a fixed iteration limit and both
 * reached it, which is exactly what sequential execution also produces.
 * Here both loops are unbounded, so a non-zero counter for each can only
 * mean the scheduler took the CPU away from the first one.
 */
#include <pthread.h>
#include <stdio.h>

static volatile double a = 0, b = 0;

static any_t ta(arg)
     any_t arg;
{
  for (;;) a++;
  return (any_t) 0;
}

static any_t tb(arg)
     any_t arg;
{
  for (;;) b++;
  return (any_t) 0;
}

int main()
{
  pthread_t x, y;
  setbuf(stdout, (char *) NULL);
  printf("=== t2 preemption, unbounded loops ===\n");
  pthread_create(&x, NULL, ta, (any_t) 0);
  pthread_create(&y, NULL, tb, (any_t) 0);
  sleep(5);
  printf("a=%.0f b=%.0f\n", a, b);
  if (a > 0 && b > 0)
    printf("both advanced -> PREEMPTIVE between runnable threads\n");
  else
    printf("only one advanced -> NOT preemptive between runnable threads\n");
  fflush(stdout);
  _exit(0);
}
