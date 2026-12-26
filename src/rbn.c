/*
 * rbn.c - Reverse Beacon Network sorok (lásd rbn.h)
 */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pskr.h"
#include "rbn.h"

/* "DX de DK9IP-#:    14025.5  HA5XX  CW  18 dB  25 WPM  CQ  1432Z" */
int rbn_parse(const char *line, time_t now, RbnSpot *s)
{
    char spotter[24], dx[24], mode[8], unit[8];
    double khz;
    int snr, speed, n;

    memset(s, 0, sizeof *s);
    if (!line || strncmp(line, "DX de ", 6) != 0) return -1;
    n = sscanf(line + 6, " %23[^: ]: %lf %23s %7s %d dB %d %7s",
               spotter, &khz, dx, mode, &snr, &speed, unit);
    if (n < 5) return -1;

    char *hash = strstr(spotter, "-#");
    if (hash) *hash = '\0';
    s->band = pskr_band(khz / 1000.0);
    if (s->band < 0 || !spotter[0]) return -1;

    s->t = now;
    s->khz = khz;
    s->snr = snr;
    s->speed = n >= 7 ? speed : -1;
    snprintf(s->spotter, sizeof s->spotter, "%.15s", spotter);
    snprintf(s->dx, sizeof s->dx, "%.15s", dx);
    snprintf(s->mode, sizeof s->mode, "%s", mode);
    return 0;
}

/* a hívójel leghosszabb, '/'-rel határolt része */
static const char *base_call(const char *call, size_t *len)
{
    const char *best = call;
    *len = 0;
    for (const char *p = call; ; ) {
        size_t n = strcspn(p, "/");
        if (n > *len) { *len = n; best = p; }
        if (!p[n]) return best;
        p += n + 1;
    }
}

int rbn_call_match(const char *dx, const char *mine)
{
    if (!dx || !mine) return 0;
    size_t a, b;
    const char *x = base_call(dx, &a), *y = base_call(mine, &b);
    if (!a || a != b) return 0;
    for (size_t i = 0; i < a; i++)
        if (toupper((unsigned char)x[i]) != toupper((unsigned char)y[i])) return 0;
    return 1;
}
