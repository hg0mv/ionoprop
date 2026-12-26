# „Ki hall engem?” (RBN) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Az Android-app megmutatja, mely RBN-vevők hallják a felhasználót.

**Architecture:** A sorfeldolgozás, a hívójel-egyezés, a tárolás és a vevőlista a C-magban van (`src/rbn.c`). A telnet-kapcsolat Kotlinban fut saját szálon, és csak a saját hívójelet tartalmazó sorokat adja át a magnak a közös háttérszálon.

**Tech Stack:** C11, cJSON, JNI, Kotlin (Android SDK, külső könyvtár nélkül).

**Spec:** `docs/superpowers/specs/2026-12-26-rbn-ki-hall-engem-design.md`

## Global Constraints

- Forrás: `telnet.reversebeacon.net:7000`; vevőlista: `https://www.reversebeacon.net/nodes/detail_json.php`, naponta legfeljebb egyszer (86400 s).
- A vételek 30 percig látszanak; vevőnként és sávonként a legfrissebb.
- Minden felirat magyar és angol (`TR` / `L.t`).
- minSdk 24; új függőség nincs.
- Verzió 1.2, versionCode 16.
- Üres hívójellel nincs csatlakozás.
- Kiadni csak az RBN engedélye után szabad.

## Review Focus

- Összetett hívójel (`HA/OE1ABC`, `HA5XX/P`): egyezik; `HA5XXA` nem egyezik `HA5XX`-re (1. feladat).
- A szerver nem spot sorai (üdvözlés, üres sor, csonka sor): nincs hiba, nincs vétel (1.).
- Vevő, aki nincs a listán, vagy hibás a lokátora: a sor látszik, irány és vonal nélkül (2.).
- Hívójelcsere: a régi hívójel vételei eltűnnek (3.).
- Megszakadt hálózat: az app újracsatlakozik, és ezt kiírja (4.).

---

### Task 1: Spot sor feldolgozása és hívójel-egyezés

**Files:**
- Create: `src/rbn.h`, `src/rbn.c`, `test/test_rbn.c`
- Modify: `Makefile` (`CORE`, `WIN_CORE`, `test/test_rbn` cél az `NCDXF_T` forrásokkal, `test`, `clean`), `android/app/src/main/cpp/CMakeLists.txt`

**Interfaces (Produces):**
```c
typedef struct {
    time_t t; int band; double khz; int snr, speed; /* -1 ha nincs */
    char spotter[16], dx[16], mode[8];
} RbnSpot;
/* 0 = HF spot; -1 = más sor. A spotter "-#" végződése lekerül, t = now. */
int rbn_parse(const char *line, time_t now, RbnSpot *s);
int rbn_call_match(const char *dx, const char *mine);   /* 1 = ugyanaz az állomás */
```

- [ ] **Step 1: Bukó teszt**

```c
RbnSpot s;
assert(rbn_parse("DX de DK9IP-#:    14025.5  HA5XX          CW    18 dB  25 WPM  CQ      1432Z", 1000, &s) == 0);
assert(!strcmp(s.spotter, "DK9IP") && !strcmp(s.dx, "HA5XX") && !strcmp(s.mode, "CW"));
assert(s.khz == 14025.5 && s.band == B20 && s.snr == 18 && s.speed == 25 && s.t == 1000);
assert(rbn_parse("DX de KM3T-2-#:  7040.1  HA5XX  RTTY  9 dB  45 BPS  CQ  0001Z", 1000, &s) == 0);
assert(!strcmp(s.spotter, "KM3T-2") && s.band == B40);
assert(rbn_parse("Please enter your call:", 1000, &s) == -1);
assert(rbn_parse("", 1000, &s) == -1);
assert(rbn_parse("DX de DK9IP-#:    14025.5", 1000, &s) == -1);
assert(rbn_call_match("HA5XX", "ha5xx"));
assert(rbn_call_match("HA5XX/P", "HA5XX"));
assert(rbn_call_match("HA/OE1ABC", "OE1ABC"));
assert(rbn_call_match("HA5XX", "HA5XX/M"));
assert(!rbn_call_match("HA5XXA", "HA5XX"));
assert(!rbn_call_match("HA5XX", ""));
```

- [ ] **Step 2:** `make test/test_rbn` – fordítási hiba várható (nincs `rbn.h`).
- [ ] **Step 3:** Megvalósítás. A sávot a `pskr_band(khz / 1000)` adja. Egyezés: mindkét hívójel leghosszabb, `/`-rel határolt része, kis-nagybetűtől függetlenül.
- [ ] **Step 4:** `make test` – minden csomag rendben.
- [ ] **Step 5:** Commit: `RBN: spot sorok feldolgozása`

### Task 2: Vevőlista és tároló

**Files:**
- Modify: `src/rbn.h`, `src/rbn.c`, `test/test_rbn.c`

**Interfaces (Produces):**
```c
#define RBN_KEEP (30 * 60)
#define RBN_MAX  512
#define RBN_NODES_MAX 1024
typedef struct { char call[16]; double lat, lon; } RbnNode;
typedef struct { RbnSpot s[RBN_MAX]; int n; RbnNode node[RBN_NODES_MAX]; int nnodes; } RbnStore;
/* a detail_json.php tömbje; visszatérés: felvett vevők; 0 esetén a régi lista marad */
int  rbn_load_nodes(RbnStore *st, const char *json);
const RbnNode *rbn_node(const RbnStore *st, const char *spotter);  /* NULL = ismeretlen */
void rbn_add(RbnStore *st, const RbnSpot *s);
void rbn_expire(RbnStore *st, time_t now);
```

- [ ] **Step 1: Bukó teszt**

```c
static RbnStore st;
assert(rbn_load_nodes(&st, "[{\"call\":\"DK9IP\",\"grid\":\"JN48EE\"},{\"call\":\"BAD\",\"grid\":\"\"}]") == 1);
assert(rbn_node(&st, "DK9IP") && !rbn_node(&st, "BAD") && !rbn_node(&st, "N0NE"));
assert(rbn_node(&st, "DK9IP-2") == rbn_node(&st, "DK9IP"));
assert(rbn_load_nodes(&st, "<html>") == 0 && st.nnodes == 1);
RbnSpot a = { .t = 100, .band = B20, .snr = 5, .spotter = "DK9IP" }, b = a;
b.t = 200; b.snr = 9;
rbn_add(&st, &a); rbn_add(&st, &b);
assert(st.n == 1 && st.s[0].snr == 9);
b.band = B40; rbn_add(&st, &b);
assert(st.n == 2);
rbn_expire(&st, 200 + RBN_KEEP + 1);
assert(st.n == 0);
```

- [ ] **Step 2:** `make test/test_rbn` – bukik.
- [ ] **Step 3:** Megvalósítás (cJSON). Tele tárnál a legrégebbi bejegyzés íródik felül. A `-N` végződés csak akkor esik le, ha a teljes hívójel nincs a listán.
- [ ] **Step 4:** `make test` – rendben.
- [ ] **Step 5:** Commit: `RBN: vevőlista és tároló`

### Task 3: App-mag, térkép, JNI

**Files:**
- Modify: `src/appcore.h`, `src/appcore.c`, `src/jni_bridge.c`, `test/test_rbn.c`

**Interfaces (Produces):**
```c
void  ac_rbn_set_call(AppCore *a, const char *call);   /* eltérő hívójel: a vételek törlődnek */
int   ac_rbn_line(AppCore *a, const char *line, time_t now);   /* 1 = saját vétel, felvéve */
int   ac_rbn_load_nodes(AppCore *a, const char *json);
char *ac_rbn_json(AppCore *a, time_t now);             /* free() */
void  ac_rbn_show(AppCore *a, int on);                 /* vonalak a térképen */
```
JSON: `{"rows":[{"band":"20m","spotter":"DK9IP","khz":14025.5,"snr":18,"age":3,"bearing":290,"dist":850,"unit":"km","grade":3,"chance":"+++"}]}`. `age` percben. Sorrend: sáv szerint, azon belül jel/zaj szerint csökkenő. Ismeretlen vevőnél a `bearing`, `dist`, `unit`, `grade`, `chance` kimarad.

JNI (`Native`): `nRbnSetCall(h, ByteArray)`, `nRbnLine(h, ByteArray, Long): Int` (a time_t másodpercben), `nRbnLoadNodes(h, ByteArray): Int`, `nRbnJson(h): ByteArray?`, `nRbnShow(h, Boolean)`.

- [ ] **Step 1: Bukó teszt** (`ac_new` ideiglenes könyvtárakkal, `ac_set_locator(a, "KN07")`)

```c
const char *L = "DX de DK9IP-#:  14025.5  HA5XX  CW  18 dB  25 WPM  CQ  1432Z";
assert(ac_rbn_line(a, L, now) == 0);                 /* nincs hívójel */
ac_rbn_set_call(a, "HA5XX");
assert(ac_rbn_line(a, L, now) == 1);
char *j = ac_rbn_json(a, now + 180);
assert(strstr(j, "\"spotter\":\"DK9IP\"") && strstr(j, "\"age\":3") && !strstr(j, "bearing"));
free(j);
assert(ac_rbn_load_nodes(a, "[{\"call\":\"DK9IP\",\"grid\":\"JN48EE\"}]") == 1);
j = ac_rbn_json(a, now);
assert(strstr(j, "\"bearing\":") && strstr(j, "\"chance\":"));
free(j);
ac_rbn_set_call(a, "OE1ABC");
j = ac_rbn_json(a, now);
assert(strstr(j, "\"rows\":[]"));
free(j);
```

- [ ] **Step 2:** `make test/test_rbn` – bukik.
- [ ] **Step 3:** Megvalósítás. A jóslat az `ncdxf_eval` mintájára: modellidő = a vétel ideje (utána visszaáll), `predict_path`, `predict_at_freq`, `predict_grade_st(..., MODE_CW, station_db())`, szöveg: `ncdxf_chance(BCN_ON, grade)`. A térképen nagykör menti vonal (`gc_point`, `cv_line_thick`) a QTH-tól a vevőig; a dátumvonalnál átugró szakasz kimarad. Szín: ≥ 20 dB zöld, ≥ 10 dB sárga, alatta szürke. Sáv-lefedettségi térképen csak az adott sáv vonalai. Csak `toff == 0` és bekapcsolt `ac_rbn_show` mellett.
- [ ] **Step 4:** `make test` – rendben.
- [ ] **Step 5:** Commit: `RBN: app-mag, jóslat, térképvonalak`

### Task 4: Android felület, leírások, verzió

**Files:**
- Create: `android/app/src/main/java/hu/ionoprop/app/RbnClient.kt`, `RbnDialog.kt`
- Modify: `Native.kt`, `Engine.kt`, `Fetcher.kt`, `MainActivity.kt`, `android/app/build.gradle.kts` (1.2 / 16), `android/play/privacy.html`, `README.md`, `README.hu.md`

**Interfaces:**
- Consumes: a 3. feladat JNI-függvényei.
- Produces: `class RbnClient(call: String, onLine: (String) -> Unit, onState: (State) -> Unit)` `start()`, `stop()`; `enum State { CONNECTING, LIVE, ERROR }`. `class RbnDialog(activity, engine, onChange: () -> Unit)` `open()`, `close()`, `disconnect()`.

- [ ] **Step 1:** `RbnClient`: saját szál, `Socket` 15 s kapcsolódási időkorláttal; a `Please enter your call:` kérésre (nem sorvégződésű!) `HÍVÓJEL\r\n`. Csak a saját alaphívójelet tartalmazó sorok mennek tovább (`contains`, kis-nagybetűtől függetlenül). Hiba vagy 120 s csend: `ERROR`, 30 s múlva újra. `stop()` lezárja a socketet.
- [ ] **Step 2:** `Engine`: a JNI burkolói, `Fetcher.URL_RBN_NODES`, `CACHE_RBN_NODES = 86400L`, fájlnév `rbn_nodes.json`.
- [ ] **Step 3:** `RbnDialog` a `BeaconDialog` mintájára, 5 s-os frissítéssel: állapot, sorok, az üres lista szövege („Adj CQ-t CW-ben; az ablak nyitása előtti vételek nem látszanak.” / „Call CQ on CW; spots from before opening this window are not shown.”), adatforgalmi megjegyzés („A teljes RBN-folyam jön le: néhány MB óránként, versenyen több.” / angol megfelelő), „Hívójel” gomb a módosításhoz. Nyitva: `FLAG_KEEP_SCREEN_ON` az ablakon.
- [ ] **Step 4:** `MainActivity`: gomb a jeladóké mellett („Ki hall engem? (RBN) »” / „Who hears me? (RBN) »”). Hívójel a `prefs` `"call"` kulcsában; üresen előbb beviteli ablak. `onPause`: `close()` és `disconnect()`, `ac_rbn_show(false)`; az ablak bezárása egyiket sem teszi. `onResume` nem csatlakozik újra magától.
- [ ] **Step 5:** `privacy.html`: `telnet.reversebeacon.net` (a hívójel titkosítatlanul elküldésre kerül) és `www.reversebeacon.net` (vevőlista). README-k: rövid szakasz a funkcióról.
- [ ] **Step 6:** `cd android && JAVA_HOME=~/.jdks/jbr-21.0.11 ANDROID_HOME=~/Android/Sdk ./gradlew assembleRelease` – `BUILD SUCCESSFUL`. `make test` és `make windows` – hiba nélkül.
- [ ] **Step 7:** Kézi próba telefonon, a felhasználó hívójelével: kapcsolódik; CQ után megjelenik a vétel és a vonal; repülő mód ki-be után újracsatlakozik. Az első valódi spot sort be kell tenni tesztnek a `test/test_rbn.c`-be; ha eltér az 1. feladat mintájától, a feldolgozót javítani.
- [ ] **Step 8:** Commit: `1.2: Ki hall engem? (RBN) Androidon`
