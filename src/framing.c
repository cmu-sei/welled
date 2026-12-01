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

/* Length-prefixed framing for stream transports; see framing.h. */
#include <stdlib.h>
#include <string.h>
#include "framing.h"

size_t frame_encode(unsigned char *out, size_t out_cap,
		const void *payload, size_t payload_len)
{
	if (payload_len == 0 || payload_len > FRAME_MAX_PAYLOAD ||
			out_cap < FRAME_HDR_LEN + payload_len)
		return 0;
	out[0] = (payload_len >> 24) & 0xff;
	out[1] = (payload_len >> 16) & 0xff;
	out[2] = (payload_len >> 8) & 0xff;
	out[3] = payload_len & 0xff;
	memcpy(out + FRAME_HDR_LEN, payload, payload_len);
	return FRAME_HDR_LEN + payload_len;
}

void frame_reader_init(struct frame_reader *r)
{
	memset(r, 0, sizeof(*r));
}

void frame_reader_free(struct frame_reader *r)
{
	free(r->buf);
	memset(r, 0, sizeof(*r));
}

/* drop the bytes already handed out */
static void compact(struct frame_reader *r)
{
	if (r->consumed == 0)
		return;
	memmove(r->buf, r->buf + r->consumed, r->len - r->consumed);
	r->len -= r->consumed;
	r->consumed = 0;
}

int frame_reader_feed(struct frame_reader *r, const void *data, size_t n)
{
	unsigned char *nbuf;
	size_t need;

	compact(r);
	need = r->len + n;
	if (need < r->len)
		return -1;
	if (need > r->cap) {
		size_t cap = r->cap ? r->cap : 4096;

		while (cap < need)
			cap *= 2;
		nbuf = realloc(r->buf, cap);
		if (!nbuf)
			return -1;
		r->buf = nbuf;
		r->cap = cap;
	}
	if (n)
		memcpy(r->buf + r->len, data, n);
	r->len += n;
	return 0;
}

int frame_reader_next(struct frame_reader *r, const unsigned char **payload)
{
	const unsigned char *p = r->buf + r->consumed;
	size_t avail = r->len - r->consumed;
	size_t plen;

	if (avail < FRAME_HDR_LEN)
		return 0;
	plen = ((size_t)p[0] << 24) | ((size_t)p[1] << 16) |
		((size_t)p[2] << 8) | p[3];
	if (plen == 0 || plen > FRAME_MAX_PAYLOAD)
		return -1;
	if (avail < FRAME_HDR_LEN + plen)
		return 0;
	*payload = p + FRAME_HDR_LEN;
	r->consumed += FRAME_HDR_LEN + plen;
	return (int)plen;
}
