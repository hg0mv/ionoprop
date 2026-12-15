/*
 * parse.c - a letöltött JSON adatok feldolgozása (cJSON)
 *
 * A források néha szövegként adják a számokat (pl. "14.6"), néha
 * számként, néha null-t adnak - a json_num() mindhármat kezeli.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "../third_party/cJSON.h"
#include "parse.h"
#include "geo.h"

/* ---------- segédfüggvények ---------- */

/* Napok száma 1970-01-01 óta (Howard Hinnant algoritmusa).
 * Így nem kell a timegm(), ami Windowson nincs. */
static long days_from_civil(int y, int m, int d)
{
    y -= m <= 2;
    long era = (y >= 0 ? y : y - 399) / 400;
    long yoe = y - era * 400;
    long doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

time_t parse_iso_time(const char *s)
{
    int Y, M, D, h = 0, m = 0;
    double sec = 0;
    if (!s) return 0;
    /* a dátum és idő között 'T' vagy szóköz lehet */
    int n = sscanf(s, "%4d-%2d-%2d%*1[T ]%2d:%2d:%lf", &Y, &M, &D, &h, &m, &sec);
    if (n < 3) return 0;
    if (M < 1 || M > 12 || D < 1 || D > 31) return 0;
    return (time_t)(days_from_civil(Y, M, D) * 86400L + h * 3600L + m * 60L + (long)sec);
}

static double json_num(const cJSON *it)
{
    if (!it) return IONO_NAN;
    if (cJSON_IsNumber(it)) return it->valuedouble;
    if (cJSON_IsString(it) && it->valuestring && *it->valuestring) {
        char *end;
        double v = strtod(it->valuestring, &end);
        if (end != it->valuestring) return v;
    }
    return IONO_NAN;
}

static const char *json_str(const cJSON *obj, const char *key)
{
    const cJSON *it = cJSON_GetObjectItemCaseSensitive(obj, key);
    return (cJSON_IsString(it) && it->valuestring) ? it->valuestring : NULL;
}

static double get_num(const cJSON *obj, const char *key)
{
    return json_num(cJSON_GetObjectItemCaseSensitive(obj, key));
}

static cJSON *parse_array(const char *json, const char *what)
{
    cJSON *root = cJSON_Parse(json);
    if (!root) {
        fprintf(stderr, "Hibás JSON (%s)\n", what);
        return NULL;
    }
    if (!cJSON_IsArray(root)) {
        fprintf(stderr, "Váratlan formátum (%s): nem tömb\n", what);
        cJSON_Delete(root);
        return NULL;
    }
    return root;
}

/* ---------- KC2G ionoszonda-adatok ---------- */

static int cmp_dist(const void *a, const void *b)
{
    double da = ((const IonoStation *)a)->dist_km;
    double db = ((const IonoStation *)b)->dist_km;
    return (da > db) - (da < db);
}

int parse_kc2g_stations(const char *json, PropData *pd, double qth_lat, double qth_lon)
{
    cJSON *root = parse_array(json, "KC2G stations.json");
    if (!root) return -1;

    pd->count = 0;
    const cJSON *e;
    cJSON_ArrayForEach(e, root) {
        if (pd->count >= IONO_MAX_STATIONS) break;
        const cJSON *stn = cJSON_GetObjectItemCaseSensitive(e, "station");
        if (!cJSON_IsObject(stn)) continue;

        IonoStation s;
        memset(&s, 0, sizeof s);

        double lat = get_num(stn, "latitude");
        double lon = get_num(stn, "longitude");
        if (isnan(lat) || isnan(lon)) continue;   /* hely nélkül nem használható */
        s.lat = lat;
        s.lon = norm_lon(lon);

        const char *code = json_str(stn, "code");
        const char *name = json_str(stn, "name");
        snprintf(s.code, sizeof s.code, "%s", code ? code : "?");
        snprintf(s.name, sizeof s.name, "%s", name ? name : "?");

        s.time = parse_iso_time(json_str(e, "time"));
        s.fof2 = get_num(e, "fof2");
        s.mufd = get_num(e, "mufd");
        s.hmf2 = get_num(e, "hmf2");
        s.md   = get_num(e, "md");
        s.foes = get_num(e, "foes");
        if (!(s.foes > 0.5 && s.foes < 30)) s.foes = IONO_NAN;
        double cs = get_num(e, "cs");
        s.cs = isnan(cs) ? 0 : (int)lround(cs);

        /* ha nincs md, de van MUF és foF2, kiszámoljuk */
        if (isnan(s.md) && s.mufd > 0 && s.fof2 > 0)
            s.md = s.mufd / s.fof2;

        s.dist_km = distance_km(qth_lat, qth_lon, s.lat, s.lon);
        pd->st[pd->count++] = s;
    }
    cJSON_Delete(root);

    qsort(pd->st, (size_t)pd->count, sizeof(IonoStation), cmp_dist);
    pd->have_stations = pd->count > 0;
    return pd->count;
}

/* ---------- NOAA SWPC: 10,7 cm napfluxus ---------- */

int parse_swpc_f107(const char *json, SolarData *sd)
{
    cJSON *root = parse_array(json, "SWPC f107_cm_flux.json");
    if (!root) return -1;

    time_t best_t = 0, mean_t = 0;
    const cJSON *e;
    cJSON_ArrayForEach(e, root) {
        time_t t = parse_iso_time(json_str(e, "time_tag"));
        double flux = get_num(e, "flux");
        double mean = get_num(e, "ninety_day_mean");
        if (t > best_t && flux > 0) {
            best_t = t;
            sd->sfi = flux;
            sd->sfi_time = t;
        }
        if (t > mean_t && mean > 0) {
            mean_t = t;
            sd->sfi_90day = mean;
        }
    }
    cJSON_Delete(root);
    return best_t ? 0 : -1;
}

/* ---------- NOAA SWPC: Kp-index ---------- */

int parse_swpc_kp(const char *json, SolarData *sd)
{
    cJSON *root = parse_array(json, "SWPC planetary_k_index_1m.json");
    if (!root) return -1;

    time_t best_t = 0;
    const cJSON *e;
    cJSON_ArrayForEach(e, root) {
        time_t t = parse_iso_time(json_str(e, "time_tag"));
        double kp = get_num(e, "estimated_kp");
        if (isnan(kp)) kp = get_num(e, "kp_index");
        if (t > best_t && kp >= 0) {
            best_t = t;
            sd->kp = kp;
            sd->kp_time = t;
        }
    }
    cJSON_Delete(root);
    return best_t ? 0 : -1;
}

/* ---------- NOAA SWPC: Kp-előrejelzés ----------
 * Kétféle formátum létezik (2026 tavaszán váltott a NOAA):
 *   régi: [["time_tag","kp","observed","noaa_scale"], ["2026-11-11 00:00:00","2.33","observed",null], ...]
 *   új:   [{"time_tag":"2026-11-11T00:00:00","kp":2.33,"observed":"observed",...}, ...]
 * Mindkettőt elfogadjuk. */
int parse_swpc_kp_forecast(const char *json, SolarData *sd)
{
    cJSON *root = parse_array(json, "SWPC noaa-planetary-k-index-forecast.json");
    if (!root) return -1;
    sd->nkpf = 0;
    int col_t = -1, col_kp = -1;
    const cJSON *e;
    cJSON_ArrayForEach(e, root) {
        time_t t = 0;
        double kp = IONO_NAN;
        if (cJSON_IsArray(e)) {
            if (col_t < 0) {                     /* fejléc sor */
                int i = 0;
                const cJSON *h;
                cJSON_ArrayForEach(h, e) {
                    if (cJSON_IsString(h) && strcmp(h->valuestring, "time_tag") == 0) col_t = i;
                    if (cJSON_IsString(h) && strcmp(h->valuestring, "kp") == 0) col_kp = i;
                    i++;
                }
                if (col_t < 0 || col_kp < 0) break;
                continue;
            }
            const cJSON *ct = cJSON_GetArrayItem(e, col_t), *ck = cJSON_GetArrayItem(e, col_kp);
            t = parse_iso_time(cJSON_IsString(ct) ? ct->valuestring : NULL);
            kp = json_num(ck);
        } else if (cJSON_IsObject(e)) {
            t = parse_iso_time(json_str(e, "time_tag"));
            kp = get_num(e, "kp");
            if (isnan(kp)) kp = get_num(e, "kp_index");
        }
        if (!t || isnan(kp) || kp < 0 || kp > 9.5) continue;
        if (sd->nkpf < KPF_MAX) {
            sd->kpf_t[sd->nkpf] = t;
            sd->kpf[sd->nkpf] = kp;
            sd->nkpf++;
        }
    }
    cJSON_Delete(root);
    return sd->nkpf > 0 ? 0 : -1;
}

/* ---------- NOAA SWPC: GOES röntgen ---------- */

void xray_flux_class(double flux, char *buf, size_t len)
{
    static const char cls[] = "ABCMX";
    if (flux <= 0) { snprintf(buf, len, "?"); return; }
    int i = (int)floor(log10(flux)) + 8;      /* 1e-8 -> A ... 1e-4 -> X */
    if (i < 0) i = 0;
    if (i > 4) i = 4;
    double v = flux / pow(10.0, i - 8);
    snprintf(buf, len, "%c%.1f", cls[i], v);
}

int parse_swpc_xray(const char *json, SolarData *sd)
{
    cJSON *root = parse_array(json, "SWPC xrays-6-hour.json");
    if (!root) return -1;

    time_t best_t = 0;
    const cJSON *e;
    cJSON_ArrayForEach(e, root) {
        const char *energy = json_str(e, "energy");
        if (!energy || strcmp(energy, "0.1-0.8nm") != 0) continue;  /* hosszú csatorna */
        time_t t = parse_iso_time(json_str(e, "time_tag"));
        double flux = get_num(e, "flux");
        if (t > best_t && flux > 0) {
            best_t = t;
            sd->xray_flux = flux;
            sd->xray_time = t;
        }
    }
    cJSON_Delete(root);
    if (!best_t) return -1;
    xray_flux_class(sd->xray_flux, sd->xray_class, sizeof sd->xray_class);
    return 0;
}

/* ---------- NOAA 3 napos előrejelzés (szöveg) ---------- */

static int month_num(const char *m)
{
    static const char *const mn[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                      "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
    for (int i = 0; i < 12; i++) if (!strncmp(m, mn[i], 3)) return i + 1;
    return 0;
}

/* "2026 Dec 02" -> UTC 0 óra; a mutató a dátum után áll */
static time_t ymd_text(const char **pp)
{
    int y, d, n = 0;
    char m[8];
    if (sscanf(*pp, " %d %3s %d%n", &y, m, &d, &n) != 3 || !month_num(m)) return 0;
    *pp += n;
    return (time_t)(days_from_civil(y, month_num(m), d) * 86400L);
}

/* egy sor három egész száma a címke után */
static int three_ints(const char *line, int v[3])
{
    const char *p = line;
    while (*p && *p != ' ' && *p != '\t') p++;      /* a címke */
    return sscanf(p, "%d %d %d", &v[0], &v[1], &v[2]) == 3 ? 0 : -1;
}

int parse_swpc_outlook(const char *txt, SolarData *sd)
{
    if (!txt || !sd) return -1;
    memset(&sd->outlook, 0, sizeof sd->outlook);
    int got_dates = 0, got_flux = 0, got_prob = 0, want_flux = 0;
    const char *p = txt;
    while (*p) {
        const char *e = strchr(p, '\n');
        size_t n = e ? (size_t)(e - p) : strlen(p);
        char ln[256];
        if (n >= sizeof ln) n = sizeof ln - 1;
        memcpy(ln, p, n);
        ln[n] = '\0';
        if (n && ln[n - 1] == '\r') ln[n - 1] = '\0';
        p = e ? e + 1 : p + n;
        if (ln[0] == '#' || !ln[0]) continue;

        int v[3];
        if (!strncmp(ln, ":Issued:", 8)) {
            const char *q = ln + 8;
            time_t t = ymd_text(&q);
            int hhmm = 0;
            if (t && sscanf(q, " %d", &hhmm) == 1) t += (hhmm / 100) * 3600 + (hhmm % 100) * 60;
            sd->outlook.issued = t;
        } else if (!strncmp(ln, ":Prediction_dates:", 18)) {
            const char *q = ln + 18;
            got_dates = 1;
            for (int i = 0; i < 3; i++)
                if (!(sd->outlook.day[i] = ymd_text(&q))) got_dates = 0;
        } else if (!strncmp(ln, ":10cm_flux:", 11)) {
            want_flux = 1;
        } else if (want_flux) {
            want_flux = 0;
            double f[3];
            if (sscanf(ln, "%lf %lf %lf", &f[0], &f[1], &f[2]) == 3) {
                for (int i = 0; i < 3; i++) sd->outlook.f107[i] = f[i];
                got_flux = 1;
            }
        } else if (!strncmp(ln, "A_Planetary", 11) && !three_ints(ln, v)) {
            memcpy(sd->outlook.ap, v, sizeof v);
        } else if (!strncmp(ln, "Mid/Active", 10) && !three_ints(ln, v)) {
            memcpy(sd->outlook.mid_active, v, sizeof v); got_prob = 1;
        } else if (!strncmp(ln, "Mid/Minor_Storm", 15) && !three_ints(ln, v)) {
            memcpy(sd->outlook.mid_minor, v, sizeof v);
        } else if (!strncmp(ln, "Mid/Major-Severe_Storm", 22) && !three_ints(ln, v)) {
            memcpy(sd->outlook.mid_major, v, sizeof v);
        } else if (!strncmp(ln, "High/Active", 11) && !three_ints(ln, v)) {
            memcpy(sd->outlook.hi_active, v, sizeof v);
        } else if (!strncmp(ln, "High/Minor_Storm", 16) && !three_ints(ln, v)) {
            memcpy(sd->outlook.hi_minor, v, sizeof v);
        } else if (!strncmp(ln, "High/Major-Severe_Storm", 23) && !three_ints(ln, v)) {
            memcpy(sd->outlook.hi_major, v, sizeof v);
        } else if (!strncmp(ln, "Class_M", 7) && !three_ints(ln, v)) {
            memcpy(sd->outlook.flare_m, v, sizeof v);
        } else if (!strncmp(ln, "Class_X", 7) && !three_ints(ln, v)) {
            memcpy(sd->outlook.flare_x, v, sizeof v);
        } else if (!strncmp(ln, "Proton", 6) && !three_ints(ln, v)) {
            memcpy(sd->outlook.proton, v, sizeof v);
        }
    }
    if (!got_dates || !got_flux || !got_prob) return -1;
    sd->outlook.valid = 1;
    return 0;
}
