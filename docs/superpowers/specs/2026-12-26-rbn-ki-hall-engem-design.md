# IonoProp – „Ki hall engem?” (Reverse Beacon Network), tervdokumentum

2026-12-26. Jóváhagyásra vár.

## Cél
A CW-ben CQ-zó felhasználó lássa a telefonján, mely RBN-vevők hallják, milyen
erősen, és ez hogyan viszonyul a program jóslatához. Antenna és sáv
kipróbálására való. Egy felhasználó javasolta, mobilos használatra.

## Működés (Android)
- Új beállítás: saját hívójel. Üres hívójellel a gomb ezt kéri be, és addig
  nincs csatlakozás.
- Gomb a jeladóké mellett: „Ki hall engem? (RBN) »”.
- Ablak: az elmúlt 30 perc vételei sávonként. Soronként a vevő hívójele, irány,
  távolság, jel/zaj (dB), frekvencia, hány perce, és a jóslat arra az útra.
  Vevőnként és sávonként a legfrissebb vétel látszik.
- A térképen vonal a QTH-tól a vevőkig, a jelerősség szerint színezve.
- Üres lista esetén: „Adj CQ-t CW-ben; az ablak nyitása előtti vételek nem
  látszanak.” Látszik a kapcsolat állapota is (kapcsolódik, él, hiba).

## Kapcsolat és adatok
- Forrás: `telnet.reversebeacon.net:7000` (CW és RTTY). Bejelentkezés: a
  „Please enter your call:” kérdésre a hívójel.
- A szerver nem szűr, a teljes adatfolyam jön; a saját hívójelre a program
  szűr. `/P`, `/M` és hasonló utótag vagy előtag is egyezik.
- Az adatforgalom becslésem szerint néhány MB óránként, versenyen több. Az
  ablak ezt kiírja.
- Az RBN nem küld visszamenőleg vételeket. A kapcsolat az ablak megnyitásakor
  indul, és az app előtérből való kikerüléséig él; az ablak bezárása nem bontja,
  így a gyűjtött vételek megmaradnak. Nyitott ablaknál a kijelző nem alszik el.
- Vevők helye: `https://www.reversebeacon.net/nodes/detail_json.php`
  (hívójel, lokátor), a meglévő gyorsítótárral, naponta legfeljebb egyszer. Ha
  egy vevő nincs benne, a sor látszik, de irány, táv, jóslat és vonal nélkül.
  Ez a weboldal belső adata, nem dokumentált felület: bármikor változhat.

## Feltételek: kiadás előtt tisztázandó
Az RBN oldala szerint a 7000-es port „retail” DX-clusterek számára van, a
végfelhasználók azokhoz csatlakozzanak
(https://www.reversebeacon.net/pages/Telnet+servers+30). Telefonos appból a
közvetlen csatlakozás ezzel nem egyezik. A megvalósítás mehet, de a kiadás
előtt az RBN csapatától engedélyt kérünk. Nemleges válasz esetén a forrás egy
szűrni tudó DX-cluster lesz.

## Jóslat
A meglévő útvonal-modell, CW, a felhasználó beállított teljesítménye és
antennája, a vétel idejére.

## Megfontolt megoldások
- **Beépítve az IonoPropba (választott):** nem kell saját szerver.
- Külön mobilos weboldal: a böngésző nem tud telnetet, állandóan futó saját
  szerver kellene.
- A vevők helye prefixből: fölösleges, mert a vevőlistában van lokátor.
- DX-clusteren át: kevés adat és szerveroldali szűrés, de egy harmadik fél
  szerverétől függ. Tartalék.

## Nem része
Asztali program (következő lépés), FT8 (7001-es port), widget, értesítés,
háttérben gyűjtés, az összes RBN-vétel böngészése, a jóslat hangolása
RBN-adatból.

## A megvalósítóra hagyva
Elrendezés és a kód felosztása: a sorfeldolgozás, hívójel-egyezés és tárolás a
közös C-magba, tesztekkel, hogy az asztali program is használhassa. A pontos
sorformátumot az első élő kapcsolatnál rögzíteni kell tesztadatnak (hivatalos
mintát nem találtam). Magyar és angol. Az adatvédelmi leírás
(`android/play/privacy.html`) kiegészül: a hívójel az RBN-nek elküldésre kerül.
Verzió 1.2.
