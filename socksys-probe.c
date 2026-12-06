/* Does OpenServer 5.0.7 still answer the socksys ioctl that FSU's
 * pthread_p_recvfrom / pthread_p_sendto use for _M_UNIX? */
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <sys/ioctl.h>

extern int _recvfrom();
extern int _sendto();

int main()
{
  int rs, ss, n, len;
  struct sockaddr_in a, from;
  struct socksysreq req;
  char buf[64];
  int fromlen;

  rs = socket(AF_INET, SOCK_DGRAM, 0);
  ss = socket(AF_INET, SOCK_DGRAM, 0);
  memset((char *)&a, 0, sizeof a);
  a.sin_family = AF_INET;
  a.sin_addr.s_addr = htonl(0x7f000001);
  a.sin_port = 0;
  if (bind(rs, (struct sockaddr *)&a, sizeof a) < 0) { perror("bind"); return 1; }
  len = sizeof a;
  getsockname(rs, (struct sockaddr *)&a, &len);

  /* 1. socksys SO_SENDTO */
  req.args[0] = SO_SENDTO;
  req.args[1] = (int) ss;
  req.args[2] = (int) "one";
  req.args[3] = 3;
  req.args[4] = 0;
  req.args[5] = (int) &a;
  req.args[6] = (int) sizeof a;
  errno = 0;
  n = ioctl(ss, SIOCSOCKSYS, &req);
  printf("socksys SO_SENDTO    -> %d errno=%d (%s)\n", n, errno,
         n < 0 ? strerror(errno) : "ok");

  /* 2. socksys SO_RECVFROM, with that datagram queued if the send worked */
  if (n < 0) { _sendto(ss, "one", 3, 0, (struct sockaddr *)&a, sizeof a); }
  fromlen = sizeof from;
  memset(buf, 0, sizeof buf);
  req.args[0] = SO_RECVFROM;
  req.args[1] = (int) rs;
  req.args[2] = (int) buf;
  req.args[3] = (int) sizeof buf;
  req.args[4] = 0;
  req.args[5] = (int) &from;
  req.args[6] = (int) &fromlen;
  errno = 0;
  n = ioctl(rs, SIOCSOCKSYS, &req);
  printf("socksys SO_RECVFROM  -> %d errno=%d (%s) buf=\"%s\"\n", n, errno,
         n < 0 ? strerror(errno) : "ok", buf);

  /* 3. libc _recvfrom on the same socket, non-blocking so it cannot hang */
  fcntl(rs, F_SETFL, fcntl(rs, F_GETFL, 0) | O_NDELAY);
  _sendto(ss, "two", 3, 0, (struct sockaddr *)&a, sizeof a);
  fromlen = sizeof from;
  memset(buf, 0, sizeof buf);
  errno = 0;
  n = _recvfrom(rs, buf, sizeof buf, 0, (struct sockaddr *)&from, &fromlen);
  printf("libc _recvfrom       -> %d errno=%d (%s) buf=\"%s\"\n", n, errno,
         n < 0 ? strerror(errno) : "ok", buf);
  return 0;
}
