/*
 * rbn.h - Reverse Beacon Network: a „Ki hall engem?” nézet adatai
 *
 * A telnet-kapcsolat a felület dolga; ide csak a beérkezett sorok jönnek.
 * https://www.reversebeacon.net/
 */
#ifndef IONOPROP_RBN_H
#define IONOPROP_RBN_H

#include <time.h>

typedef struct {
    time_t t;
    int    band;                 /* sorszám a BANDS[] tömbben */
    double khz;
    int    snr, speed;           /* speed: WPM vagy BPS, -1 ha nincs */
    char   spotter[16], dx[16], mode[8];
} RbnSpot;

/* Egy sor feldolgozása. 0 = HF spot; -1 = más sor. A vevő "-#" végződése
 * lekerül, t = now (a megérkezés ideje). */
int rbn_parse(const char *line, time_t now, RbnSpot *s);
/* 1 = ugyanaz az állomás (a "/P", "HA/" és hasonló toldalékok nem számítanak) */
int rbn_call_match(const char *dx, const char *mine);

#define RBN_KEEP      (30 * 60)   /* eddig látszik egy vétel */
#define RBN_MAX       512
#define RBN_NODES_MAX 1024

typedef struct { char call[16]; double lat, lon; } RbnNode;
/* nullázva üres; vevőnként és sávonként a legfrissebb vétel */
typedef struct {
    RbnSpot s[RBN_MAX];
    int     n;
    RbnNode node[RBN_NODES_MAX];
    int     nnodes;
} RbnStore;

/* A vevőlista (detail_json.php). Visszatérés: felvett vevők száma; 0 esetén
 * a régi lista marad. */
int  rbn_load_nodes(RbnStore *st, const char *json);
const RbnNode *rbn_node(const RbnStore *st, const char *spotter);  /* NULL = ismeretlen */
void rbn_add(RbnStore *st, const RbnSpot *s);
void rbn_expire(RbnStore *st, time_t now);

#endif
