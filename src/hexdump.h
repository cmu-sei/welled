/* Hex and ASCII dump of a buffer, for debugging message contents. */
#ifndef HEXDUMP_H
#define HEXDUMP_H

/**
 *	Print len bytes at addr as 16 bytes per line: the offset, the bytes in
 *	hex, and the printable characters. Nothing is printed when len is not
 *	positive or addr is NULL.
 *	@param addr - start of the buffer
 *	@param len - number of bytes to print
 */
void hex_dump(void *addr, int len);

#endif
