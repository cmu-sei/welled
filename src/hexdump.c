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
