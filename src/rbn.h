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

#endif
