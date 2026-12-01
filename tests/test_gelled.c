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

/* Unit tests for gelled land/water classification (patch 0007). */
#include "minitest.h"
int land_or_sea_check_color(int red, int green, int blue);
extern int loglevel;

TEST(test_water_and_land_colours)
{
	CHECK(land_or_sea_check_color(170, 211, 223) == 1, "OSM Carto water #aad3df");
	CHECK(land_or_sea_check_color(181, 208, 208) == 1, "older water #b5d0d0");
	CHECK(land_or_sea_check_color(242, 239, 233) == 0, "land background");
	CHECK(land_or_sea_check_color(252, 214, 164) == 0, "secondary road (seen at Pittsburgh)");
	CHECK(land_or_sea_check_color(173, 209, 158) == 0, "forest (seen in PA)");
	CHECK(land_or_sea_check_color(255, 255, 255) == 0, "white is not water");
}

int main(void)
{
	loglevel = -1;
	RUN(test_water_and_land_colours);
	return DONE();
}
