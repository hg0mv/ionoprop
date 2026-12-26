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

static void test_store(void)
{
    static RbnStore st;
    CHECK(rbn_load_nodes(&st, "[{\"call\":\"DK9IP\",\"grid\":\"JN48EE\"},{\"call\":\"BAD\",\"grid\":\"\"}]") == 1);
    CHECK(rbn_node(&st, "DK9IP") && !rbn_node(&st, "BAD") && !rbn_node(&st, "N0NE"));
    CHECK(rbn_node(&st, "DK9IP-2") == rbn_node(&st, "DK9IP"));
    CHECK(rbn_load_nodes(&st, "<html>") == 0 && st.nnodes == 1);
    CHECK(rbn_load_nodes(&st, NULL) == 0 && st.nnodes == 1);

    RbnSpot a = { .t = 100, .band = B20, .snr = 5, .spotter = "DK9IP" }, b = a;
    b.t = 200; b.snr = 9;
    rbn_add(&st, &a); rbn_add(&st, &b);
    CHECK(st.n == 1 && st.s[0].snr == 9);
    b.band = B40; rbn_add(&st, &b);
    CHECK(st.n == 2);
    rbn_expire(&st, 200 + RBN_KEEP + 1);
    CHECK(st.n == 0);

    /* tele tár: a legrégebbi bejegyzés helyére kerül az új */
    for (int i = 0; i <= RBN_MAX; i++) {
        RbnSpot s = { .t = 1000 + i, .band = B20 };
        snprintf(s.spotter, sizeof s.spotter, "N%d", i);
        rbn_add(&st, &s);
    }
    CHECK(st.n == RBN_MAX && !strcmp(st.s[0].spotter, "N512"));
}

int main(void)
{
    test_parse();
    test_match();
    test_store();
    if (fails) { printf("test_rbn: %d hiba\n", fails); return 1; }
    printf("test_rbn: minden rendben\n");
    return 0;
}
