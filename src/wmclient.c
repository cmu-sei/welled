/* Client side of the stream transport to wmasterd; see wmclient.h. */
#ifndef _WIN32
#include <errno.h>
#include <syslog.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <unistd.h>
#include "framing.h"
#include "wmclient.h"

extern void print_debug(int level, char *format, ...);

/* --- Transport to wmasterd: datagrams, or frames on one stream connection --- */

/** frames received from wmasterd on the stream connection */
static struct frame_reader wm_reader;
/** serializes writes (and reconnects) on the stream connection */
static pthread_mutex_t wm_stream_lock = PTHREAD_MUTEX_INITIALIZER;

/**
 *	connect the stream socket to wmasterd; sockfd and myservfd are then the
 *	same descriptor. Call with wm_stream_lock held (or before threads start).
 *	@return 0 on success, -1 on failure (sockfd is -1)
 */
int wm_connect(void)
{
	struct timeval tv;
	int fd;
	int ret;

	if (sockfd > 0) {
		close(sockfd);
	}
	sockfd = -1;
	myservfd = -1;
	frame_reader_free(&wm_reader);
	frame_reader_init(&wm_reader);

	fd = socket(af, SOCK_STREAM, 0);
	if (fd < 0) {
		perror("socket");
		return -1;
	}
	/* writes and reads must not block the frame path forever */
	tv.tv_sec = 1;
	tv.tv_usec = 0;
	setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
	setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
	if (!vsock) {
		/* small frames must not wait for Nagle's algorithm (tens of ms) */
		int one = 1;

		setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
		/* notice a wmasterd that vanished without closing */
		setsockopt(fd, SOL_SOCKET, SO_KEEPALIVE, &one, sizeof(one));
		one = 10;
		setsockopt(fd, IPPROTO_TCP, TCP_KEEPIDLE, &one, sizeof(one));
		setsockopt(fd, IPPROTO_TCP, TCP_KEEPINTVL, &one, sizeof(one));
		one = 3;
		setsockopt(fd, IPPROTO_TCP, TCP_KEEPCNT, &one, sizeof(one));
	}
	if (vsock) {
		ret = connect(fd, (struct sockaddr *)&servaddr_vm, sizeof(servaddr_vm));
	} else {
		ret = connect(fd, (struct sockaddr *)&servaddr_in, sizeof(servaddr_in));
	}
	if (ret < 0) {
		close(fd);
		return -1;
	}
	sockfd = fd;
	myservfd = fd;
	print_debug(LOG_NOTICE, "connected to wmasterd (stream)");
	return 0;
}

/**
 *	send one message to wmasterd
 *	@return bytes sent, or -1 on error
 */
int wm_send(const void *msg, int len)
{
	unsigned char *out;
	size_t n;
	ssize_t sent;

	if (!stream) {
		if (vsock) {
			return sendto(sockfd, msg, len, 0,
					(struct sockaddr *)&servaddr_vm,
					sizeof(struct sockaddr));
		}
		return sendto(sockfd, msg, len, 0,
				(struct sockaddr *)&servaddr_in,
				sizeof(struct sockaddr));
	}

	out = malloc(FRAME_HDR_LEN + len);
	if (!out)
		return -1;
	n = frame_encode(out, FRAME_HDR_LEN + len, msg, len);
	pthread_mutex_lock(&wm_stream_lock);
	if (n == 0 || sockfd < 0) {
		sent = -1;
	} else {
		sent = send(sockfd, out, n, MSG_NOSIGNAL);
		if (sent != (ssize_t)n) {
			/* a partial frame would desynchronize the stream: make the
			 * receive thread see the end of the connection and reconnect */
			shutdown(sockfd, SHUT_RDWR);
			sent = -1;
		}
	}
	pthread_mutex_unlock(&wm_stream_lock);
	free(out);
	return (sent < 0) ? -1 : len;
}

/**
 *	receive one message from wmasterd over the stream connection, waiting
 *	up to a second. Reconnects when the connection is gone.
 *	@return the message length, or -1 if there is none (yet)
 */
int wm_recv(char *buf, int cap)
{
	char chunk[8192];
	const unsigned char *payload;
	ssize_t r;
	int len;
	int fd;

	for (;;) {
		len = frame_reader_next(&wm_reader, &payload);
		if (len > 0) {
			if (len > cap)
				continue;	/* too big for us: drop it */
			memcpy(buf, payload, len);
			return len;
		}
		if (len < 0) {
			print_debug(LOG_ERR, "corrupt frame from wmasterd, reconnecting");
			shutdown(sockfd, SHUT_RDWR);
			frame_reader_free(&wm_reader);
			frame_reader_init(&wm_reader);
			continue;
		}

		pthread_mutex_lock(&wm_stream_lock);
		fd = sockfd;
		if (fd < 0 && wm_connect() < 0) {
			pthread_mutex_unlock(&wm_stream_lock);
			sleep(1);	/* wmasterd not reachable: retry */
			return -1;
		}
		fd = sockfd;
		pthread_mutex_unlock(&wm_stream_lock);

		r = recv(fd, chunk, sizeof(chunk), 0);
		if (r > 0) {
			if (frame_reader_feed(&wm_reader, chunk, r) < 0)
				return -1;
			continue;
		}
		if (r < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR))
			return -1;

		/* end of stream or error: reconnect */
		print_debug(LOG_NOTICE, "connection to wmasterd lost");
		pthread_mutex_lock(&wm_stream_lock);
		if (sockfd == fd) {
			close(sockfd);
			sockfd = -1;
			myservfd = -1;
		}
		pthread_mutex_unlock(&wm_stream_lock);
		sleep(1);
		return -1;
	}
}
#endif
