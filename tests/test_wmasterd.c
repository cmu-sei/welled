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

/* Unit tests for wmasterd pure functions: NMEA generation, coordinate formatting, distance. */
#include <stdlib.h>
#include <stdint.h>
#include "minitest.h"
#include "../src/wmasterd.h"

unsigned int nmea_checksum(char *input);
void create_new_sentences(struct client *node);
int get_distance(struct client *node1, struct client *node2);
double degrees_to_radians(double deg);
double radians_to_degrees(double rad);

static unsigned int xor_body(const char *s)   /* checksum of chars between '$' and '*' */
{
	unsigned int c = 0;
	for (s = strchr(s, '$') + 1; *s && *s != '*'; s++)
		c ^= (unsigned char)*s;
	return c;
}

static void check_sentence(const char *s, const char *what)
{
	const char *star = strchr(s, '*');
	CHECK(s[0] == '$', "%s starts with '$': %s", what, s);
	CHECK(star != NULL, "%s has '*': %s", what, s);
	if (star)
		CHECK(strtoul(star + 1, NULL, 16) == xor_body(s), "%s checksum: %s (want %02X)", what, s, xor_body(s));
}

static struct client *node_at(double lat, double lon)
{
	struct client *n = calloc(1, sizeof(*n));
	n->loc.latitude = lat;
	n->loc.longitude = lon;
	return n;
}

TEST(test_nmea_checksum_matches_xor)
{
	char body[] = "GPRMC,123519,A,4807.038,N,01131.000,E,022.4,084.4,230394,003.1,W";
	CHECK(nmea_checksum(body) == 0x6A, "classic RMC example: got %02X", nmea_checksum(body));
}

TEST(test_sentences_northern_western)  /* Pittsburgh: 40.4406 N, 79.9959 W */
{
	struct client *n = node_at(40.4406, -79.9959);
	create_new_sentences(n);
	check_sentence(n->loc.nmea_rmc, "RMC"); check_sentence(n->loc.nmea_gga, "GGA");
	CHECK_STR(n->loc.nmea_rmc, "4026.43", "RMC latitude ddmm.mm");
	CHECK_STR(n->loc.nmea_rmc, ",N,", "RMC N hemisphere");
	CHECK_STR(n->loc.nmea_rmc, "07959.75", "RMC longitude dddmm.mm");
	CHECK_STR(n->loc.nmea_rmc, ",W,", "RMC W hemisphere");
	free(n);
}

TEST(test_sentences_southern_eastern)  /* Sydney: 33.8688 S, 151.2093 E */
{
	struct client *n = node_at(-33.8688, 151.2093);
	create_new_sentences(n);
	check_sentence(n->loc.nmea_rmc, "RMC");
	CHECK_STR(n->loc.nmea_rmc, "3352.12", "RMC latitude ddmm.mm (no minus sign)");
	CHECK_STR(n->loc.nmea_rmc, ",S,", "RMC S hemisphere");
	CHECK_STR(n->loc.nmea_rmc, "15112.55", "RMC longitude dddmm.mm");
	CHECK_STR(n->loc.nmea_rmc, ",E,", "RMC E hemisphere");
	free(n);
}

TEST(test_sentences_small_negative)    /* -0.5 lat: (int) truncates to 0, sign must not be lost */
{
	struct client *n = node_at(-0.5, -0.5);
	create_new_sentences(n);
	CHECK_STR(n->loc.nmea_rmc, "0030.00", "latitude 0 deg 30 min");
	CHECK_STR(n->loc.nmea_rmc, ",S,", "-0.5 is south");
	CHECK_STR(n->loc.nmea_rmc, ",W,", "-0.5 is west");
	free(n);
}

TEST(test_distance)
{
	struct client *a = node_at(40.0000, -80.0), *b = node_at(40.0180, -80.0);
	struct client *pit = node_at(40.4406, -79.9959), *phl = node_at(39.9526, -75.1652);
	CHECK_NEAR(get_distance(a, b), 2001, 2, "0.018 deg latitude (seen 2001 m in the mesh test)");
	CHECK(get_distance(a, a) == 0, "co-located nodes: got %d", get_distance(a, a));
	CHECK_NEAR(get_distance(pit, phl), 411000, 3000, "Pittsburgh-Philadelphia great circle (m)");
	CHECK(get_distance(pit, phl) == get_distance(phl, pit), "symmetric");
	free(a); free(b); free(pit); free(phl);
}

TEST(test_degree_radian_roundtrip)
{
	CHECK_NEAR(degrees_to_radians(180), M_PI, 1e-12, "180 deg");
	CHECK_NEAR(radians_to_degrees(degrees_to_radians(37.25)), 37.25, 1e-9, "round trip");
}

int main(void)
{
	RUN(test_nmea_checksum_matches_xor);
	RUN(test_sentences_northern_western);
	RUN(test_sentences_southern_eastern);
	RUN(test_sentences_small_negative);
	RUN(test_distance);
	RUN(test_degree_radian_roundtrip);
	return DONE();
}
