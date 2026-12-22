# IonoProp 1.1 – NCDXF jeladók (tervdokumentum)

2026-12-22. Jóváhagyva.

## Cél
A felhasználó lássa, melyik NCDXF/IARU jeladó szól most az egyes sávokon, és
mekkora eséllyel hallható nála. Így a rádión belehallgatva ellenőrizheti, hogy
a sáv tényleg nyitva van-e arra, amit a program jósol.

## Működés
- Ablak: asztali gépen a `B` billentyű, Androidon gomb. 5 sor (14,100 · 18,110 ·
  21,150 · 24,930 · 28,200 MHz): jeladó hívójele és helye, hátralévő
  másodpercek, irány, távolság, hallhatóság (+++ … zárva), és ki jön utána.
- Hallhatóság: a meglévő útvonal-modell, CW, a jeladó 100 W-ja, a felhasználó
  beállított antennájával. A saját adóteljesítmény nem számít.
- Az értékelés a valódi időre szól, az időcsúszkától függetlenül.
- Sorra kattintva a térkép az adott jeladó útvonalát mutatja.
- Asztali gépen jobb kattintásra a rádió a jeladó frekvenciájára áll CW-ben.
- A nem sugárzó jeladó szürke, „nem ad” felirattal.
- Magyar és angol.

## Menetrend
18 jeladó, 10 s-os időrések, 180 s-os ciklus UTC szerint. 14,100-on a ciklus
elején a 4U1UN kezd; egy adó 10 s-onként lép a következő, magasabb sávra.
A sorrend és a lokátorok: https://www.ncdxf.org/beacon/beaconlocations.html
(a ciklus kezdőpontját a megvalósításkor ellenőrizni kell, mert a hivatalos
szöveg nem mondja ki).

## Állapotlista
https://www.ncdxf.org/beacon/IBPStatus.csv – naponta legfeljebb egyszer (az
NCDXF kérése), a meglévő gyorsítótárral. Ha nem tölthető le, a mentett marad;
ha nincs mentett, minden jeladó „ismeretlen állapotú”, de látszik.

## Nem része
Jelek dekódolása, parancssori program, riasztás a jeladókra.

## Megfontolt megoldások
- **Felugró ablak (választott):** elfér mind az öt sáv; ugyanúgy működik, mint a
  3 napos összefoglaló.
- Állandó sor az oldalsávon: mindig látszik, de az oldalsáv tele van.
- Jelölés csak a térképen: szemléletes, de a hátralévő idő és a hallhatóság nem
  fér el.

## Korlát
A pontossághoz a gép órájának jónak kell lennie.

## A megvalósítóra hagyva
Elrendezés, a kód felosztása (a meglévő mintát követve: közös C-mag, asztali és
Android felület), tesztek. Verzió 1.1, Android versionCode 15.
