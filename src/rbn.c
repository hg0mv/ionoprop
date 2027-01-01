/*
 * rbn.c - Reverse Beacon Network sorok (lásd rbn.h)
 */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "../third_party/cJSON.h"
#include "geo.h"
#include "pskr.h"
#include "rbn.h"

/* a teljes sor időponttal ("1432Z") végződik; enélkül félbemaradt */
static int complete(const char *line)
{
    size_t n = strlen(line);
    while (n > 0 && isspace((unsigned char)line[n - 1])) n--;
    if (n < 5 || line[n - 1] != 'Z') return 0;
    for (size_t i = n - 5; i < n - 1; i++)
        if (!isdigit((unsigned char)line[i])) return 0;
    return 1;
}

/* "DX de DK9IP-#:    14025.5  HA5XX  CW  18 dB  25 WPM  CQ  1432Z" */
int rbn_parse(const char *line, time_t now, RbnSpot *s)
{
    char spotter[24], dx[24], mode[8], unit[8];
    double khz;
    int snr, speed, n;

    memset(s, 0, sizeof *s);
    if (!line || strncmp(line, "DX de ", 6) != 0 || !complete(line)) return -1;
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

/* üzemmód-toldalék ("/P", "/M", "/5", "/MM", "/AM", "/LH", "/QRP", "/QRPP"),
 * nem hívójel */
static int modifier(const char *p, size_t n)
{
    static const char *const LIST[] = { "MM", "AM", "LH", "QRP", "QRPP" };
    if (n == 1) return 1;
    for (size_t i = 0; i < sizeof LIST / sizeof *LIST; i++)
        if (n == strlen(LIST[i]) && !strncasecmp(p, LIST[i], n)) return 1;
    return 0;
}

/* a hívójel toldalékok nélkül */
static void strip_call(const char *call, char *out, size_t size)
{
    size_t k = 0;
    for (const char *p = call; ; ) {
        size_t n = strcspn(p, "/");
        if (n && !modifier(p, n) && k + n + 2 <= size) {
            if (k) out[k++] = '/';
            memcpy(out + k, p, n);
            k += n;
        }
        if (!p[n]) break;
        p += n + 1;
    }
    out[k] = '\0';
}

/* 1 = a sima hívójel a perjeles egyik része */
static int has_part(const char *call, const char *part)
{
    size_t len = strlen(part);
    for (const char *p = call; ; ) {
        size_t n = strcspn(p, "/");
        if (n == len && !strncasecmp(p, part, n)) return 1;
        if (!p[n]) return 0;
        p += n + 1;
    }
}

/* Nem találgatja, melyik rész a hívójel: ha az egyik oldal sima hívójel, az a
 * másik valamelyik része; ha mindkettő perjeles, teljesen egyezniük kell. */
int rbn_call_match(const char *dx, const char *mine)
{
    if (!dx || !mine) return 0;
    char x[32], y[32];
    strip_call(dx, x, sizeof x);
    strip_call(mine, y, sizeof y);
    if (!x[0] || !y[0]) return 0;
    if (!strchr(x, '/')) return has_part(y, x);
    if (!strchr(y, '/')) return has_part(x, y);
    return !strcasecmp(x, y);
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
