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
