/*
 * outlook.h - terjedési és napaktivitási összefoglaló a NOAA 3 napos
 * előrejelzéséből (napfluxus, geomágneses viharok, flerek esélye)
 *
 * A program a számokból maga írja meg a szöveget, magyarul vagy angolul,
 * és hozzáteszi, mit jelent ez a rádiózásra. Csak a még hátralévő napokat
 * veszi figyelembe (a NOAA előző este adja ki, az első nap gyakran már ma van).
 */
#ifndef IONOPROP_OUTLOOK_H
#define IONOPROP_OUTLOOK_H

#include <stddef.h>
#include <time.h>
#include "data.h"

/* Van-e még érvényes (nem elmúlt) nap az előrejelzésben */
int outlook_usable(const SolarData *sd, time_t now);

/* Egysoros összefoglaló, pl. "3 nap: SFI 115 · vihar 35% (dec. 4.) · M 15%" */
void outlook_short(const SolarData *sd, time_t now, double qlat, char *buf, size_t len);

/* A hátralévő napok legnagyobb viharesélye (kisebb + erős vihar, %), és melyik
 * napon (UTC 0 óra; 0, ha nincs adat). A QTH szélessége dönti el, hogy a
 * közepes vagy a magas szélességi esélyt nézzük. */
int outlook_storm_max(const SolarData *sd, time_t now, double qlat, time_t *day);
/* Ugyanez, de csak a mai és a holnapi napra (UTC) */
int outlook_storm_soon(const SolarData *sd, time_t now, double qlat, time_t *day);

/* Teljes, olvasható összefoglaló (néhány mondat) */
void outlook_text(const SolarData *sd, time_t now, double qlat, char *buf, size_t len);

#endif
