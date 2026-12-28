# Playerbots fejlesztési állapot — 2026-12-28 08:23 UTC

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

**A kapacitásbecslés bemeneti megfigyelése bővült és ellenőrzött.** A bot aktuális alapértékei, a két natív mana/másodperc adat, a közelmúltbeli manahasználat, a regeneráció tiltása és a tényleges szerveroldali szorzó külön adat. A csökkentett regeneráció az öt másodperces manahasználati szabályhoz tartozik, nem pusztán a harci állapothoz. A nulla szorzó érvényes beállítás, a nem véges adat Unknown.

A valóban aktív harci stratégiák korlátos, rendezett listája is megfigyelhető. A natív teszt szerint a healer szerep változatlan maradhat passzív mód mellett; a priest „heal” bekapcsolási név a motorban „disc”. Az eredeti 80-as kaszt-/fajadatok és a spirit növelésének/visszavételének natív regenerációs hatása ellenőrzött. **Ez adatgyűjtés, nem kész DPS/HPS-/gearértékelő vagy CapacityReady.** A passzív mód jelöltválasztási és azonnali jogosultsági kezelése a következő aktív feladat.

### Előző elkészült lépés: healer pihenése

**A healer automatikus pihenési döntése javult.** A célzott hibareprodukcióban 60%-os manánál, használható vízzel a natív Engine nem indított ivást, miközben ugyanazzal a vízzel a natív kézi item-use sikerült. Öt védelmi eset átment. A javítás után az automatikus fogyasztás, az öt védelmi eset és a pontos 70%-os határ is sikeres. Ez rendes itemhasználatot kér; nem ad pull-/readinessjogot.

Az előző ellenőrzési ponton **mindhárom eredeti heroic UK-encounter sikerült**, ugyanazzal a 80-as, 1 tank/1 healer/3 DPS csapattal. A teljes próba **426,886 s** (074259604031); Keleseth **107,610 s**, Skarvald/Dalronn **75,460 s**, Ingvar **109,748 s**. A csapat natív harc utáni állapota rendeződött; a két következő harc előtti erőforrás-felkészülés **31,546 s / 36,402 s** volt, a meglévő 120 s-os ablakban. Az új healer-pihenési trigger a valódi World-naplóban is megjelent.

A külön saját RDF-próba **136,562 s** alatt sikerült (075158097706): öt bot mozgott, nem indult új pull, a pull-readiness hamis maradt. A priest manája 61%-ig csökkent, a natív pihenés 12.204 s volt. Mindkét privát futás szolgáltatásai rendben leálltak.

A felszerelés/talent/training és a harcok kezdőpozíciója/pullja tesztbemenet. A harc, a regenerálás és az ellenőrzött itemhasználat a rendes szervermotoron és AI-n fut. Ez **nem önálló dungeon/raid-clear vagy általános kapacitásbizonyíték**.

A korábbi heroic futásban (065805071913) a csapat a következő encounter előtt 120 s alatt nem készült fel; az azt követő diagnosztikai ismétlés (071213865776,450,396 s) termékkódos javítás nélkül átment. Ebből önmagában nem következett javulás. A konkrét automatikus pihenési hiányt külön natív hibareprodukció igazolta; a régi sikertelen eredmény megmaradt. Nem állítjuk, hogy a korábbi elakadás minden lehetséges oka rendezett vagy a teljes elfogadás kész.

A közvetlen natív bemeneti mérés statokat, fegyver-/iskolaadatokat, talenteket/glypheket, ismert spelleket, tárgyakat/random property/suffix/enchant adatokat és stratégiákat is rögzít. A felvétel kifejezetten **configured_solo**, a csapatba rendezés előtt készül; nem élő csoportharci policy vagy kész DPS/HPS-modell. Az exportkód az új regenerációs/alapérték-/stratégiaadatokat is tartalmazza; emiatt a megfigyelési módosítás miatt a teljes World-próbát nem ismételtük meg.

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

Azonos **1818 C++/header/SQL-fájlon** négy aktuális ellenőrzési eredmény áll rendelkezésre:

- **608/608 alapteszt, 0 hiba, 27,234 s** (081548237309).
- **1/1 natív eredeti 80-as kaszt-/statpróba**, 0,594 s (081740888434); a teszt mind a tíz kasztot ellenőrzi.
- **1/1 natív célzott ASan/UBSan/LSan**, 0,517 s (082056207218).
- **2/2 általános célzott ASan/UBSan/LSan**, 0,129 s (082045900826). A natív és az általános fixture külön folyamatban fut; folyamatonként két fordítási egység és takarítás instrumentált, a core archívumai nem.

A hibás kezdeti priest-alias tesztfeltevés és az összevont synthetic-map/native-DBC fixture ütközésének sikertelen eredménye megmaradt. Egyik sem termékkódos hibareprodukció; a végső ellenőrzések nem hagytak ki esetet és nem alkalmaztak sanitizer-kivételt.

Az előző, healer-pihenést javító forrásállapot öt eredménye:

- **606/606 alapteszt, 0 hiba, 28,742 s** (source-engine-foundation-20261228T073921517959). Ezek nem teljes dungeon-/raidfutások.
- **7/7 natív automatikus pihenési eset**, 0,594 s (074211136318).
- **7/7 célzott ASan/UBSan/LSan**, 0,980 s (074316231700); hét fordítási egység és takarítás instrumentált, az eredeti core archívumai nem.
- **1/1 teljes kontrollált heroic UK-bosssorozat**, 426,886 s (074259604031), három eredeti encounter.
- **1/1 saját RDF útvonal/ellátás/regenerálás**, 136,562 s (075158097706).

Korábbi külön ellenőrzési pontok: vegyes 5/10/25 fős célpontválasztás 3 natív/3 célzott sanitizer; szerepkörös felszerelés 1 natív/22 célzott sanitizer; jelöltgyűjtés 85 célzott sanitizer; saját csapat védelme 2 natív/2 célzott sanitizer; Tyrannus Brand 2 natív/2 célzott sanitizer. Mindegyik a saját dokumentált forrásállapotára vonatkozik. Teljes core-/világ-sanitizert nem állítunk.

A mostani normal UK-bosssorozat korábbi, a pihenési javítás előtti forráson 208,011 s alatt sikerült (065218483091). A még korábbi normal/heroic teljes bossharcok (20261227T010644329218 / 20261227T010644575575) is megmaradtak. Ezekben is megadott kezdőpozíciók/pullok voltak; egyik sem teljes autonóm clear.

Saját GitHub-ág: [feature/playerbots-cooperative-pve](https://github.com/mortoize/mod-playerbots/tree/feature/playerbots-cooperative-pve). **Nincs PR, alapági merge, Release vagy éles telepítés.** A kiadás továbbra is az egész elfogadott fejlesztéshez tartozik.

A részletes bizonyítékok a munkaterület evidence könyvtárában, valamint a modul docs/cooperative-pve-validation.json, docs/cooperative-pve-provenance.json és docs/cooperative-pve-continuation.md fájljaiban vannak. A WSL és a T:-n lévő munkaterület használatban van; nincs infrastruktúra miatti leállás.
