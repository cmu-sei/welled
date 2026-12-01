/* The few places where the BSD socket API and Winsock differ, for the stream
 * transport (wmasterd, wmclient, gelled, gelled-ctrl).
 *
 * The including file must already have pulled in the platform's socket headers
 * (winsock2.h and ws2tcpip.h on Windows, sys/socket.h and netinet/in.h elsewhere).
 */
#ifndef SOCKCOMPAT_H
#define SOCKCOMPAT_H

#ifdef _WIN32

#include <mstcpip.h>

#define sock_close(fd)		closesocket(fd)
#ifndef SHUT_RDWR
#define SHUT_RDWR		SD_BOTH
#endif
/* Winsock reports a receive timeout as WSAETIMEDOUT */
#define sock_would_block()	(WSAGetLastError() == WSAEWOULDBLOCK || \
				 WSAGetLastError() == WSAETIMEDOUT)
#define sock_interrupted()	(WSAGetLastError() == WSAEINTR)
#define sock_sleep_ms(ms)	Sleep(ms)
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL		0	/* Windows has no SIGPIPE */
#endif

/** set SO_SNDTIMEO or SO_RCVTIMEO; Winsock takes milliseconds in a DWORD */
static inline int sock_set_timeout(int fd, int opt, int seconds)
{
	DWORD ms = (DWORD)seconds * 1000;

	return setsockopt(fd, SOL_SOCKET, opt, (const char *)&ms, sizeof(ms));
}

static inline int sock_set_int(int fd, int level, int opt, int value)
{
	return setsockopt(fd, level, opt, (const char *)&value, sizeof(value));
}

/** notice a peer that vanished without closing */
static inline void sock_set_keepalive(int fd, int idle_s, int interval_s)
{
	struct tcp_keepalive ka = { 1, (ULONG)idle_s * 1000, (ULONG)interval_s * 1000 };
	DWORD returned = 0;

	WSAIoctl(fd, SIO_KEEPALIVE_VALS, &ka, sizeof(ka), NULL, 0, &returned, NULL, NULL);
}

#else /* POSIX */

#include <errno.h>
#include <sys/time.h>
#include <netinet/tcp.h>
#include <unistd.h>

#define sock_close(fd)		close(fd)
#define sock_would_block()	(errno == EAGAIN || errno == EWOULDBLOCK)
#define sock_interrupted()	(errno == EINTR)
#define sock_sleep_ms(ms)	usleep((ms) * 1000)

static inline int sock_set_timeout(int fd, int opt, int seconds)
{
	struct timeval tv = { seconds, 0 };

	return setsockopt(fd, SOL_SOCKET, opt, &tv, sizeof(tv));
}

static inline int sock_set_int(int fd, int level, int opt, int value)
{
	return setsockopt(fd, level, opt, &value, sizeof(value));
}

static inline void sock_set_keepalive(int fd, int idle_s, int interval_s)
{
	sock_set_int(fd, SOL_SOCKET, SO_KEEPALIVE, 1);
	sock_set_int(fd, IPPROTO_TCP, TCP_KEEPIDLE, idle_s);
	sock_set_int(fd, IPPROTO_TCP, TCP_KEEPINTVL, interval_s);
	sock_set_int(fd, IPPROTO_TCP, TCP_KEEPCNT, 3);
}

#endif

#endif
