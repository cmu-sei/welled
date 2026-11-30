/* Length-prefixed framing for stream transports (vsock STREAM, TCP).
 *
 * welled and wmasterd exchange discrete messages. Datagram sockets keep the
 * message boundaries; stream sockets do not, so each message is sent as a
 * frame: a 4-byte big-endian payload length followed by the payload.
 * The reader copes with frames split across, or joined in, any number of
 * recv() calls.
 */
#ifndef FRAMING_H
#define FRAMING_H

#include <stddef.h>

/** bytes of length prefix in front of every payload */
#define FRAME_HDR_LEN		4
/** largest payload accepted (hwsim frames and control messages are well below) */
#define FRAME_MAX_PAYLOAD	65536

struct frame_reader {
	unsigned char *buf;	/* buffered, not yet consumed bytes */
	size_t len;		/* bytes in buf */
	size_t cap;		/* allocated size of buf */
	size_t consumed;	/* bytes at the front already returned by next() */
};

/** write one frame (header + payload) into out; returns its size, or 0 if
 *  the payload is empty or too large, or out_cap is too small */
size_t frame_encode(unsigned char *out, size_t out_cap,
		const void *payload, size_t payload_len);

void frame_reader_init(struct frame_reader *r);
void frame_reader_free(struct frame_reader *r);

/** append bytes received from the stream; 0 on success, -1 out of memory */
int frame_reader_feed(struct frame_reader *r, const void *data, size_t n);

/** get the next complete frame.
 *  returns the payload length (> 0) and sets *payload (valid until the next
 *  feed or next call), 0 if no complete frame is buffered yet, or -1 if the
 *  stream is corrupt (zero or oversized length); the caller must then close
 *  the connection because the framing cannot be resynchronized. */
int frame_reader_next(struct frame_reader *r, const unsigned char **payload);

#endif
