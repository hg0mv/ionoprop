/*
 * test_rbn.c - „Ki hall engem?”: RBN sorok, vevőlista, app-mag (internet nélkül)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../src/appcore.h"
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
    /* valódi sor a telnet.reversebeacon.net:7000-ről (2027-01-01) */
    CHECK(rbn_parse("DX de HA1VHF-#:  7017.00  II4ARTI        CW    11 dB  28 WPM  CQ      1841Z", 1000, &s) == 0);
    CHECK(!strcmp(s.spotter, "HA1VHF") && !strcmp(s.dx, "II4ARTI") && !strcmp(s.mode, "CW"));
    CHECK(s.khz == 7017.0 && s.band == B40 && s.snr == 11 && s.speed == 28);
    CHECK(rbn_parse("Please enter your call:", 1000, &s) == -1);
    CHECK(rbn_parse("", 1000, &s) == -1);
    CHECK(rbn_parse("DX de DK9IP-#:    14025.5", 1000, &s) == -1);
    /* csonka sor: a végén nincs ott az időpont */
    CHECK(rbn_parse("DX de DK9IP-#:  14025.5  HA5XX  CW  1", 1000, &s) == -1);
    CHECK(rbn_parse("DX de DK9IP-#:  14025.5  HA5XX  CW  18 dB", 1000, &s) == -1);
    CHECK(rbn_parse("DX de DK9IP-#:  14025.5  HA5XX  CW  18 dB  25 WPM  CQ  14", 1000, &s) == -1);
    CHECK(rbn_parse("DX de DK9IP-#:  14025.5  HA5XX  CW  18 dB  25 WPM  CQ  1432Z\r", 1000, &s) == 0);
}

static void test_match(void)
{
    CHECK(rbn_call_match("HA5XX", "ha5xx"));
    CHECK(rbn_call_match("HA5XX/P", "HA5XX"));
    CHECK(rbn_call_match("HA/OE1ABC", "OE1ABC"));
    CHECK(rbn_call_match("HA5XX", "HA5XX/M"));
    /* az előtag ugyanolyan hosszú vagy hosszabb, mint a hívójel */
    CHECK(rbn_call_match("PJ2/W1A", "W1A"));
    CHECK(rbn_call_match("W1A", "PJ2/W1A"));
    CHECK(rbn_call_match("VP2E/K1A", "K1A"));
    CHECK(rbn_call_match("W1A/VE3", "W1A"));
    CHECK(!rbn_call_match("PJ2/K1B", "PJ2/W1A"));
    /* a toldalék maga is hívójelnek látszhat */
    CHECK(rbn_call_match("DL1ABC/VK9X", "DL1ABC"));
    CHECK(rbn_call_match("HA5XX/VP2E", "HA5XX"));
    CHECK(rbn_call_match("VP2E/HG200", "HG200"));
    CHECK(rbn_call_match("K1A", "VP2E/K1A"));
    CHECK(!rbn_call_match("G3XYZ/VK9X", "DL1ABC/VK9X"));
    CHECK(!rbn_call_match("VP2E/K1B", "VP2E/K1A"));
    CHECK(rbn_call_match("HA5XX/M", "HA5XX/P"));
    CHECK(rbn_call_match("HA/OE1ABC/P", "HA/OE1ABC"));
    CHECK(rbn_call_match("HA5XX/QRP", "HA5XX/MM"));
    CHECK(rbn_call_match("HA/OE1ABC/LH", "HA/OE1ABC"));
    CHECK(rbn_call_match("HA/OE1ABC/QRPP", "HA/OE1ABC"));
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

static void test_appcore(void)
{
    char tmpl[] = "/tmp/ionoprop_rbn_XXXXXX";
    char *dir = mkdtemp(tmpl);
    CHECK(dir != NULL);
    AppCore *a = ac_new(dir, dir);
    CHECK(a != NULL);
    ac_set_locator(a, "KN07");
    time_t now = time(NULL);
    const char *L = "DX de DK9IP-#:  14025.5  HA5XX  CW  18 dB  25 WPM  CQ  1432Z";

    CHECK(ac_rbn_line(a, L, now) == 0);                 /* nincs hívójel */
    ac_rbn_set_call(a, "HA5XX");
    CHECK(ac_rbn_line(a, "DX de DK9IP-#:  14025.5  OE1ABC  CW  18 dB  25 WPM  CQ  1432Z", now) == 0);
    CHECK(ac_rbn_line(a, L, now) == 1);
    char *j = ac_rbn_json(a, now + 180);
    CHECK(strstr(j, "\"spotter\":\"DK9IP\"") && strstr(j, "\"age\":3") && !strstr(j, "bearing"));
    free(j);

    enum { W = 400, HH = 200 };
    static uint32_t plain[W * HH], lines[W * HH];
    ac_recompute(a);
    CHECK(ac_load_json(a, NULL, NULL, NULL, NULL) == 0);
    CHECK(ac_rbn_load_nodes(a, "[{\"call\":\"DK9IP\",\"grid\":\"JN48EE\"}]") == 1);
    ac_rbn_show(a, 0);
    CHECK(ac_render_map(a, plain, W, HH, W, -2, 0, 1) == 0);
    ac_rbn_show(a, 1);
    CHECK(ac_render_map(a, lines, W, HH, W, -2, 0, 1) == 0);
    CHECK(memcmp(plain, lines, sizeof plain) != 0);
    CHECK(ac_render_map(a, lines, W, HH, W, B40, 0, 1) == 0);   /* más sáv: nincs vonal */
    ac_rbn_show(a, 0);
    CHECK(ac_render_map(a, plain, W, HH, W, B40, 0, 1) == 0);
    CHECK(memcmp(plain, lines, sizeof plain) == 0);

    j = ac_rbn_json(a, now);
    CHECK(strstr(j, "\"bearing\":") && strstr(j, "\"chance\":"));
    free(j);
    ac_rbn_set_call(a, "HA5XX");                        /* ugyanaz: megmarad */
    j = ac_rbn_json(a, now);
    CHECK(strstr(j, "DK9IP"));
    free(j);
    ac_rbn_set_call(a, "OE1ABC");
    j = ac_rbn_json(a, now);
    CHECK(strstr(j, "\"rows\":[]"));
    free(j);
    ac_free(a);
}

int main(void)
{
    test_parse();
    test_match();
    test_store();
    test_appcore();
    if (fails) { printf("test_rbn: %d hiba\n", fails); return 1; }
    printf("test_rbn: minden rendben\n");
    return 0;
}
