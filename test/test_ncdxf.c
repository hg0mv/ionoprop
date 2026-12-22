/*
 * test_ncdxf.c - NCDXF jeladók: menetrend, állapotlista (internet nélkül)
 */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stdlib.h>

#include "../src/geo.h"
#include "../src/i18n.h"
#include "../src/ncdxf.h"
#include "../src/rig.h"
#include "../src/appcore.h"
#include "../third_party/cJSON.h"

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

static PropData pd;
static IonoModel im;

static void test_eval(void)
{
    double qlat, qlon;
    CHECK(locator_to_latlon("KN07sp", &qlat, &qlon) == 0);
    time_t now = 1798000000;                     /* 2026. december */
    model_init(&im, &pd, now, 3 * 3600, 25);

    /* a modell ideje a hívás után ugyanaz, mint előtte (előretolt időcsúszka) */
    model_set_time(&im, now + 5 * 3600);
    NcdxfRow row[NCDXF_BANDS];
    ncdxf_eval(&im, &pd, qlat, qlon, now, NULL, row);
    CHECK(im.t == now + 5 * 3600);
    for (int k = 0; k < NCDXF_BANDS; k++) {
        CHECK(row[k].beacon == ncdxf_on_air(now, k));
        CHECK(row[k].next == ncdxf_on_air(now + 10, k));
        CHECK(row[k].status == BCN_UNKNOWN);
        CHECK(row[k].grade >= 0 && row[k].grade <= 3);
        CHECK(row[k].dist_km > 0 && isfinite(row[k].bearing));
    }

    /* a saját üzemmód és teljesítmény nem számít */
    NcdxfRow a[NCDXF_BANDS], b[NCDXF_BANDS];
    for (int i = 0; i < NCDXF_BEACONS; i++) {
        time_t t = now - now % 180 + i * 10;
        g_mode = MODE_SSB; g_power_w = 5;
        ncdxf_eval(&im, &pd, qlat, qlon, t, NULL, a);
        g_mode = MODE_FT8; g_power_w = 1000;
        ncdxf_eval(&im, &pd, qlat, qlon, t, NULL, b);
        for (int k = 0; k < NCDXF_BANDS; k++) CHECK(a[k].grade == b[k].grade);
    }
    g_mode = MODE_SSB; g_power_w = 100;

    /* állapot átadása, és QTH közvetlenül egy jeladó mellett (OH2B, 20 m) */
    signed char st[NCDXF_BEACONS] = { 0 };
    st[13] = BCN_OFF;
    CHECK(locator_to_latlon(NCDXF[13].grid, &qlat, &qlon) == 0);
    time_t t = now - now % 180 + 130;
    ncdxf_eval(&im, &pd, qlat, qlon, t, st, row);
    CHECK(row[0].beacon == 13 && row[0].status == BCN_OFF);
    CHECK(row[0].dist_km < 10 && isfinite(row[0].bearing));
    CHECK(row[0].grade >= 0 && row[0].grade <= 3);
}

static void test_rig(void)
{
    char err[128] = "";
    CHECK(rig_tune_freq(NULL, 14100000L, MODE_CW, err, sizeof err) == -1);
    CHECK(err[0] != '\0');
}

static void test_appcore(void)
{
    /* saját, ideiglenes könyvtár, hogy a teszt ne nyúljon a valódi fájlokhoz */
    char tmpl[] = "/tmp/ionoprop_bcn_XXXXXX";
    char *dir = mkdtemp(tmpl);
    CHECK(dir != NULL);
    AppCore *a = ac_new(dir, dir);
    CHECK(a != NULL);

    CHECK(ac_load_beacon_status(a, "<html>503</html>") == 0);
    CHECK(ac_load_beacon_status(a, "4U1UN,OFF,4\n") == 1);
    CHECK(ac_load_beacon_status(a, NULL) == 0);

    /* az első újraszámolás előtt is működik */
    char *js = ac_beacons_json(a, 0);
    cJSON *r = js ? cJSON_Parse(js) : NULL;
    cJSON *rows = cJSON_GetObjectItem(r, "rows");
    CHECK(cJSON_GetArraySize(rows) == NCDXF_BANDS);
    cJSON *first = cJSON_GetArrayItem(rows, 0);
    CHECK(!strcmp(cJSON_GetStringValue(cJSON_GetObjectItem(first, "call")), "4U1UN"));
    CHECK(cJSON_GetObjectItem(first, "status")->valueint == BCN_OFF);
    CHECK(!strcmp(cJSON_GetStringValue(cJSON_GetObjectItem(r, "utc")), "00:00:00"));
    CHECK(cJSON_GetObjectItem(r, "left")->valueint == 10);
    cJSON_Delete(r);
    free(js);

    CHECK(ac_select_beacon(a, 99) == -1);
    CHECK(ac_select_beacon(a, -1) == -1);
    CHECK(ac_select_beacon(a, 0) >= 0);
    ac_recompute(a);
    js = ac_state_json(a);
    CHECK(js && strstr(js, "\"4U1UN\""));       /* a jeladó a kijelölt cél neve */
    free(js);
    ac_free(a);
}

/* az ismeretlen állapot látszik: a "nincs lista" nem néz ki úgy, mint az "ad" */
static void test_chance(void)
{
    g_lang = LANG_HU;
    CHECK(!strcmp(ncdxf_chance(BCN_ON, 3), "+++"));
    CHECK(!strcmp(ncdxf_chance(BCN_UNKNOWN, 3), "+++ ?"));
    CHECK(!strcmp(ncdxf_chance(BCN_UNKNOWN, 0), "zárva ?"));
    CHECK(!strcmp(ncdxf_chance(BCN_ON, 0), "zárva"));
    CHECK(!strcmp(ncdxf_chance(BCN_OFF, 3), "nem ad"));
}

/* a menetrend az app-mag nélkül is lekérhető (Android: letöltés közben) */
static void test_schedule_json(void)
{
    char *js = ncdxf_schedule_json(86400 + 3 * 3600 + 13);
    cJSON *r = js ? cJSON_Parse(js) : NULL;
    CHECK(!strcmp(cJSON_GetStringValue(cJSON_GetObjectItem(r, "utc")), "03:00:13"));
    CHECK(cJSON_GetObjectItem(r, "left")->valueint == 7);
    cJSON *rows = cJSON_GetObjectItem(r, "rows");
    CHECK(cJSON_GetArraySize(rows) == NCDXF_BANDS);
    cJSON *first = cJSON_GetArrayItem(rows, 0);
    CHECK(!strcmp(cJSON_GetStringValue(cJSON_GetObjectItem(first, "call")), "VE8AT"));
    CHECK(!strcmp(cJSON_GetStringValue(cJSON_GetObjectItem(first, "next")), "W6WX"));
    CHECK(cJSON_GetObjectItem(first, "khz")->valueint == 14100);
    cJSON_Delete(r);
    free(js);
}

/* kis ablakban az oszlopok összemennek, nem lógnak ki */
static void test_columns(void)
{
    static const int base[4] = { 100, 200, 300, 40 };
    int out[4];
    ncdxf_fit_columns(base, 4, 800, out);
    CHECK(out[0] == 100 && out[1] == 200 && out[2] == 300 && out[3] == 40);
    ncdxf_fit_columns(base, 4, 492, out);
    CHECK(out[0] + out[1] + out[2] + out[3] <= 492);
    CHECK(out[0] >= 70 && out[2] >= 220);
}

int main(void)
{
    test_schedule();
    test_status();
    test_eval();
    test_rig();
    test_appcore();
    test_chance();
    test_schedule_json();
    test_columns();
    if (fails) { printf("%d hiba.\n", fails); return 1; }
    printf("NCDXF: minden teszt rendben.\n");
    return 0;
}
