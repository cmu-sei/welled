/*
 *	Copyright 2026 Carnegie Mellon University. All Rights Reserved.
 *
 *	NO WARRANTY. THIS CARNEGIE MELLON UNIVERSITY AND SOFTWARE ENGINEERING
 *	INSTITUTE MATERIAL IS FURNISHED ON AN "AS-IS" BASIS. CARNEGIE MELLON
 *	UNIVERSITY MAKES NO WARRANTIES OF ANY KIND, EITHER EXPRESSED OR IMPLIED,
 *	AS TO ANY MATTER INCLUDING, BUT NOT LIMITED TO, WARRANTY OF FITNESS FOR
 *	PURPOSE OR MERCHANTABILITY, EXCLUSIVITY, OR RESULTS OBTAINED FROM USE OF
 *	THE MATERIAL. CARNEGIE MELLON UNIVERSITY DOES NOT MAKE ANY WARRANTY OF
 *	ANY KIND WITH RESPECT TO FREEDOM FROM PATENT, TRADEMARK, OR COPYRIGHT
 *	INFRINGEMENT.
 *
 *	Released under a GNU GPL 2.0-style license, please see license.txt or
 *	contact permission@sei.cmu.edu for full terms.
 *
 *	[DISTRIBUTION STATEMENT A] This material has been approved for public
 *	release and unlimited distribution.  Please see Copyright notice for
 *	non-US Government use and distribution. Carnegie Mellon® and CERT® are
 *	registered in the U.S. Patent and Trademark Office by Carnegie Mellon
 *	University.
 *
 *	DM17-0952
 */

/* End-to-end test of the stream transport: a real wmasterd (-i -t stream, TCP
 * on loopback) and two fake welled clients. Run by `make check` through
 * tests/stream_e2e.sh, which starts wmasterd and passes the port. */
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <stdint.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#include "minitest.h"
#include "../src/wmasterd.h"
#include "../src/framing.h"

static int port;

static int dial(void)
{
	struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(port) };
	struct timeval tv = { 2, 0 };
	int fd = socket(AF_INET, SOCK_STREAM, 0);

	inet_pton(AF_INET, "127.0.0.1", &a.sin_addr);
	setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
	if (connect(fd, (struct sockaddr *)&a, sizeof(a)) < 0) {
		close(fd);
		return -1;
	}
	return fd;
}

/* send msg as one frame, optionally split into pieces of `chunk` bytes */
static void send_frame(int fd, const void *msg, int len, int chunk)
{
	unsigned char out[4 + 2048];
	size_t n = frame_encode(out, sizeof(out), msg, len), off;

	for (off = 0; off < n; off += chunk) {
		size_t k = (n - off < (size_t)chunk) ? n - off : (size_t)chunk;

		send(fd, out + off, k, MSG_NOSIGNAL);
		usleep(2000);
	}
}

static int send_welled(int fd, int radio, int cmd, const char *payload, int plen, int chunk)
{
	char buf[2048];
	struct message_hdr hdr = {};

	memcpy(hdr.name, "welled", 6);
	strncpy(hdr.version, "test", 8);
	hdr.src_radio_id = radio;
	hdr.cmd = cmd;
	hdr.len = sizeof(hdr) + plen;
	memcpy(buf, &hdr, sizeof(hdr));
	memcpy(buf + sizeof(hdr), payload, plen);
	send_frame(fd, buf, sizeof(hdr) + plen, chunk);
	return sizeof(hdr) + plen;
}

/* read one frame; returns payload length, 0 on timeout/close */
static int recv_frame(int fd, struct frame_reader *r, char *out, int cap)
{
	const unsigned char *p;
	char chunk[2048];
	int n;

	for (;;) {
		n = frame_reader_next(r, &p);
		if (n > 0 && n <= cap) {
			memcpy(out, p, n);
			return n;
		}
		if (n != 0)
			return 0;
		n = recv(fd, chunk, sizeof(chunk), 0);
		if (n <= 0)
			return 0;
		frame_reader_feed(r, chunk, n);
	}
}

TEST(test_frame_relayed_between_two_welleds)
{
	int a = dial(), b = dial();
	struct frame_reader ra, rb;
	char payload[200], got[2048];
	int i, n;

	CHECK(a >= 0 && b >= 0, "both connect");
	frame_reader_init(&ra);
	frame_reader_init(&rb);
	for (i = 0; i < 200; i++)
		payload[i] = (char)i;

	/* registration: a status message from each radio */
	send_welled(a, 0, WMASTERD_UPDATE, "", 0, 1000);
	send_welled(b, 1, WMASTERD_UPDATE, "", 0, 1000);
	usleep(200000);

	/* a sends a frame to the room; b must receive it intact */
	send_welled(a, 0, WMASTERD_FRAME, payload, sizeof(payload), 1000);
	n = recv_frame(b, &rb, got, sizeof(got));
	CHECK(n == (int)(sizeof(struct message_hdr) + sizeof(payload)), "b got %d bytes", n);
	if (n > 0) {
		struct message_hdr *h = (struct message_hdr *)got;

		CHECK(h->cmd == WMASTERD_FRAME && h->src_radio_id == 0, "header cmd %d src radio %d", h->cmd, h->src_radio_id);
		CHECK(h->dest_radio_id == 1, "addressed to radio 1, got %d", h->dest_radio_id);
		CHECK(memcmp(got + sizeof(*h), payload, sizeof(payload)) == 0, "payload intact");
	}
	close(a);
	close(b);
	frame_reader_free(&ra);
	frame_reader_free(&rb);
}

TEST(test_frame_sent_one_byte_at_a_time)
{
	int a = dial(), b = dial();
	struct frame_reader rb;
	char got[2048];
	int n;

	frame_reader_init(&rb);
	send_welled(a, 2, WMASTERD_UPDATE, "", 0, 1000);
	send_welled(b, 3, WMASTERD_UPDATE, "", 0, 1000);
	usleep(200000);
	/* worst case split: wmasterd must reassemble the frame */
	send_welled(a, 2, WMASTERD_FRAME, "dribble", 7, 1);
	n = recv_frame(b, &rb, got, sizeof(got));
	CHECK(n == (int)(sizeof(struct message_hdr) + 7), "reassembled, b got %d bytes", n);
	close(a);
	close(b);
	frame_reader_free(&rb);
}

TEST(test_corrupt_length_drops_only_that_connection)
{
	int bad = dial(), good = dial(), peer = dial();
	struct frame_reader rp;
	unsigned char junk[8] = { 0xff, 0xff, 0xff, 0xff, 1, 2, 3, 4 };
	char got[2048], c;
	int n;

	frame_reader_init(&rp);
	send_welled(good, 4, WMASTERD_UPDATE, "", 0, 1000);
	send_welled(peer, 5, WMASTERD_UPDATE, "", 0, 1000);
	usleep(100000);
	send(bad, junk, sizeof(junk), MSG_NOSIGNAL);
	usleep(100000);
	CHECK(recv(bad, &c, 1, 0) == 0, "wmasterd closed the corrupt connection");
	send_welled(good, 4, WMASTERD_FRAME, "still works", 11, 1000);
	n = recv_frame(peer, &rp, got, sizeof(got));
	CHECK(n == (int)(sizeof(struct message_hdr) + 11), "others keep working, got %d", n);
	close(bad);
	close(good);
	close(peer);
	frame_reader_free(&rp);
}

TEST(test_peer_disconnect_is_survived)
{
	int a = dial(), b = dial(), c, d;
	struct frame_reader rb;
	char got[2048];
	int n;

	frame_reader_init(&rb);
	send_welled(a, 6, WMASTERD_UPDATE, "", 0, 1000);
	send_welled(b, 7, WMASTERD_UPDATE, "", 0, 1000);
	usleep(100000);
	close(a);	/* VM powered off */
	usleep(100000);
	send_welled(b, 7, WMASTERD_FRAME, "to nobody", 9, 1000);	/* relay to a dead peer */
	usleep(100000);
	/* wmasterd must still serve new connections */
	c = dial();
	d = dial();
	CHECK(c >= 0 && d >= 0, "still accepting");
	send_welled(c, 8, WMASTERD_UPDATE, "", 0, 1000);
	send_welled(d, 9, WMASTERD_UPDATE, "", 0, 1000);
	usleep(100000);
	send_welled(c, 8, WMASTERD_FRAME, "after", 5, 1000);
	n = recv_frame(d, &rb, got, sizeof(got));
	CHECK(n == (int)(sizeof(struct message_hdr) + 5), "relay works after a peer vanished, got %d", n);
	close(b);
	close(c);
	close(d);
	frame_reader_free(&rb);
}

TEST(test_gelled_gets_nmea_and_no_radio_frames)
{
	/* radio 12: a welled and a gelled, each on its own connection */
	int w = dial(), g = dial(), other = dial(), n, i, saw_nmea = 0, saw_frame = 0;
	struct frame_reader rg, ro;
	char got[2048];
	struct message_hdr hdr = {};

	frame_reader_init(&rg);
	frame_reader_init(&ro);
	send_welled(w, 12, WMASTERD_UPDATE, "", 0, 1000);
	send_welled(other, 13, WMASTERD_UPDATE, "", 0, 1000);
	/* gelled's status message: header only, named gelled */
	memcpy(hdr.name, "gelled", 6);
	hdr.src_radio_id = 12;
	hdr.cmd = WMASTERD_UPDATE;
	hdr.len = sizeof(hdr);
	send_frame(g, &hdr, sizeof(hdr), 1000);
	usleep(200000);

	/* a frame from radio 13 reaches radio 12's welled only */
	send_welled(other, 13, WMASTERD_FRAME, "radio", 5, 1000);
	/* wmasterd sends NMEA about once a second; wait for it on gelled's connection */
	for (i = 0; i < 6 && !saw_nmea; i++) {
		n = recv_frame(g, &rg, got, sizeof(got));
		if (n > (int)sizeof(struct message_hdr)) {
			struct message_hdr *h = (struct message_hdr *)got;

			if (strncmp(h->name, "gelled", 6) == 0 &&
					strstr(got + sizeof(*h), "GPRMC") != NULL)
				saw_nmea = 1;
			else
				saw_frame = 1;	/* anything else on gelled's connection is wrong */
		}
	}
	CHECK(saw_nmea, "gelled received an NMEA RMC sentence");
	CHECK(!saw_frame, "no radio frames were sent to gelled's connection");
	n = recv_frame(w, &ro, got, sizeof(got));
	CHECK(n == (int)(sizeof(struct message_hdr) + 5), "welled got the radio frame, got %d", n);
	close(w);
	close(g);
	close(other);
	frame_reader_free(&rg);
	frame_reader_free(&ro);
}

TEST(test_gelled_ctrl_moves_a_node_over_the_stream)
{
	/* the real gelled-ctrl, told to use the stream transport by the environment
	 * only (as when sibs runs it); the NMEA sent back must show the new position */
	const char *ctrl = getenv("GELLED_CTRL_BIN");
	char cmd[512], got[2048];
	int g, i, n, moved = 0;
	struct frame_reader rg;
	struct message_hdr hdr = {};

	if (!ctrl) {
		printf("  (skipped: GELLED_CTRL_BIN not set)\n");
		return;
	}
	g = dial();
	frame_reader_init(&rg);
	memcpy(hdr.name, "gelled", 6);
	hdr.src_radio_id = 20;
	hdr.cmd = WMASTERD_UPDATE;
	hdr.len = sizeof(hdr);
	send_frame(g, &hdr, sizeof(hdr), 1000);
	usleep(200000);
	snprintf(cmd, sizeof(cmd), "WELLED_TRANSPORT=stream %s -s 127.0.0.1 -p %d -r 20 -y 40.25 -x -79.75 >/dev/null 2>&1", ctrl, port);
	CHECK(system(cmd) == 0, "gelled-ctrl exits 0");
	for (i = 0; i < 8 && !moved; i++) {
		n = recv_frame(g, &rg, got, sizeof(got) - 1);
		if (n > (int)sizeof(struct message_hdr)) {
			got[n] = '\0';
			/* 40.25 deg = 40 deg 15.0000 min N; 79.75 deg = 79 deg 45.0000 min W */
			if (strstr(got + sizeof(struct message_hdr), "4015.0000,N") &&
					strstr(got + sizeof(struct message_hdr), "07945.0000,W"))
				moved = 1;
		}
	}
	CHECK(moved, "NMEA shows the position set by gelled-ctrl");
	close(g);
	frame_reader_free(&rg);
}

/* The -b host-to-host relay: a packet from another wmasterd host (payload plus
 * a room, see send_to_hosts) must be delivered to this host's nodes. */
TEST(test_host_relay_delivers_to_nodes)
{
	int c = dial();
	struct frame_reader rc;
	char got[2048];
	char packet[512];
	struct message_hdr hdr = {};
	struct sockaddr_in to = { .sin_family = AF_INET, .sin_port = htons(2018) };
	int u, n, plen;

	frame_reader_init(&rc);
	send_welled(c, 30, WMASTERD_UPDATE, "", 0, 1000);
	usleep(200000);

	/* build what another wmasterd would send: message, then UUID_LEN of room */
	memcpy(hdr.name, "welled", 6);
	hdr.src_radio_id = 31;		/* a radio this host does not have */
	hdr.cmd = WMASTERD_FRAME;
	hdr.len = sizeof(hdr) + 9;
	memcpy(packet, &hdr, sizeof(hdr));
	memcpy(packet + sizeof(hdr), "relayed!!", 9);
	plen = sizeof(hdr) + 9;
	memset(packet + plen, 0, UUID_LEN);
	packet[plen] = '0';		/* the default room */

	u = socket(AF_INET, SOCK_DGRAM, 0);
	inet_pton(AF_INET, "127.0.0.1", &to.sin_addr);
	CHECK(sendto(u, packet, plen + UUID_LEN, 0, (struct sockaddr *)&to, sizeof(to)) > 0,
			"relay packet sent to port 2018");

	n = recv_frame(c, &rc, got, sizeof(got));
	CHECK(n == plen, "node received the relayed frame: %d bytes, want %d", n, plen);
	if (n == plen)
		CHECK(memcmp(got + sizeof(struct message_hdr), "relayed!!", 9) == 0,
				"relayed payload intact");

	/* a packet no longer than the room field must be ignored, not relayed */
	CHECK(sendto(u, packet, UUID_LEN, 0, (struct sockaddr *)&to, sizeof(to)) > 0, "short packet sent");
	usleep(300000);
	CHECK(recv_frame(c, &rc, got, sizeof(got)) == 0, "short packet was ignored");

	/* and the relay must still work afterwards (it used to close its socket) */
	CHECK(sendto(u, packet, plen + UUID_LEN, 0, (struct sockaddr *)&to, sizeof(to)) > 0, "second packet sent");
	n = recv_frame(c, &rc, got, sizeof(got));
	CHECK(n == plen, "relay still works after the first packet: %d bytes", n);

	close(u);
	close(c);
	frame_reader_free(&rc);
}

int main(int argc, char **argv)
{
	if (argc < 2) {
		printf("usage: %s <wmasterd tcp port>\n", argv[0]);
		return 2;
	}
	port = atoi(argv[1]);
	RUN(test_frame_relayed_between_two_welleds);
	RUN(test_frame_sent_one_byte_at_a_time);
	RUN(test_corrupt_length_drops_only_that_connection);
	RUN(test_peer_disconnect_is_survived);
	RUN(test_gelled_gets_nmea_and_no_radio_frames);
	RUN(test_gelled_ctrl_moves_a_node_over_the_stream);
	RUN(test_host_relay_delivers_to_nodes);
	return DONE();
}
