/*
 * ncdxf.c - NCDXF/IARU jeladók
 */
#include <string.h>

#include "ncdxf.h"
#include "geo.h"

const Beacon NCDXF[NCDXF_BEACONS] = {
    {"4U1UN",  "New York",       "New York",     "FN30as"},
    {"VE8AT",  "Kanada",         "Canada",       "CP38gh"},
    {"W6WX",   "Kalifornia",     "California",   "CM97bd"},
    {"KH6RS",  "Hawaii",         "Hawaii",       "BL10ts"},
    {"ZL6B",   "Új-Zéland",      "New Zealand",  "RE78tw"},
    {"VK6RBP", "Ausztrália",     "Australia",    "OF87av"},
    {"JA2IGY", "Japán",          "Japan",        "PM84jk"},
    {"RR9O",   "Novoszibirszk",  "Novosibirsk",  "NO14kx"},
    {"VR2B",   "Hongkong",       "Hong Kong",    "OL72bg"},
    {"4S7B",   "Srí Lanka",      "Sri Lanka",    "MJ96wv"},
    {"ZS6DN",  "Dél-Afrika",     "South Africa", "KG33xi"},
    {"5Z4B",   "Kenya",          "Kenya",        "KI88kv"},
    {"4X6TU",  "Izrael",         "Israel",       "KM72jb"},
    {"OH2B",   "Finnország",     "Finland",      "KP20eh"},
    {"CS3B",   "Madeira",        "Madeira",      "IM12jt"},
    {"LU4AA",  "Argentína",      "Argentina",    "GF05tj"},
    {"OA4B",   "Peru",           "Peru",         "FH17mw"},
    {"YV5B",   "Venezuela",      "Venezuela",    "FK60nd"},
};

const int NCDXF_KHZ[NCDXF_BANDS]  = { 14100, 18110, 21150, 24930, 28200 };
const int NCDXF_BAND[NCDXF_BANDS] = { B20, B17, B15, B12, B10 };

int ncdxf_on_air(time_t t, int band)
{
    int slot = (int)((t % 180) / 10);
    return (slot - band + NCDXF_BEACONS) % NCDXF_BEACONS;
}

int ncdxf_seconds_left(time_t t)
{
    return 10 - (int)(t % 10);
}

int ncdxf_parse_status(const char *csv, signed char st[NCDXF_BEACONS])
{
    int n = 0;
    memset(st, BCN_UNKNOWN, NCDXF_BEACONS);
    for (const char *line = csv; line && *line; ) {
        size_t len = strcspn(line, "\r\n");
        const char *comma = memchr(line, ',', len);
        if (comma) {
            size_t cl = (size_t)(comma - line);
            size_t rest = len - cl - 1;
            const char *v = comma + 1;
            signed char s = rest >= 3 && !strncmp(v, "OFF", 3) ? BCN_OFF
                          : rest >= 2 && !strncmp(v, "OK", 2) ? BCN_ON : BCN_UNKNOWN;
            for (int i = 0; s != BCN_UNKNOWN && i < NCDXF_BEACONS; i++)
                if (strlen(NCDXF[i].call) == cl && !memcmp(NCDXF[i].call, line, cl)) {
                    if (st[i] == BCN_UNKNOWN) n++;
                    st[i] = s;
                }
        }
        line += len;
        line += strspn(line, "\r\n");
    }
    return n;
}

void ncdxf_eval(IonoModel *m, const PropData *d, double qlat, double qlon, time_t now,
                const signed char *st, NcdxfRow row[NCDXF_BANDS])
{
    time_t keep = m->t;
    model_set_time(m, now);
    for (int k = 0; k < NCDXF_BANDS; k++) {
        NcdxfRow *w = &row[k];
        w->beacon = ncdxf_on_air(now, k);
        w->next = ncdxf_on_air(now + 10, k);
        w->status = st ? st[w->beacon] : BCN_UNKNOWN;

        Target t;
        memset(&t, 0, sizeof t);
        locator_to_latlon(NCDXF[w->beacon].grid, &t.lat, &t.lon);
        w->dist_km = distance_km(qlat, qlon, t.lat, t.lon);
        w->bearing = bearing_deg(qlat, qlon, t.lat, t.lon);
        t.nvis = w->dist_km < 300.0;

        PathResult r;
        predict_path(m, d, qlat, qlon, &t, &r);
        double f = NCDXF_KHZ[k] / 1000.0, ratio, absorb;
        predict_at_freq(&r, f, &ratio, &absorb);
        int flare = r.haf_eff > 0 && f < r.haf_eff;
        w->grade = predict_grade_st(ratio, absorb, r.polar_pen, flare,
                                    MODE_CW, station_db_for(100, g_ant));
    }
    model_set_time(m, keep);
}
