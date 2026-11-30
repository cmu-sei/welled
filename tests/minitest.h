/* Minimal unit-test helpers: no external framework, so `make check` runs anywhere. */
#ifndef MINITEST_H
#define MINITEST_H
#include <stdio.h>
#include <string.h>
#include <math.h>
static int mt_run, mt_fail;
#define CHECK(cond, ...) do { mt_run++; if (!(cond)) { mt_fail++; \
	printf("  FAIL %s:%d: %s -- ", __FILE__, __LINE__, #cond); printf(__VA_ARGS__); printf("\n"); } } while (0)
#define CHECK_NEAR(a, b, tol, what) CHECK(fabs((double)(a) - (double)(b)) <= (tol), "%s: got %.6f, want %.6f +/- %g", what, (double)(a), (double)(b), (double)(tol))
#define CHECK_STR(hay, needle, what) CHECK(strstr((hay), (needle)) != NULL, "%s: '%s' not in '%s'", what, needle, hay)
#define TEST(name) static void name(void)
#define RUN(name) do { printf("- %s\n", #name); name(); } while (0)
#define DONE() (printf("%d checks, %d failed\n", mt_run, mt_fail), mt_fail ? 1 : 0)
#endif
