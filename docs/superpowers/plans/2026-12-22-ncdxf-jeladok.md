# NCDXF jeladók (IonoProp 1.1) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Ablak az asztali és az Android-programban: melyik NCDXF jeladó szól most az öt sávon, és mekkora eséllyel hallható.

**Architecture:** Az új `src/ncdxf.c` tartalmazza a menetrendet, az állapotlista feldolgozását és a sorok kiszámítását a meglévő útvonal-modellel. Az asztali felület a 3 napos összefoglaló mintájára rajzolja; Android az `appcore` egy külön JSON-hívásán át kéri le.

**Tech Stack:** C11, X11/Win32, Kotlin + JNI, cJSON.

**Spec:** `docs/superpowers/specs/2026-12-22-ncdxf-jeladok-design.md`

## Global Constraints

- Frekvenciák: 14100, 18110, 21150, 24930, 28200 kHz; 10 s-os időrés, 180 s-os ciklus, UTC.
- Hallhatóság: CW, 100 W, a felhasználó antennájával (`g_ant`); `g_mode` és `g_power_w` nem számít.
- Mindig a valódi időre, az időcsúszkától függetlenül.
- Állapotlista: `https://www.ncdxf.org/beacon/IBPStatus.csv`, naponta legfeljebb egyszer (86400 s), kézi frissítés (`R`, ⟳) sem tölti le újra.
- Magyar és angol szöveg (`TR`, `L.t`). Nem sugárzó: „nem ad” / "off air".
- Nincs: dekódolás, parancssori felület, jeladó-riasztás.
- Verzió `1.1`, Android `versionCode = 15`.
- A kód a meglévő stílust követi; új függőség nincs. Push és GitHub-kiadás nem része a tervnek.

## Review Focus

- Hibás állapotfájl (HTML hibaoldal, üres, CRLF, ismeretlen hívójel): minden érintett adó „ismeretlen”, nincs összeomlás (Task 1 teszt).
- Első indítás internet nélkül: az ablak a menetrendet mutatja, állapot ismeretlen (Task 1 teszt: `NULL` állapot).
- QTH a jeladó közvetlen közelében (pl. OH2B mellől): véges értékelés 0..3, nincs NaN (Task 2 teszt).
- Előretolt időcsúszka mellett az ablak a mostani időt mutatja, és a modell ideje utána változatlan (Task 2 teszt).
- Nyitva hagyott ablak: a számláló magától frissül, háttérbe tett Android-appnál az időzítő leáll (Task 3 és 4 kézi ellenőrzés).

---

### Task 1: Menetrend és állapotlista

**Files:** Create `src/ncdxf.h`, `src/ncdxf.c`, `test/test_ncdxf.c`; Modify `Makefile` (CORE, WIN_CORE, `test` cél, `clean`, `.gitignore`).

**Interfaces — Produces:**
```c
#define NCDXF_BEACONS 18
#define NCDXF_BANDS 5
typedef struct { const char *call, *place_hu, *place_en, *grid; } Beacon;
extern const Beacon NCDXF[NCDXF_BEACONS];
extern const int NCDXF_KHZ[NCDXF_BANDS];
extern const int NCDXF_BAND[NCDXF_BANDS];          /* {B20,B17,B15,B12,B10} */
enum { BCN_OFF = -1, BCN_UNKNOWN = 0, BCN_ON = 1 };
int ncdxf_on_air(time_t t, int band);              /* jeladó indexe 0..17 */
int ncdxf_seconds_left(time_t t);                  /* 1..10 */
int ncdxf_parse_status(const char *csv, signed char st[NCDXF_BEACONS]); /* felismert sorok száma, 0 = semmi */
```

Sorrend (hívójel, lokátor): 4U1UN FN30as, VE8AT CP38gh, W6WX CM97bd, KH6RS BL10ts, ZL6B RE78tw, VK6RBP OF87av, JA2IGY PM84jk, RR9O NO14kx, VR2B OL72bg, 4S7B MJ96wv, ZS6DN KG33xi, 5Z4B KI88kv, 4X6TU KM72jb, OH2B KP20eh, CS3B IM12jt, LU4AA GF05tj, OA4B FH17mw, YV5B FK60nd.
Helynevek: New York, Kanada (Inuvik), Kalifornia, Hawaii, Új-Zéland, Ausztrália, Japán, Oroszország (Novoszibirszk), Hongkong, Srí Lanka, Dél-Afrika, Kenya, Izrael, Finnország, Madeira, Argentína, Peru, Venezuela.

- [ ] **Step 1:** Ellenőrizd a ciklus kezdőpontját a https://www.ncdxf.org/beacon/ menetrend-táblázatában vagy szkriptjében (4U1UN, 14,100, 00:00:00 UTC). Ha eltér, a lenti teszt és a terv módosul.
- [ ] **Step 2:** Írd meg a `test/test_ncdxf.c`-t (`CHECK` makró, mint a `test_es.c`-ben):
```c
CHECK(ncdxf_on_air(0,0)==0 && ncdxf_on_air(0,1)==17 && ncdxf_on_air(0,4)==14);
CHECK(ncdxf_on_air(10,0)==1 && ncdxf_on_air(10,1)==0);
CHECK(ncdxf_on_air(180,0)==0 && ncdxf_on_air(179,0)==17);
CHECK(ncdxf_seconds_left(0)==10 && ncdxf_seconds_left(3)==7 && ncdxf_seconds_left(10)==10);
for (int i=0;i<NCDXF_BEACONS;i++){ double la,lo; CHECK(locator_to_latlon(NCDXF[i].grid,&la,&lo)==0); }
signed char st[NCDXF_BEACONS];
CHECK(ncdxf_parse_status("2026-12-16T03:38:25+00:00\r\n4U1UN,OFF,4\r\nW6WX,OK,\r\nXX0X,OFF,1\r\n",st)==2);
CHECK(st[0]==BCN_OFF && st[2]==BCN_ON && st[1]==BCN_UNKNOWN);
CHECK(ncdxf_parse_status("<html>503</html>",st)==0 && st[0]==BCN_UNKNOWN);
CHECK(ncdxf_parse_status(NULL,st)==0);
```
- [ ] **Step 3:** `make test` — Expected: fordítási hiba (`ncdxf.h` hiányzik).
- [ ] **Step 4:** Valósítsd meg. Sáv `k` adója: `((t % 180)/10 - k + 18) % 18`. A feldolgozó előbb mindent `BCN_UNKNOWN`-ra állít.
- [ ] **Step 5:** `make test` — Expected: minden csomag „rendben”.
- [ ] **Step 6:** Commit: `1.1: NCDXF menetrend és állapotlista`.

### Task 2: Sorok kiszámítása

**Files:** Modify `src/ncdxf.h`, `src/ncdxf.c`, `test/test_ncdxf.c`, `Makefile`.

**Interfaces — Consumes:** Task 1; `predict_path`, `predict_at_freq`, `predict_grade_st`, `station_db_for`, `model_set_time`, `distance_km`, `bearing_deg`.
**Produces:**
```c
typedef struct { int beacon, next, status, grade; double dist_km, bearing; } NcdxfRow;
/* st lehet NULL = minden ismeretlen; m ideje a végén visszaáll */
void ncdxf_eval(IonoModel *m, const PropData *d, double qlat, double qlon, time_t now,
                const signed char *st, NcdxfRow row[NCDXF_BANDS]);
```

- [ ] **Step 1:** Teszt (üres `PropData`, `model_init` a `test_predict.c` mintájára, QTH `KN07sp`):
  - `row[k].beacon == ncdxf_on_air(now,k)`, `next == ncdxf_on_air(now+10,k)`, `grade` 0..3, `st==NULL` → `status==BCN_UNKNOWN`;
  - a modell `t` mezője a hívás előtt és után azonos, akkor is, ha előtte `now+5*3600`-ra volt állítva;
  - `g_mode=MODE_SSB, g_power_w=5` és `MODE_FT8, 1000` mellett azonos `grade`-ek;
  - QTH = OH2B lokátora, `now` amikor OH2B a 20 m-en szól: `dist_km < 10`, `isfinite(bearing)`, `grade` 0..3.
- [ ] **Step 2:** `make test` — Expected: hiba, `ncdxf_eval` nincs.
- [ ] **Step 3:** Valósítsd meg: `predict_path` a jeladóra, `predict_at_freq(.., NCDXF_KHZ[k]/1000.0, &ratio, &A)`, majd `predict_grade_st(ratio, A, r.polar_pen, flare, MODE_CW, station_db_for(100, g_ant))`, ahol `flare = r.haf_eff > 0 && f < r.haf_eff`.
- [ ] **Step 4:** `make test` — Expected: rendben. Commit: `1.1: jeladók hallhatósága`.

### Task 3: Asztali felület

**Files:** Modify `src/fetch.h` (`URL_NCDXF_STATUS`, `CACHE_NCDXF_SEC 86400`), `src/loader.c`, `src/data.h` (`signed char beacon_st[18]` a `PropData`-ban), `src/gui.c`, `src/rig.h`, `src/rig.c`, `src/i18n.c` (súgó), `test/test_ncdxf.c`.

**Interfaces — Produces:** `int rig_tune_freq(Rig *r, long hz, int mode, char *err, size_t errlen);` — a `rig_tune_band` az üzemmód-parancsot innen veszi.

- [ ] **Step 1:** `load_all`: az állapotlista `force=0`-val töltődik, `ncdxf_parse_status` → `d->beacon_st`; hibája nem számít a visszatérési értékbe.
- [ ] **Step 2:** `rig_tune_freq` kiemelése; teszt: `rig_tune_freq(NULL, 14100000, MODE_CW, err, sizeof err) == -1`. A `test_ncdxf` célhoz `rig.c` is kell.
- [ ] **Step 3:** `draw_beacons` a `draw_outlook` mintájára; `b`/`B` nyitja-zárja, Esc és kattintás mellé zárja, a `?` és `e` ablakkal kizárja egymást. Belépési pont egérrel: „Jeladók” felirat a „3 nap” sor alatt. Oszlopok: MHz, hívójel, hely, hátra (s), irány, távolság (`dist_out`/`dist_unit`), esély (`+++`/`++`/`+`/`zárva`), következő; alul az UTC idő (`óó:pp:mm`). Nem sugárzó sor szürke, „nem ad”.
- [ ] **Step 4:** Nyitott ablaknál másodpercenként újrarajzolás (a főciklus időzítését követve).
- [ ] **Step 5:** Sorra kattintás: az ablak bezárul, a jeladó kijelölt célpont lesz a hívójelével (`set_custom_target` útján), a térkép az útvonalat mutatja. Jobb kattintás: `rig_tune_freq(.., NCDXF_KHZ[k]*1000L, MODE_CW, ..)`, az ablak nyitva marad.
- [ ] **Step 6:** `make && make test && make windows` — Expected: figyelmeztetés nélkül. Kézi próba: `./ionoprop-gui`, `B`; a számláló jár, sorváltás 10 s-onként, időcsúszka előretolva is a mostani adók látszanak; `N` után angol. Képernyőkép a felhasználónak.
- [ ] **Step 7:** Commit: `1.1: jeladó-ablak az asztali programban`.

### Task 4: Android

**Files:** Modify `src/appcore.h`, `src/appcore.c`, `src/jni_bridge.c`, `android/app/src/main/cpp/CMakeLists.txt`, `Native.kt`, `Engine.kt`, `Fetcher.kt`, `MainActivity.kt`, `test/test_ncdxf.c`, `Makefile`; Create `android/.../BeaconDialog.kt`.

**Interfaces — Produces:**
```c
int   ac_load_beacon_status(AppCore *a, const char *csv);  /* 1 = volt felismert sor */
char *ac_beacons_json(AppCore *a, time_t now);             /* free() a hívóé */
int   ac_select_beacon(AppCore *a, int beacon);            /* kijelölt cél indexe, vagy -1 */
```
JSON: `{"utc":"14:49:07","left":3,"rows":[{"khz":14100,"beacon":0,"call":"4U1UN","place":"New York","next":"VE8AT","status":-1,"grade":0,"dist":7000,"unit":"km","bearing":300}]}`
Kotlin: `Engine.beaconsJson(): String`, `Engine.selectBeacon(i: Int): Int`, `Fetcher.URL_BEACONS`, `CACHE_BEACONS = 86400L`.

- [ ] **Step 1:** Teszt: `ac_new` ideiglenes könyvtárral, `ac_beacons_json(a, 0)` 5 sort ad, `rows[0].call=="4U1UN"`; `ac_select_beacon(a, 99) == -1`, `ac_select_beacon(a, 0) >= 0`. A teszt célhoz `appcore.c` és függőségei kellenek. Fusson, bukjon, majd valósítsd meg.
- [ ] **Step 2:** JNI + Kotlin: az állapotlista `force=false`-szal, hibája nem „adathiba” (mint az előrejelzésé).
- [ ] **Step 3:** `BeaconDialog`: gomb („Jeladók” / "Beacons") a Napaktivitás panel alatt; a dialógus másodpercenként frissül, `onDismiss` és `onStop` leállítja; sorra koppintás → `selectBeacon`, a térkép frissül.
- [ ] **Step 4:** `make test`, majd az `android/` mappában `JAVA_HOME=~/.jdks/jbr-21.0.11 ANDROID_HOME=~/Android/Sdk ./gradlew assembleRelease` — Expected: BUILD SUCCESSFUL. Ha a telefon csatlakoztatva van: `adb install -r`, ablak megnyitása, képernyőkép, háttérbe tétel után `logcat` hibamentes.
- [ ] **Step 5:** Commit: `1.1: jeladó-ablak Androidon`.

### Task 5: Verzió és leírások

**Files:** `src/appcore.c`, `src/gui.c`, `src/main.c`, `src/fetch.c`, `Fetcher.kt` (User-Agent), `Makefile` (VERSION), `win/ionoprop.rc`, `win/ionoprop.manifest`, `android/app/build.gradle.kts`, `README.md`, `README.hu.md`, `win/OLVASSEL.txt`, `win/README.txt`, `android/README-android.md`.

- [ ] **Step 1:** Verzió `1.1` (manifest/rc: `1.1.0.0`), `versionCode = 15`.
- [ ] **Step 2:** Leírások: a jeladó-ablak, `B` billentyű, NCDXF adatforrás, „Változások” bejegyzés.
- [ ] **Step 3:** `grep -rn '1\.0\.1' src Makefile win android/app --include=* -I` — Expected: csak történeti említés. `make clean && make && make test && make windows` és release APK — Expected: sikeres.
- [ ] **Step 4:** Commit: `1.1: verzió és leírások`.
