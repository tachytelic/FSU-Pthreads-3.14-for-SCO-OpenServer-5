/* Gate 3: create, join, mutex (draft API: runtime init only). */
#include <pthread.h>
#include <stdio.h>
#define NT 4
#define NINC 10000
static pthread_mutex_t m;
static long counter = 0;
static void *bump(void *a)
{ int i; for (i=0;i<NINC;i++){ pthread_mutex_lock(&m); counter++; pthread_mutex_unlock(&m);} return (void*)0; }
int main(void)
{
    pthread_t t[NT]; int i, rc;
    if ((rc = pthread_mutex_init(&m, NULL)) != 0) { printf("FAIL mutex_init %d\n", rc); return 1; }
    for (i=0;i<NT;i++) if ((rc = pthread_create(&t[i], NULL, bump, NULL)) != 0)
        { printf("FAIL create %d rc=%d\n", i, rc); return 1; }
    for (i=0;i<NT;i++) pthread_join(t[i], NULL);
    printf("counter=%ld expected=%d %s\n", counter, NT*NINC,
           counter==(long)(NT*NINC) ? "PASS" : "FAIL");
    return 0;
}
