/*
 * ncdxf.h - NCDXF/IARU nemzetközi jeladók: menetrend és állapotlista
 *
 * 18 jeladó öt sávon, 10 másodperces időrésekben, 3 perces ciklusban (UTC).
 * Egy adó 10 másodpercenként lép a következő, magasabb sávra.
 * https://www.ncdxf.org/beacon/
 */
#ifndef IONOPROP_NCDXF_H
#define IONOPROP_NCDXF_H

#include <time.h>
#include "predict.h"

#define NCDXF_BEACONS 18
#define NCDXF_BANDS   5

typedef struct { const char *call, *place_hu, *place_en, *grid; } Beacon;

extern const Beacon NCDXF[NCDXF_BEACONS];
extern const int NCDXF_KHZ[NCDXF_BANDS];
extern const int NCDXF_BAND[NCDXF_BANDS];          /* sorszám a BANDS[] tömbben */

enum { BCN_OFF = -1, BCN_UNKNOWN = 0, BCN_ON = 1 };

/* A t időpontban a band. sávon adó jeladó indexe (0..17) */
int ncdxf_on_air(time_t t, int band);
/* Hány másodperc van hátra a mostani időrésből (1..10) */
int ncdxf_seconds_left(time_t t);
/* IBPStatus.csv ("HÍVÓJEL,OK|OFF,megjegyzés") feldolgozása.
 * Visszatérés: felismert jeladók száma, 0 = semmi. */
int ncdxf_parse_status(const char *csv, signed char st[NCDXF_BEACONS]);

/* Egy sáv sora a jeladó-ablakban */
typedef struct {
    int    beacon, next;      /* most szól, utána jön */
    int    status;            /* BCN_* */
    int    grade;             /* 0..3, mint a táblázatban */
    double dist_km, bearing;
} NcdxfRow;

/* Az öt sor a now időpontra. A hallhatóság CW-re, a jeladó 100 W-jára és a
 * saját antennára vonatkozik. st lehet NULL = minden állapot ismeretlen.
 * A modell kiértékelési ideje a végén visszaáll. */
void ncdxf_eval(IonoModel *m, const PropData *d, double qlat, double qlon, time_t now,
                const signed char *st, NcdxfRow row[NCDXF_BANDS]);

/* Az esély szövege: "+++", "zárva", "nem ad"; ismeretlen állapotnál "?"-lel */
const char *ncdxf_chance(int status, int grade);
/* Megjegyzés az ablak aljára: honnan van az állapot, vagy hogy nincs lista */
const char *ncdxf_status_note(const signed char st[NCDXF_BEACONS]);
/* A menetrend a now időpontra, JSON-ban, az app-mag nélkül (bármelyik szálról
 * hívható). A hívó szabadítja fel free()-vel. */
char *ncdxf_schedule_json(time_t now);
/* Ha az oszlopok együtt szélesebbek avail-nál, arányosan összenyomja őket */
void ncdxf_fit_columns(const int *base, int n, int avail, int *out);

#endif
