/*
 * mapview.h - világtérkép: MUF/foF2 színtérkép, sávonkénti lefedettség,
 *             éjszakai árnyék, ionoszondák, útvonal
 */
#ifndef IONOPROP_MAPVIEW_H
#define IONOPROP_MAPVIEW_H

#include <time.h>
#include <stdint.h>
#include "canvas.h"
#include "data.h"
#include "model.h"
#include "predict.h"

#define MAP_LAT_TOP   80.0
#define MAP_LAT_BOT  -60.0
#define GRID_STEP     3.0
#define GRID_NX     120          /* 360 / 3 */
#define GRID_NY      47          /* (80 + 60) / 3, felfelé kerekítve */
/* a sávtérkép (lefedettség) sűrűbb rácson: 2 fok */
#define COV_STEP      2.0
#define COV_NX      180          /* 360 / 2 */
#define COV_NY       70          /* (80 + 60) / 2 */
#define COV_QSCALE   60.0        /* a minőség (0..4) bájtban: 0..240 */

/* Térkép módok: MAP_MUF, MAP_FOF2, vagy 0..NBANDS-1 = adott sáv lefedettsége */
enum { MAP_MUF = -2, MAP_FOF2 = -1 };

typedef struct {
    int    x, y, w, h;                     /* helye a vásznon */
    int    mode;
    int    no_legend;                      /* 1 = a jelmagyarázatot a hívó rajzolja */
    float  muf[GRID_NY][GRID_NX];          /* MUF(3000), MHz */
    float  fof2[GRID_NY][GRID_NX];
    float  cosx[GRID_NY][GRID_NX];         /* napzenit koszinusza */
    uint8_t qual[COV_NY][COV_NX][NBANDS];    /* QTH -> pont: minőség 0..4, x COV_QSCALE */
    time_t layer_t, cover_t;               /* mikorra számoltuk */
    int    cover_valid;
    /* nézet: nagyítás (1 = a teljes térkép) és a középpont; 0 = alap */
    double zoom, vlat, vlon;
} MapView;

#define MAP_ZOOM_MAX  8.0

/* Nagyítás a képernyő (sx, sy) pontja körül (f > 1: be, f < 1: ki) */
void map_zoom_at(MapView *mv, int sx, int sy, double f);
/* Mozgatás képernyőpontokkal (húzás) */
void map_pan(MapView *mv, double dx, double dy);
/* Vissza a teljes térképre */
void map_reset_view(MapView *mv);
double map_zoom(const MapView *mv);

/* Rácsértékek számítása a modell aktuális idejére (m->t).
 * with_coverage: a sávonkénti lefedettséget is (lassabb, 12 600 útvonal). */
void map_compute(MapView *mv, const IonoModel *m, const PropData *d,
                 double qlat, double qlon, int with_coverage);

/* Térkép kirajzolása. sel: kijelölt cél (NULL = nincs) */
void map_draw(Canvas *c, const MapView *mv, const PropData *d, const IonoModel *m,
              double qlat, double qlon, const Target *sel);

/* Átváltás képernyő és földrajzi koordináták között */
void map_to_screen(const MapView *mv, double lat, double lon, double *x, double *y);
int  screen_to_map(const MapView *mv, int x, int y, double *lat, double *lon);

/* Színskálák */
Color muf_color(double mhz);
Color grade_color(int g);
/* Többszínű lefedettség-skála a folytonos minőséghez (0..4) */
Color quality_color(double q);

#endif
