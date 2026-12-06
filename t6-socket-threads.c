/* t6: recvfrom()/sendto() from threads.
 *
 * These are the two wrappers upstream left in their select form while the
 * shipped SCO configuration defines USE_POLL, so neither compiles until the
 * poll conversion is applied.
 *
 * Done in three stages, each bounded, so a failure is reported rather than
 * hanging: sendto from a thread; recvfrom from a thread with a datagram
 * already queued, which returns without reaching the wait; and recvfrom that
 * really has to block and be woken, which is the stage the poll conversion
 * and p->wait_on_select exist for.
 */
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>

#define MSG1 "queued before the read"
#define MSG2 "sent while blocked"
#define SPIN_TARGET 20000000L
#define SPIN_LIMIT  4000000000.0

static int rsock, ssock;
static struct sockaddr_in raddr;
static volatile long spins = 0;
static volatile int reader_done = 0;
static volatile int stop_spin = 0;
static char got[64];
static int gotlen = -1;
static int goterr = 0;
static int sent = -1;
static int failures = 0;

static void check(what, ok) char *what; int ok;
{
  printf("  %-50s %s\n", what, ok ? "ok" : "FAIL");
  fflush(stdout);
  if (!ok) failures++;
}

static any_t sender(arg) any_t arg;
{
  sent = sendto(ssock, (char *) arg, strlen((char *) arg), 0,
                (struct sockaddr *) &raddr, sizeof raddr);
  if (sent < 0) perror("  sendto");
  return (any_t) 0;
}

static any_t reader(arg) any_t arg;
{
  struct sockaddr_in from;
  int fromlen = sizeof from;

  memset(got, 0, sizeof got);
  gotlen = recvfrom(rsock, got, sizeof got, 0,
                    (struct sockaddr *) &from, &fromlen);
  if (gotlen < 0) goterr = errno;
  reader_done = 1;
  return (any_t) 0;
}

static any_t spinner(arg) any_t arg;
{
  while (!stop_spin) spins++;
  return (any_t) 0;
}

/* Bounded wait on reader_done.  Returns TRUE if it completed. */
static int wait_reader(label) char *label;
{
  double budget = 0;
  while (!reader_done && budget < SPIN_LIMIT) budget++;
  if (!reader_done) {
    printf("  TIMED OUT waiting for %s\n", label);
    fflush(stdout);
    failures++;
    return 0;
  }
  return 1;
}

int main()
{
  pthread_t t;
  int len = sizeof raddr;
  long seen;

  setbuf(stdout, (char *) NULL);
  printf("=== t6 threaded recvfrom / sendto ===\n");

  rsock = socket(AF_INET, SOCK_DGRAM, 0);
  ssock = socket(AF_INET, SOCK_DGRAM, 0);
  if (rsock < 0 || ssock < 0) { perror("socket"); return 1; }

  memset((char *) &raddr, 0, sizeof raddr);
  raddr.sin_family = AF_INET;
  raddr.sin_addr.s_addr = htonl(0x7f000001);  /* 127.0.0.1 */
  raddr.sin_port = 0;                          /* kernel picks */
  if (bind(rsock, (struct sockaddr *) &raddr, sizeof raddr) < 0) {
    perror("bind"); return 1;
  }
  if (getsockname(rsock, (struct sockaddr *) &raddr, &len) < 0) {
    perror("getsockname"); return 1;
  }
  printf("bound to port %d\n", (int) ntohs(raddr.sin_port));

  /* Stage 1: sendto from a thread. */
  if (pthread_create(&t, NULL, sender, (any_t) MSG1)) {
    printf("pthread_create failed\n"); return 1;
  }
  pthread_join(t, NULL);
  check("stage 1: sendto from a thread sent every byte",
        sent == (int) strlen(MSG1));

  /* Stage 2: recvfrom from a thread, datagram already queued. */
  reader_done = 0; gotlen = -1;
  if (pthread_create(&t, NULL, reader, (any_t) 0)) {
    printf("pthread_create failed\n"); return 1;
  }
  if (wait_reader("stage 2 recvfrom")) {
    pthread_join(t, NULL);
    if (gotlen < 0) printf("  recvfrom errno=%d\n", goterr);
    check("stage 2: recvfrom returned the queued datagram",
          gotlen == (int) strlen(MSG1));
    check("stage 2: payload matches", strncmp(got, MSG1, strlen(MSG1)) == 0);
  }

  /* Stage 3: recvfrom with nothing queued, so it must block and be woken. */
  reader_done = 0; gotlen = -1; sent = -1; stop_spin = 0; spins = 0;
  if (pthread_create(&t, NULL, reader, (any_t) 0) ||
      pthread_create(&t, NULL, spinner, (any_t) 0)) {
    printf("pthread_create failed\n"); return 1;
  }
  while (spins < SPIN_TARGET && !reader_done)
    ;
  seen = spins;
  check("stage 3: another thread ran while recvfrom blocked",
        seen >= SPIN_TARGET);
  check("stage 3: and recvfrom had not returned early", reader_done == 0);

  if (pthread_create(&t, NULL, sender, (any_t) MSG2)) {
    printf("pthread_create failed\n"); return 1;
  }
  pthread_join(t, NULL);
  check("stage 3: sendto while a reader is blocked", sent == (int) strlen(MSG2));

  if (wait_reader("stage 3 recvfrom wakeup")) {
    if (gotlen < 0) printf("  recvfrom errno=%d\n", goterr);
    check("stage 3: blocked recvfrom was woken", gotlen == (int) strlen(MSG2));
    check("stage 3: payload matches", strncmp(got, MSG2, strlen(MSG2)) == 0);
  }
  stop_spin = 1;

  printf("spins while blocked = %ld\n", seen);
  printf("%s\n", failures ? "t6 FAIL" : "t6 PASS");
  fflush(stdout);
  _exit(failures ? 1 : 0);
}
