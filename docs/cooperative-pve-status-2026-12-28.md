# Playerbots fejlesztési állapot — 2026-12-28 09:01 UTC

**A teljes vállalt fejlesztés még nincs kész. A munka folytatódik.** A közös alapok és több valódi natív AI-/harci részfolyamat működik; teljesen önálló random normal/heroic dungeon-életciklus vagy 10/25 fős raid-clear még nincs.

Minden fejlesztés a Playerbots modulban, egyetlen összetartozó feature részeként készül. Nincs új kötelező modul vagy addon. A RaidCoolDowns és a vizsgált külső megoldások tanulási/hivatkozási források.

## Mi van készen, és meddig bizonyított?

| Terület | Elkészült rész | Bizonyítás és határ |
|---|---|---|
| Periodikus statisztika | Dungeon-/raid- és aktivitásadatok a meglévő botnaplózásban; frissesség és szereplőazonosság | Az alap megvan; a teljes üzemi és teljesítményelfogadás hátravan. |
| Közös AI-vezérlés | Kiosztott feladatok, erőforrás-/cooldown-foglalások, kézi/vészhelyzeti végrehajtás, elavult feladatok visszavonása | Ellenőrzött alap; az összes vállalt képesség és helyzet még nincs lefedve. |
| Support | Tankra célzott MD/Tricks; natív Infest által indított Divine Guardian; healerigényhez kötött Mana Tide és Innervate | Több eredeti cast/aura/proc/totemfolyamat igazolt. A teljes supportkör, rotáció és raidbeosztás hátravan. |
| Csapatösszeállítás | 5/10/25 fős szerep-/képességalapú tervező, alcsoportok, aktív build megfigyelése | Megadott alkalmas jelöltekből működik. A natív futásvezérlés jelenleg öt főre épül; a 10/25 fős végrehajtás még nincs kész. |
| Jelöltfelmérés | Korlátos világoldali gyűjtés; mapoldali foglaltság/readiness; élő futás lekérésének védelme | Komponenstesztekkel és célzott sanitizerrel ellenőrzött. A hiányzó harci kapacitás Unknown; kész Ready profil még nincs. |
| Szerepkörös felszerelés | Natív használhatóság/tartósság; warrior/paladin tank tényleges pajzsa a tervezésben, gyűjtésben és map-readinessben | Tényleges pajzs/proficiency/level/ownership/durability-próbák és célzott sanitizer igazolt. Nem teljes gearminőség vagy teljesítménymodell. |
| Aktív harci működés | Passzív/üres motor kizárása; hiányzó/hibás stratégiaadat Unknown; passzív harci változáskor azonnali jogosultság-visszavonás | Három előzetes hibareprodukció és 27 célzott sanitizer igazolt; nem kész teljesítmény-/kapacitásmodell. |
| Szervezés és RDF | Aszinkron tartós futás/foglalás, natív group/LFG, proposal, érkezés, instance-tulajdon és visszavonható vezérlés | Natív tesztekben működő részfolyamatok. Még nincs teljes automatikus termékkódos futásindítás. |
| Evés, ivás, ellátás | Eredeti conjure, étel/víz/refreshment, készletmegőrzés, item-split, trade és natív használat/pihenés | Kontrollált ötfős világpróbában tényleges ellátás, heal és erőforrás-helyreállítás; a sérülési tesztbemenet külön megadott. |
| Healer pihenése saját futáson kívül | Nyugodt helyi, irányító nélküli headless dungeon-/raidcsapatban a healer a meglévő 70%-os mana-felkészülési küszöb alatt ivást kérhet | 7 natív és 7 célzott sanitizeres eset; teljes heroic UK-bosssorozat és saját RDF-regresszió. Emberi tag/irányító, harc, saját futásfoglalás, hiányzó víz és DPS/kültéri esetek védettek. |
| Közös gyógyítás/manasegítség | Heal, shield, healer-mana és védelem helyi map/fázis/jelenlét alapján; focus-heal és párhuzamos heal-cast felismerése | 5/10/25 fős vegyes natív kiválasztás, célzott sanitizer és ötfős világpróbák igazoltak. Nem teljes raid-HPS/taktika/admission vagy az összes régi célpontválasztó átírása. |
| Halál és visszatérés | Natív halál/release, UK temetőtől gyalogos visszatérés, eredeti instance-belépés/ACK és saját futáshoz kötött jogosultság | Több kontrollált wipe-/visszatérési eset működik. Minden instance, restart, AI-csere és vegyes csapat még nincs lefedve. |
| Feltámasztás | Aktuális csapat-/fázisellenőrzés és a natív elfogadás előtti újraellenőrzés | Natív human/headless esetek igazoltak. Régi és másik mapről származó ajánlatok teljes rendezése hátravan. |
| Utgarde Keep | Kezdeti közös gyalogos megközelítés, forge-sorrend, Frost Tomb-kiszabadítás, Smash/Dark Smash kitérés | Normal/heroic részmechanikák és az összes encounter kontrollált harca igazolt. Kezdőpozíció/pull megadott; teljes önálló útvonal/clear még nincs. |
| Pit of Saron | Eredeti Ick/Tyrannus instance-/spawn-/fázisazonosítás; Overlord’s Brand veszélyes támadásainak/castjainak leállítása és tiltása | Natív normal/heroic Brand-proc, reakciómotor, aura-lejárat és célzott sanitizer igazolt. Teljes dungeon/eventlánc és minden periodikus/proc-kölcsönhatás még nincs igazolva. |
| Helyi csapatmegfigyelés | UK/Gundrak/PoS/ToC5 közös, aktuális mapon/fázisban végzett korlátos megfigyelése | Ellenőrzött közös alap, nem a négy dungeon kész mechanikakészlete. |
| Saját csapat védelme | Várakozó saját bot célzottan segíthet a valóban megtámadott csapatnak akkor is, ha ő még nincs harcban | Natív normal/heroic Engine-eset és kontrollált két eredeti ellenfeles teljes harci epizód igazolt. Autonóm kezdeti pull és teljes dungeon-clear még nincs. |

## Legutóbbi elkészült és ellenőrzött lépés

**A passzív harci motor kezelése javult.** Három célzott hibareprodukció igazolta: a korábbi kód passzív/üres/hiányosan megfigyelt motorral is felkínálhatott jelöltet, és változatlan healer-szerepcímke mellett érvényben hagyta a régi jogosultságot. A többi 608 eset átment. A javítás után mind a 611 eset sikeres.

A harci passzív mód megváltozása most azonnal visszavonja a korábbi context/control jogosultságot és readiness-lekérést. A jelöltfelmérés, csapattervezés és helyi szerep-readiness közös, korlátos stratégiaellenőrzést használ. A passzív/üres motor nem alkalmas, a hiányzó/hibás adat Unknown. A méret- és névhosszkorlát a rendezés előtt érvényesül. A nem harci passzív mód és a kiegészítő DPS-segítség korábbi viselkedése külön védett; a csapatba rendezés előtti buildalapú szerepbesorolás megmarad. Ez nem teljes gear-/DPS-/HPS-értékelő és nem új futásindítás.

A saját RDF-regresszió **131,412 s** alatt sikerült: öt bot mozgott, nem indult új pull, a pull-readiness hamis maradt. A healer megfigyelt manája **61%**-ig csökkent, a natív pihenés **14,908 s** volt. A privát szolgáltatások leálltak.

**A mostani heroic UK-próba sikertelen, és feltárt egy további felkészülési hiányt.** Keleseth eredeti harca **127,804 s** alatt sikerült. Skarvald/Dalronn előtt viszont az eredeti 120 s alatt a frost mage HP-ja 80% alatt maradt, miközben a healer manája teljesen helyreállt. Skarvald/Dalronn- és Ingvar-harc ebben a futásban nem történt. A teljes sikertelen próba **430,037 s**; szolgáltatásai leálltak, az eredmény megmaradt. **A saját futáson kívüli egészség-helyreállítás a következő aktív javítás.** Nem növeltük az időablakot és nem lazítottuk a 80%-os feltételt.

A kapacitásbecslés bemeneteihez az aktuális natív alapértékek, a teljes és az öt másodperces manahasználati szabály szerinti mana/másodperc, a szerver regenerációs szorzója és a tényleges stratégiák megfigyelése is elkészült. A World-export **configured_solo**, csapatba rendezés előtti adat, nem élő csoportharci policy. **Production kapacitásértékelő vagy CapacityReady továbbra sincs.**

A korábbi ellenőrzött heroic UK-bosssorozatban mindhárom encounter sikerült 426,886 s alatt; ez az előző, dokumentált forrásállapot bizonyítéka. A felszerelés/talent/training és a harcok kezdőpozíciója/pullja tesztbemenet. A harc, a regenerálás és az ellenőrzött itemhasználat a rendes szervermotoron és AI-n fut. Ezek **nem önálló dungeon/raid-clearek**.

## Mi van hátra a teljes vállalásból?

1. **Teljes automatikus indulás:** tartalomválasztás, valós alkalmasság, kész jelöltkészlet, csapatalakítás és futásindítás összekötése termékkódban.
2. **Tényleges harci kapacitás:** gear/build, tank/heal/DPS-teljesítmény, szükséges képességek és mechanikai munkakörök tartalomhoz/nehezséghez kötött, mért értékelése. A szerepcímke vagy nyers stat önmagában nem elég.
3. **Random normal/heroic teljes életciklus:** sor/proposal/utazás, harc, wipe, pótlás, folytatás, befejezés, jutalom, kilépés és következő futás; legitim heroic lockout és bind kezelése.
4. **Mind a 16 dungeon:** teljes útvonal, trash/pull, veszélyek, bossok, eventek, elakadások és sikeres befejezés.
5. **Mind a 9 raid, 10/25 fő:** teljes futás-/alcsoportvezérlés; encounterenkénti szerepek, mozgások, stratégiák, váltások, eventek és befejezés. A terv 63 boss/event adapterének teljes kivitelezése és ellenőrzése hátravan.
6. **Teljes support és utility:** a terv 53 képességcsaládja és 13 utility területe; kiosztás, rotáció, konfliktuskezelés és tényleges végrehajtás. A már igazolt képességeket is ki kell terjeszteni a vállalt környezetekre.
7. **Bot-only és emberrel közös játék:** emberi döntések tiszteletben tartása, vezető/vezérlés változása, újracsatlakozás, AI-csere/restart, régi feltámasztások és félbeszakadt műveletek rendezése.
8. **Teljes elfogadási ellenőrzés:** sikeres teljes dungeon-/raidfutások, hibák/megszakítások, párhuzamos csapatok, erőforráskeretek és teljesítmény.
9. **Véglegesítés:** dokumentáció/forráshivatkozások, kész fejlesztés felhasználói elfogadása, majd a közös repository-szabályok szerinti integráció és verziózott kiadás.

## A tartalomkatalógus tényleges állapota

**25 profil: 16 dungeon és 9 raid; mind a 25 Declared.** Egyikben sincs kitöltött végrehajtható route/mechanika-lista, readiness policy vagy completion definíció. Vannak külön C++-ban működő megfigyelők és részmechanikák, de teljes Ready profillá még nincsenek integrálva. Az autonóm funkció alapértelmezésben ki van kapcsolva.

Készültségi százalékot nem adunk: a katalógusok és alaptesztek száma nem méri a ténylegesen végigjátszható tartalmat.

## Ellenőrzött állapot és Git

Azonos **1819 C++/header/SQL-fájlon három sikeres ellenőrzés és egy megőrzött World-kudarc** áll rendelkezésre:

- **611/611 alapteszt**, 0 hiba, 27,13 s (source-engine-foundation-20261228T084641535868).
- **27/27 célzott ASan/UBSan/LSan**, 0 hiba és 0 kihagyott eset, 0,164 s (source-native-passive-combat-constraints-sanitized-20261228T084843581370); hét fordítási egység és takarítás instrumentált, a core archívumai nem.
- **1/1 saját RDF útvonal/ellátás/regenerálás**, 131,412 s (native-full-world-integration-20261228T085751165933).
- **Heroic UK: 1 sikertelen próba**, 430,037 s (native-full-world-integration-20261228T084841048543); Keleseth sikerült, a következő harc előtti HP-helyreállítás hiányzott. Ez nem sikeres bosssorozat.

Korábbi külön ellenőrzési pontok: mana-/stratégiaadatok 608 alapteszt, 1 natív próba az eredeti tíz kaszttal, 1+2 célzott sanitizer; automatikus healer-pihenés 7 natív/7 sanitizer; vegyes 5/10/25 fős célpontválasztás 3 natív/3 sanitizer; szerepkörös felszerelés 1 natív/22 sanitizer; jelöltgyűjtés 85 célzott sanitizer. Mindegyik a saját dokumentált forrásállapotára vonatkozik. Teljes core-/világ-sanitizert nem állítunk.

A korábbi normal UK-bosssorozat 208,011 s, a healer-pihenési javítás utáni heroic 426,886 s alatt sikerült. Ezekben is megadott kezdőpozíciók/pullok voltak. A korábbi 120 s-os erőforrás-felkészülési kudarc és a későbbi javítás nélküli sikeres diagnosztikai ismétlés is megmaradt; az egyedi automatikus ivási hiányt külön natív hibareprodukció igazolta. A mostani HP-hiány ettől külön vizsgált feladat.

Saját GitHub-ág: [feature/playerbots-cooperative-pve](https://github.com/mortoize/mod-playerbots/tree/feature/playerbots-cooperative-pve). **Nincs PR, alapági merge, Release vagy éles telepítés.** A kiadás továbbra is az egész elfogadott fejlesztéshez tartozik.

A részletes bizonyítékok a munkaterület evidence könyvtárában, valamint a modul docs/cooperative-pve-validation.json, docs/cooperative-pve-provenance.json és docs/cooperative-pve-continuation.md fájljaiban vannak. A WSL és a T:-n lévő munkaterület használatban van; nincs infrastruktúra miatti leállás.
