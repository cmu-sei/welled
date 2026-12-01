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

/* Unit tests for the stream framing layer (src/framing.c). */
#include <stdlib.h>
#include "minitest.h"
#include "../src/framing.h"

/* encode n messages of distinct sizes/content into one byte stream */
static size_t make_stream(unsigned char *out, size_t cap, int n)
{
	size_t off = 0;
	int i;

	for (i = 0; i < n; i++) {
		unsigned char msg[300];
		size_t len = 1 + (i * 37) % 299;

		memset(msg, 'a' + i % 26, len);
		off += frame_encode(out + off, cap - off, msg, len);
	}
	return off;
}

static int verify_messages(struct frame_reader *r, int first, int count)
{
	const unsigned char *p;
	int i, got = 0;

	for (i = first; i < first + count; i++) {
		size_t len = 1 + (i * 37) % 299;
		int n = frame_reader_next(r, &p);

		if (n != (int)len || p[0] != 'a' + i % 26 || p[len - 1] != 'a' + i % 26)
			return -1;
		got++;
	}
	return got;
}

TEST(test_encode_rejects_bad_sizes)
{
	unsigned char out[16];

	CHECK(frame_encode(out, sizeof(out), "x", 0) == 0, "empty payload refused");
	CHECK(frame_encode(out, sizeof(out), "abcdefghijklm", 13) == 0, "output too small");
	CHECK(frame_encode(out, 8, "abcd", 4) == 8, "exact fit");
	CHECK(out[0] == 0 && out[1] == 0 && out[2] == 0 && out[3] == 4, "big-endian length");
	CHECK(frame_encode(out, sizeof(out), "x", FRAME_MAX_PAYLOAD + 1) == 0, "oversized refused");
}

TEST(test_single_frame_roundtrip)
{
	struct frame_reader r;
	unsigned char wire[64];
	const unsigned char *p;
	size_t n = frame_encode(wire, sizeof(wire), "hello", 5);

	frame_reader_init(&r);
	CHECK(frame_reader_next(&r, &p) == 0, "nothing buffered yet");
	CHECK(frame_reader_feed(&r, wire, n) == 0, "feed");
	CHECK(frame_reader_next(&r, &p) == 5 && memcmp(p, "hello", 5) == 0, "payload");
	CHECK(frame_reader_next(&r, &p) == 0, "drained");
	frame_reader_free(&r);
}

TEST(test_joined_frames_in_one_read)
{
	struct frame_reader r;
	unsigned char wire[8192];
	size_t n = make_stream(wire, sizeof(wire), 20);

	frame_reader_init(&r);
	CHECK(frame_reader_feed(&r, wire, n) == 0, "feed all");
	CHECK(verify_messages(&r, 0, 20) == 20, "20 messages back in order");
	frame_reader_free(&r);
}

TEST(test_split_at_every_byte)
{
	/* the worst case for a stream: one byte per recv() */
	struct frame_reader r;
	unsigned char wire[8192];
	size_t n = make_stream(wire, sizeof(wire), 12), i;
	int got = 0;

	frame_reader_init(&r);
	for (i = 0; i < n; i++) {
		const unsigned char *p;
		int len;

		CHECK(frame_reader_feed(&r, wire + i, 1) == 0, "feed byte");
		while ((len = frame_reader_next(&r, &p)) > 0) {
			size_t want = 1 + (got * 37) % 299;

			CHECK((size_t)len == want && p[0] == 'a' + got % 26, "message %d", got);
			got++;
		}
		CHECK(len == 0, "no error mid-stream");
	}
	CHECK(got == 12, "all 12 messages, got %d", got);
	frame_reader_free(&r);
}

TEST(test_split_at_every_boundary)
{
	/* two reads that split the stream at each possible offset */
	unsigned char wire[8192];
	size_t n = make_stream(wire, sizeof(wire), 6), cut;

	for (cut = 0; cut <= n; cut++) {
		struct frame_reader r;
		int a;

		frame_reader_init(&r);
		frame_reader_feed(&r, wire, cut);
		a = 0;
		{
			const unsigned char *p;

			while (frame_reader_next(&r, &p) > 0)
				a++;
		}
		frame_reader_feed(&r, wire + cut, n - cut);
		{
			const unsigned char *p;
			int len;

			while ((len = frame_reader_next(&r, &p)) > 0)
				a++;
			CHECK(len == 0, "cut %zu: no error", cut);
		}
		CHECK(a == 6, "cut %zu: %d of 6 messages", cut, a);
		frame_reader_free(&r);
	}
}

TEST(test_corrupt_length_is_an_error)
{
	struct frame_reader r;
	const unsigned char *p;
	unsigned char zero[4] = { 0, 0, 0, 0 };
	unsigned char huge[4] = { 0xff, 0xff, 0xff, 0xff };
	unsigned char over[4] = { 0, 1, 0, 1 };	/* 65537 */

	frame_reader_init(&r);
	frame_reader_feed(&r, zero, 4);
	CHECK(frame_reader_next(&r, &p) == -1, "zero length");
	frame_reader_free(&r);

	frame_reader_init(&r);
	frame_reader_feed(&r, huge, 4);
	CHECK(frame_reader_next(&r, &p) == -1, "4 GiB length");
	frame_reader_free(&r);

	frame_reader_init(&r);
	frame_reader_feed(&r, over, 4);
	CHECK(frame_reader_next(&r, &p) == -1, "one over the maximum");
	frame_reader_free(&r);
}

TEST(test_incomplete_frame_waits)
{
	struct frame_reader r;
	const unsigned char *p;
	unsigned char wire[16];
	size_t n = frame_encode(wire, sizeof(wire), "abcdef", 6);

	frame_reader_init(&r);
	frame_reader_feed(&r, wire, n - 1);
	CHECK(frame_reader_next(&r, &p) == 0, "one byte short: wait");
	frame_reader_feed(&r, wire + n - 1, 1);
	CHECK(frame_reader_next(&r, &p) == 6 && memcmp(p, "abcdef", 6) == 0, "complete");
	frame_reader_free(&r);
}

TEST(test_maximum_frame_and_buffer_growth)
{
	struct frame_reader r;
	const unsigned char *p;
	unsigned char *payload = malloc(FRAME_MAX_PAYLOAD);
	unsigned char *wire = malloc(FRAME_HDR_LEN + FRAME_MAX_PAYLOAD);
	size_t n;

	memset(payload, 0x5a, FRAME_MAX_PAYLOAD);
	n = frame_encode(wire, FRAME_HDR_LEN + FRAME_MAX_PAYLOAD, payload, FRAME_MAX_PAYLOAD);
	CHECK(n == FRAME_HDR_LEN + FRAME_MAX_PAYLOAD, "max frame encodes");
	frame_reader_init(&r);
	frame_reader_feed(&r, wire, n);
	CHECK(frame_reader_next(&r, &p) == FRAME_MAX_PAYLOAD && p[0] == 0x5a &&
			p[FRAME_MAX_PAYLOAD - 1] == 0x5a, "max frame round trip");
	frame_reader_free(&r);
	free(payload);
	free(wire);
}

int main(void)
{
	RUN(test_encode_rejects_bad_sizes);
	RUN(test_single_frame_roundtrip);
	RUN(test_joined_frames_in_one_read);
	RUN(test_split_at_every_byte);
	RUN(test_split_at_every_boundary);
	RUN(test_corrupt_length_is_an_error);
	RUN(test_incomplete_frame_waits);
	RUN(test_maximum_frame_and_buffer_growth);
	return DONE();
}
