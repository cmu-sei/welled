/* Hex and ASCII dump of a buffer; see hexdump.h. */
#include <stdio.h>
#include "hexdump.h"

/** bytes shown per line */
#define HEX_DUMP_WIDTH	16

void hex_dump(void *addr, int len)
{
	const unsigned char *pc = addr;
	int i;
	int j;

	if (!pc || len <= 0)
		return;

	for (i = 0; i < len; i += HEX_DUMP_WIDTH) {
		printf("  %04x ", i);

		for (j = 0; j < HEX_DUMP_WIDTH; j++) {
			if (i + j < len)
				printf(" %02x", pc[i + j]);
			else
				printf("   ");	/* pad a short last line */
		}

		printf("  ");
		for (j = 0; j < HEX_DUMP_WIDTH && i + j < len; j++) {
			unsigned char c = pc[i + j];

			putchar((c < 0x20 || c > 0x7e) ? '.' : c);
		}
		putchar('\n');
	}
}
