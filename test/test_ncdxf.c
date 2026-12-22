/*
 * test_ncdxf.c - NCDXF jeladók: menetrend, állapotlista (internet nélkül)
 */
#include <stdio.h>
#include <string.h>
#include <math.h>

#include "../src/geo.h"
#include "../src/ncdxf.h"

static int fails = 0;
#define CHECK(cond) do { if (!(cond)) { printf("HIBA %s:%d: %s\n", __FILE__, __LINE__, #cond); fails++; } } while (0)

static void test_schedule(void)
{
    CHECK(ncdxf_on_air(0, 0) == 0 && ncdxf_on_air(0, 1) == 17 && ncdxf_on_air(0, 4) == 14);
    CHECK(ncdxf_on_air(10, 0) == 1 && ncdxf_on_air(10, 1) == 0);
    CHECK(ncdxf_on_air(180, 0) == 0 && ncdxf_on_air(179, 0) == 17);
    CHECK(ncdxf_seconds_left(0) == 10 && ncdxf_seconds_left(3) == 7 && ncdxf_seconds_left(10) == 10);
    for (int i = 0; i < NCDXF_BEACONS; i++) {
        double la, lo;
        CHECK(locator_to_latlon(NCDXF[i].grid, &la, &lo) == 0);
    }
}

static void test_status(void)
{
    signed char st[NCDXF_BEACONS];
    CHECK(ncdxf_parse_status("2026-12-16T03:38:25+00:00\r\n4U1UN,OFF,4\r\nW6WX,OK,\r\nXX0X,OFF,1\r\n", st) == 2);
    CHECK(st[0] == BCN_OFF && st[2] == BCN_ON && st[1] == BCN_UNKNOWN);
    CHECK(ncdxf_parse_status("<html>503</html>", st) == 0 && st[0] == BCN_UNKNOWN);
    CHECK(ncdxf_parse_status("", st) == 0);
    CHECK(ncdxf_parse_status(NULL, st) == 0);
}

int main(void)
{
    test_schedule();
    test_status();
    if (fails) { printf("%d hiba.\n", fails); return 1; }
    printf("NCDXF: minden teszt rendben.\n");
    return 0;
}
