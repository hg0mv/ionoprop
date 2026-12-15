/*
 * outlook.c - terjedési és napaktivitási összefoglaló (lásd outlook.h)
 */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

#include "outlook.h"
#include "i18n.h"

#define HIGH_LAT 58.0        /* e fölött a magas szélességi esélyekkel számolunk */

static const char *const HU_MON[12] = { "január", "február", "március", "április", "május", "június",
                                        "július", "augusztus", "szeptember", "október", "november", "december" };
static const char *const HU_MON_CAP[12] = { "Január", "Február", "Március", "Április", "Május", "Június",
                                            "Július", "Augusztus", "Szeptember", "Október", "November", "December" };
static const char *const HU_MON_SHORT[12] = { "jan.", "febr.", "márc.", "ápr.", "máj.", "jún.",
                                              "júl.", "aug.", "szept.", "okt.", "nov.", "dec." };
static const char *const EN_MON[12] = { "January", "February", "March", "April", "May", "June",
                                        "July", "August", "September", "October", "November", "December" };
static const char *const EN_MON_SHORT[12] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                              "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
/* a nap ragja: 1-jén, 2-án, 4-én ... (index: a nap) */
static const char *const HU_ON[32] = { "", "jén", "án", "án", "én", "én", "án", "én", "án", "én", "én",
                                       "én", "én", "án", "én", "én", "án", "én", "án", "én", "án",
                                       "én", "én", "án", "én", "én", "án", "én", "án", "én", "án", "én" };

/* UTC nap -> év, hónap (1..12), nap */
static void ymd(time_t t, int *y, int *m, int *d)
{
    long days = (long)(t / 86400);
    if (t < 0 && t % 86400) days--;
    days += 719468;
    long era = (days >= 0 ? days : days - 146096) / 146097;
    long doe = days - era * 146097;
    long yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    long doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    long mp = (5 * doy + 2) / 153;
    *d = (int)(doy - (153 * mp + 2) / 5 + 1);
    *m = (int)(mp < 10 ? mp + 3 : mp - 9);
    *y = (int)(yoe + era * 400 + (*m <= 2));
}

static int use_high(double qlat) { return fabs(qlat) >= HIGH_LAT; }

/* az első még nem elmúlt nap indexe (3: nincs ilyen) */
static int first_day(const SolarData *sd, time_t now)
{
    if (!sd->outlook.valid) return 3;
    for (int i = 0; i < 3; i++)
        if (sd->outlook.day[i] + 86400 > now) return i;
    return 3;
}

int outlook_usable(const SolarData *sd, time_t now) { return first_day(sd, now) < 3; }

static int storm_of(const SolarData *sd, int i, double qlat)
{
    return use_high(qlat) ? sd->outlook.hi_minor[i] + sd->outlook.hi_major[i]
                          : sd->outlook.mid_minor[i] + sd->outlook.mid_major[i];
}
static int minor_of(const SolarData *sd, int i, double qlat)
{
    return use_high(qlat) ? sd->outlook.hi_minor[i] : sd->outlook.mid_minor[i];
}
static int major_of(const SolarData *sd, int i, double qlat)
{
    return use_high(qlat) ? sd->outlook.hi_major[i] : sd->outlook.mid_major[i];
}
static int active_of(const SolarData *sd, int i, double qlat)
{
    return use_high(qlat) ? sd->outlook.hi_active[i] : sd->outlook.mid_active[i];
}

int outlook_storm_max(const SolarData *sd, time_t now, double qlat, time_t *day)
{
    int best = -1, bi = -1;
    for (int i = first_day(sd, now); i < 3; i++) {
        int s = storm_of(sd, i, qlat);
        if (s > best) { best = s; bi = i; }
    }
    if (day) *day = bi >= 0 ? sd->outlook.day[bi] : 0;
    return best < 0 ? 0 : best;
}

int outlook_storm_soon(const SolarData *sd, time_t now, double qlat, time_t *day)
{
    time_t today = now - now % 86400;
    int best = 0;
    if (day) *day = 0;
    for (int i = first_day(sd, now); i < 3; i++) {
        if (sd->outlook.day[i] > today + 86400) continue;
        int s = storm_of(sd, i, qlat);
        if (s > best) { best = s; if (day) *day = sd->outlook.day[i]; }
    }
    return best;
}

/* rövid dátum: "dec. 4." / "Dec 4" */
static void short_date(time_t t, char *b, size_t n)
{
    int y, m, d;
    ymd(t, &y, &m, &d);
    if (g_lang == LANG_EN) snprintf(b, n, "%s %d", EN_MON_SHORT[m - 1], d);
    else snprintf(b, n, "%s %d.", HU_MON_SHORT[m - 1], d);
}

void outlook_short(const SolarData *sd, time_t now, double qlat, char *buf, size_t len)
{
    int f = first_day(sd, now);
    if (f >= 3) { snprintf(buf, len, "%s", TR("3 nap: nincs friss előrejelzés", "3 days: no fresh forecast")); return; }
    double fx = 0;
    int mx = 0;
    for (int i = f; i < 3; i++) {
        fx += sd->outlook.f107[i];
        if (sd->outlook.flare_m[i] > mx) mx = sd->outlook.flare_m[i];
    }
    fx /= 3 - f;
    time_t sday;
    int st = outlook_storm_max(sd, now, qlat, &sday);
    char storm[48];
    if (st >= 15) {
        char dd[16];
        short_date(sday, dd, sizeof dd);
        snprintf(storm, sizeof storm, TR("vihar %d%% (%s)", "storm %d%% (%s)"), st, dd);
    } else {
        snprintf(storm, sizeof storm, TR("vihar %d%%", "storm %d%%"), st);
    }
    snprintf(buf, len, TR("3 nap: SFI %.0f · %s · M-fler %d%%", "3 days: SFI %.0f · %s · M flare %d%%"), fx, storm, mx);
}

/* ---------- szöveg ---------- */

typedef struct { char *p; size_t left; } Out;

#if defined(__GNUC__)
static void put(Out *o, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
#endif
static void put(Out *o, const char *fmt, ...)
{
    if (o->left <= 1) return;
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(o->p, o->left, fmt, ap);
    va_end(ap);
    if (n < 0) return;
    if ((size_t)n >= o->left) n = (int)o->left - 1;
    o->p += n;
    o->left -= (size_t)n;
}

/* napok felsorolása: "December 4-én és 5-én" / "On December 4 and 5" */
static void day_list(Out *o, const time_t *days, int n, int cap)
{
    int pm = 0;
    for (int k = 0; k < n; k++) {
        int y, m, d;
        ymd(days[k], &y, &m, &d);
        if (k) put(o, "%s", k == n - 1 ? TR(" és ", " and ") : ", ");
        if (g_lang == LANG_EN) {
            if (k == 0) put(o, "%s", cap ? "On " : "on ");
            if (m != pm) put(o, "%s %d", EN_MON[m - 1], d);
            else put(o, "%d", d);
        } else {
            if (m != pm) put(o, "%s %d-%s", (k == 0 && cap) ? HU_MON_CAP[m - 1] : HU_MON[m - 1], d, HU_ON[d]);
            else put(o, "%d-%s", d, HU_ON[d]);
        }
        pm = m;
    }
}

/* százalékok: "30%, illetve 25%" / "30% and 25% respectively" */
static void pct_list(Out *o, const int *v, int n)
{
    for (int k = 0; k < n; k++) {
        if (k) put(o, "%s", k == n - 1 ? TR(", illetve ", " and ") : ", ");
        put(o, "%d%%", v[k]);
    }
    if (n > 1 && g_lang == LANG_EN) put(o, " respectively");
}

void outlook_text(const SolarData *sd, time_t now, double qlat, char *buf, size_t len)
{
    Out o = { buf, len };
    buf[0] = '\0';
    int f = first_day(sd, now);
    if (f >= 3) {
        put(&o, "%s", TR("Nincs friss NOAA-előrejelzés (a program naponta többször próbálja letölteni).",
                         "No fresh NOAA forecast (the program tries to download it several times a day)."));
        return;
    }
    const int en = g_lang == LANG_EN;
    int y, m, d;

    /* 1. napfluxus */
    ymd(sd->outlook.issued ? sd->outlook.issued : sd->outlook.day[0] - 3600, &y, &m, &d);
    double lo = 1e9, hi = 0, sum = 0;
    for (int i = f; i < 3; i++) {
        double x = sd->outlook.f107[i];
        if (x < lo) lo = x;
        if (x > hi) hi = x;
        sum += x;
    }
    double mean = sum / (3 - f);
    char fc[48];
    if (hi - lo < 6) snprintf(fc, sizeof fc, TR("%.0f körül", "around %.0f"), mean);
    else snprintf(fc, sizeof fc, TR("%.0f és %.0f között", "between %.0f and %.0f"), lo, hi);
    if (en) put(&o, "According to the NOAA forecast of %s %d, ", EN_MON[m - 1], d);
    else put(&o, "A NOAA %s %d-%s előrejelzése szerint ", HU_MON[m - 1], d, d == 1 ? "jei" : "i");
    if (sd->sfi > 0)
        put(&o, TR("a 10,7 cm-es napfluxus most %.0f, a következő napokra %s várható. ",
                   "the 10.7 cm solar flux is now %.0f and is expected %s over the next days. "), sd->sfi, fc);
    else
        put(&o, TR("a 10,7 cm-es napfluxus a következő napokra %s várható. ",
                   "the 10.7 cm solar flux is expected %s over the next days. "), fc);
    if (sd->sfi_90day > 0) {
        double r = mean / sd->sfi_90day;
        if (r > 1.05)
            put(&o, TR("Ez a 90 napos átlag (%.0f) fölött van, a felső sávok (15–10 m) jobban nyílhatnak. ",
                       "This is above the 90-day mean (%.0f), so the upper bands (15–10 m) may open better. "), sd->sfi_90day);
        else if (r < 0.95)
            put(&o, TR("Ez a 90 napos átlag (%.0f) alatt van, a felső sávok gyengébbek lehetnek. ",
                       "This is below the 90-day mean (%.0f), so the upper bands may be weaker. "), sd->sfi_90day);
        else
            put(&o, TR("Ez nagyjából a 90 napos átlag (%.0f). ", "This is close to the 90-day mean (%.0f). "), sd->sfi_90day);
    }

    /* 2. geomágneses állapot */
    time_t sdays[3];
    int sminor[3], ns = 0, maxmajor = 0, nact = 0, maxact = 0;
    time_t adays[3];
    for (int i = f; i < 3; i++) {
        int st = storm_of(sd, i, qlat);
        if (st >= 15 || major_of(sd, i, qlat) >= 5) {
            sdays[ns] = sd->outlook.day[i];
            sminor[ns] = minor_of(sd, i, qlat);
            ns++;
            if (major_of(sd, i, qlat) > maxmajor) maxmajor = major_of(sd, i, qlat);
        } else if (active_of(sd, i, qlat) >= 25) {
            adays[nact++] = sd->outlook.day[i];
            if (active_of(sd, i, qlat) > maxact) maxact = active_of(sd, i, qlat);
        }
    }
    const char *where = use_high(qlat) ? TR("magas szélességeken", "at high latitudes")
                                       : TR("közepes szélességeken", "at middle latitudes");
    if (ns) {
        day_list(&o, sdays, ns, 1);
        put(&o, "%s", maxmajor >= 20 ? TR(" viharos, akár erős geomágneses vihar is jöhet: ",
                                          " a geomagnetic storm may come, possibly a strong one: ")
                                     : TR(" nyugtalan, akár kisebb viharos geomágneses állapot jöhet: ",
                                          " the geomagnetic field may be unsettled, possibly with a minor storm: "));
        if (en) {
            put(&o, "the chance of a minor storm %s is ", where);
            pct_list(&o, sminor, ns);
            if (maxmajor >= 5) put(&o, ", and up to %d%% for a stronger one", maxmajor);
        } else {
            put(&o, "%s ", where);
            pct_list(&o, sminor, ns);
            put(&o, " az esélye a kisebb viharnak");
            if (maxmajor >= 5) put(&o, ", és legfeljebb %d%% az erősebbnek", maxmajor);
        }
        put(&o, "%s", TR(". Ilyenkor a felső sávok és a sarkvidéken át menő utak gyengülhetnek, az alsó sávokon nagyobb lehet a zaj. ",
                         ". Then the upper bands and paths over the polar regions may weaken, and the low bands may be noisier. "));
    } else if (nact) {
        day_list(&o, adays, nact, 1);
        put(&o, TR(" enyhén nyugtalan lehet a geomágneses tér (%d%% esély), komoly vihar nem várható. ",
                   " the geomagnetic field may be slightly unsettled (%d%% chance), no real storm is expected. "), maxact);
    } else {
        put(&o, "%s", TR("A geomágneses tér várhatóan nyugodt marad, ez jót tesz a terjedésnek. ",
                         "The geomagnetic field is expected to stay quiet, which is good for propagation. "));
    }

    /* 3. flerek */
    int mx = 0, xx = 0, px = 0;
    for (int i = f; i < 3; i++) {
        if (sd->outlook.flare_m[i] > mx) mx = sd->outlook.flare_m[i];
        if (sd->outlook.flare_x[i] > xx) xx = sd->outlook.flare_x[i];
        if (sd->outlook.proton[i] > px) px = sd->outlook.proton[i];
    }
    if (mx >= 10) {
        if (mx >= 40) put(&o, TR("M-osztályú flerre jelentős (%d%%) esély van", "There is a high (%d%%) chance of an M-class flare"), mx);
        else put(&o, TR("M-osztályú flerre is van némi (%d%%) esély", "There is some (%d%%) chance of an M-class flare"), mx);
        if (xx >= 5) put(&o, TR(", X-osztályúra %d%%", ", %d%% for X-class"), xx);
        put(&o, "%s", TR(". Egy ilyen fler a nappali oldalon percekre-órákra elnémíthatja az alsó sávokat. ",
                         ". Such a flare can silence the low bands on the day side for minutes to hours. "));
    } else {
        put(&o, TR("Erős (M-osztályú) fler nem valószínű (%d%%). ", "A strong (M-class) flare is unlikely (%d%%). "), mx);
    }
    if (px >= 10)
        put(&o, TR("Protonesemény esélye: %d%% (a sarki utakon erős elnyelés jöhet). ",
                   "Chance of a proton event: %d%% (strong absorption on polar paths). "), px);

    /* a végéről a szóköz */
    size_t n = strlen(buf);
    while (n && buf[n - 1] == ' ') buf[--n] = '\0';
}
