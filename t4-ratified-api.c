/* Gate 5: the ratified API that 3.9 did not have. */
#include <pthread.h>
#include <stdio.h>
#include <signal.h>

static pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER;   /* static init */
static pthread_cond_t  c = PTHREAD_COND_INITIALIZER;
static long n = 0;
static int ready = 0;

static void *bump(void *a)
{
    int i;
    for (i = 0; i < 5000; i++) { pthread_mutex_lock(&m); n++; pthread_mutex_unlock(&m); }
    return (void *)0;
}

static void *waiter(void *a)
{
    pthread_mutex_lock(&m);
    while (!ready) pthread_cond_wait(&c, &m);
    pthread_mutex_unlock(&m);
    printf("  cond_wait on a statically initialised condvar: woke\n");
    return (void *)0;
}

int main(void)
{
    pthread_t t1, t2, w;
    sigset_t set, old;
    int oldstate;

    printf("static initialisers: compiled and linked\n");

    if (pthread_create(&w, NULL, waiter, NULL) != 0) { printf("FAIL create waiter\n"); return 1; }
    if (pthread_create(&t1, NULL, bump, NULL) != 0) { printf("FAIL create 1\n"); return 1; }
    if (pthread_create(&t2, NULL, bump, NULL) != 0) { printf("FAIL create 2\n"); return 1; }

    pthread_join(t1, NULL);
    /* ratified detach takes a value, not a pointer */
    pthread_detach(t2);

    pthread_mutex_lock(&m);
    ready = 1;
    pthread_cond_signal(&c);
    pthread_mutex_unlock(&m);
    pthread_join(w, NULL);

    sigemptyset(&set);
    sigaddset(&set, SIGUSR1);
    printf("  pthread_sigmask: %s\n",
           pthread_sigmask(SIG_BLOCK, &set, &old) == 0 ? "ok" : "FAILED");
    printf("  pthread_setcancelstate: %s\n",
           pthread_setcancelstate(PTHREAD_CANCEL_DISABLE, &oldstate) == 0 ? "ok" : "FAILED");
    sched_yield();
    printf("  sched_yield: returned\n");
    printf("counter=%ld (one joined thread guaranteed, so >= 5000): %s\n",
           n, n >= 5000 ? "PASS" : "FAIL");
    return 0;
}
