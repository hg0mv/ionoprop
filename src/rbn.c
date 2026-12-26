/*
 * rbn.c - Reverse Beacon Network sorok (lásd rbn.h)
 */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../third_party/cJSON.h"
#include "geo.h"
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

/* ---------- vevőlista és tároló ---------- */

int rbn_load_nodes(RbnStore *st, const char *json)
{
    cJSON *r = json ? cJSON_Parse(json) : NULL;
    static RbnNode tmp[RBN_NODES_MAX];
    int n = 0;
    const cJSON *it;
    cJSON_ArrayForEach(it, r) {
        const cJSON *call = cJSON_GetObjectItemCaseSensitive(it, "call");
        const cJSON *grid = cJSON_GetObjectItemCaseSensitive(it, "grid");
        if (n >= RBN_NODES_MAX || !cJSON_IsString(call) || !cJSON_IsString(grid)) continue;
        if (locator_to_latlon(grid->valuestring, &tmp[n].lat, &tmp[n].lon) != 0) continue;
        snprintf(tmp[n].call, sizeof tmp[n].call, "%.15s", call->valuestring);
        n++;
    }
    cJSON_Delete(r);
    if (n > 0) {
        memcpy(st->node, tmp, sizeof *tmp * (size_t)n);
        st->nnodes = n;
    }
    return n;
}

static const RbnNode *find_node(const RbnStore *st, const char *call)
{
    for (int i = 0; i < st->nnodes; i++)
        if (!strcmp(st->node[i].call, call)) return &st->node[i];
    return NULL;
}

const RbnNode *rbn_node(const RbnStore *st, const char *spotter)
{
    const RbnNode *nd = find_node(st, spotter);
    const char *dash = strrchr(spotter, '-');
    if (nd || !dash) return nd;
    char base[16];
    snprintf(base, sizeof base, "%.*s", (int)(dash - spotter), spotter);
    return find_node(st, base);
}

void rbn_add(RbnStore *st, const RbnSpot *s)
{
    int at = -1, oldest = 0;
    for (int i = 0; i < st->n && at < 0; i++) {
        if (st->s[i].band == s->band && !strcmp(st->s[i].spotter, s->spotter)) at = i;
        if (st->s[i].t < st->s[oldest].t) oldest = i;
    }
    if (at < 0) at = st->n < RBN_MAX ? st->n++ : oldest;
    st->s[at] = *s;
}

void rbn_expire(RbnStore *st, time_t now)
{
    int k = 0;
    for (int i = 0; i < st->n; i++)
        if (now - st->s[i].t <= RBN_KEEP) st->s[k++] = st->s[i];
    st->n = k;
}
