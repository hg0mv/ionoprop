/*
 * test_rbn.c - „Ki hall engem?”: RBN sorok, vevőlista, app-mag (internet nélkül)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../src/predict.h"
#include "../src/rbn.h"

static int fails = 0;
#define CHECK(cond) do { if (!(cond)) { printf("HIBA %s:%d: %s\n", __FILE__, __LINE__, #cond); fails++; } } while (0)

static void test_parse(void)
{
    RbnSpot s;
    CHECK(rbn_parse("DX de DK9IP-#:    14025.5  HA5XX          CW    18 dB  25 WPM  CQ      1432Z", 1000, &s) == 0);
    CHECK(!strcmp(s.spotter, "DK9IP") && !strcmp(s.dx, "HA5XX") && !strcmp(s.mode, "CW"));
    CHECK(s.khz == 14025.5 && s.band == B20 && s.snr == 18 && s.speed == 25 && s.t == 1000);
    CHECK(rbn_parse("DX de KM3T-2-#:  7040.1  HA5XX  RTTY  9 dB  45 BPS  CQ  0001Z", 1000, &s) == 0);
    CHECK(!strcmp(s.spotter, "KM3T-2") && s.band == B40);
    CHECK(rbn_parse("Please enter your call:", 1000, &s) == -1);
    CHECK(rbn_parse("", 1000, &s) == -1);
    CHECK(rbn_parse("DX de DK9IP-#:    14025.5", 1000, &s) == -1);
}

static void test_match(void)
{
    CHECK(rbn_call_match("HA5XX", "ha5xx"));
    CHECK(rbn_call_match("HA5XX/P", "HA5XX"));
    CHECK(rbn_call_match("HA/OE1ABC", "OE1ABC"));
    CHECK(rbn_call_match("HA5XX", "HA5XX/M"));
    CHECK(!rbn_call_match("HA5XXA", "HA5XX"));
    CHECK(!rbn_call_match("HA5XX", ""));
}

int main(void)
{
    test_parse();
    test_match();
    if (fails) { printf("test_rbn: %d hiba\n", fails); return 1; }
    printf("test_rbn: minden rendben\n");
    return 0;
}
