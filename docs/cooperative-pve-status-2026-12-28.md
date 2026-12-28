# Playerbots fejlesztési állapot — 2026-12-28 12:02 UTC

**A teljes vállalt fejlesztés még nincs kész. A munka folytatódik.** A közös alapok és több valódi natív AI-/harci részfolyamat működik; teljesen önálló random normal/heroic dungeon-életciklus vagy 10/25 fős raid-clear még nincs.

Minden fejlesztés a Playerbots modulban, egyetlen összetartozó feature részeként készül. Nincs új kötelező modul vagy addon. A RaidCoolDowns és a vizsgált külső megoldások tanulási/hivatkozási források.

## Mi van készen, és meddig bizonyított?

| Terület | Elkészült rész | Bizonyítás és határ |
|---|---|---|
| Periodikus statisztika | Dungeon-/raid- és aktivitásadatok a meglévő botnaplózásban; frissesség és szereplőazonosság | Az alap megvan; a teljes üzemi és teljesítményelfogadás hátravan. |
| Közös AI-vezérlés | Kiosztott feladatok, erőforrás-/cooldown-foglalások, kézi/vészhelyzeti végrehajtás, elavult feladatok visszavonása | Ellenőrzött alap; az összes vállalt képesség és helyzet még nincs lefedve. |
| Support | Tankra célzott MD/Tricks; natív Infest által indított Divine Guardian; healerigényhez kötött Mana Tide és Innervate | Több eredeti cast/aura/proc/totemfolyamat igazolt. A teljes supportkör, rotáció és raidbeosztás hátravan. |
| Csapatösszeállítás | 5/10/25 fős szerep-/képességalapú tervező, alcsoportok, aktív build megfigyelése | Megadott alkalmas jelöltekből működik. A tulajdon-/staging-/recovery-/readiness-keretek már 10/25 főt is kezelnek; négy natív raidmegfigyelési eset igazolt. A teljes raidindítás és végrehajtás még nincs kész. |
| Jelöltfelmérés | Korlátos világoldali gyűjtés; mapoldali foglaltság/readiness; élő futás lekérésének védelme | Komponenstesztekkel és célzott sanitizerrel ellenőrzött. A hiányzó harci kapacitás Unknown; kész Ready profil még nincs. |
| Szerepkörös felszerelés | Natív használhatóság/tartósság; warrior/paladin tank tényleges pajzsa a tervezésben, gyűjtésben és map-readinessben | Tényleges pajzs/proficiency/level/ownership/durability-próbák és célzott sanitizer igazolt. Nem teljes gearminőség vagy teljesítménymodell. |
| Aktív harci működés | Passzív/üres motor kizárása; hiányzó/hibás stratégiaadat Unknown; passzív harci változáskor azonnali jogosultság-visszavonás | Három előzetes hibareprodukció és 27 célzott sanitizer igazolt; nem kész teljesítmény-/kapacitásmodell. |
| Spellidő és periódusköltség | GCD, castfoglaltság, csatorna-/idézési idő és általános másodpercenkénti auraköltség a readiness-adatban; túlcsordulás helyett Unknown | Natív Evocation-csatorna és Gargoyle-runicdrain, plusz DG/Tide/MD/Tricks regresszió. Health Funnel külön költségadaptere és a teljes tartós kapacitás még hiányzik. |
| Spell-erőforrásigény | Külön pillanatnyi és aktuális kedvezmények nélküli natív castköltség a readiness-adatban; a felárak megmaradnak | Öt új szintetikus szerződés, 10 kaszt és az eredeti Power Infusion aurájának megfigyelése ellenőrzött. Ez nem tartós DPS/HPS-, regeneráció- vagy mana-kapacitásmodell. |
| Harci spelladatok | Tényleges aktív, megtanult támadó/gyógyító/erőforrás-spellgyökerek korlátos megfigyelése; ismert legmagasabb rang, natív cast/cooldown/power és item/form tények | Tíz kaszt eredeti ranglánca, négy periodikus/absorb/mana-gyökér és 58 szintetikus szerződés ellenőrzött. 64 általános tény, 4096 spellbook-bejegyzés korlát; részhalmaz, nem teljes repertoár vagy DPS/HPS-kapacitás. |
| Szervezés és RDF | Aszinkron tartós futás/foglalás, natív group/LFG, proposal, érkezés, instance-tulajdon és visszavonható vezérlés | Natív tesztekben működő részfolyamatok. A random kérésépítő és discovery→planner→beadás kódút bekötve, beadás előtt pontos csapatforráshoz kötve; hiányzó kapacitás/csapatlefedettség és Declared profilok miatt még nem indul valódi automatikus futás. A pozitív automatikus natív ág nincs igazolva. |
| Evés, ivás, ellátás | Eredeti conjure, étel/víz/refreshment, készletmegőrzés, item-split, trade és natív használat/pihenés | Kontrollált ötfős világpróbában tényleges ellátás, heal és erőforrás-helyreállítás; a sérülési tesztbemenet külön megadott. |
| Healer pihenése saját futáson kívül | Nyugodt helyi, irányító nélküli headless dungeon-/raidcsapatban a healer a meglévő 70%-os mana-felkészülési küszöb alatt ivást kérhet | 7 natív és 7 célzott sanitizeres eset; teljes heroic UK-bosssorozat és saját RDF-regresszió. Emberi tag/irányító, harc, saját futásfoglalás, hiányzó víz és DPS/kültéri esetek védettek. |
| Egészség felkészülése saját futáson kívül | Nyugodt helyi, irányító nélküli headless instance-csapatban rendes evési igény a változatlan 90/80%-os küszöb alatt | 17 natív/17 célzott sanitizer és kontrollált heroic/RDF-regresszió igazolt. Nem teljes emberes csapat-/gear-/kapacitáskezelés vagy autonóm clear. |
| Közös gyógyítás/manasegítség | Heal, shield, healer-mana és védelem helyi map/fázis/jelenlét alapján; focus-heal és párhuzamos heal-cast felismerése | 5/10/25 fős vegyes natív kiválasztás, célzott sanitizer és ötfős világpróbák igazoltak. Nem teljes raid-HPS/taktika/admission vagy az összes régi célpontválasztó átírása. |
| Halál és visszatérés | Natív halál/release, UK temetőtől gyalogos visszatérés, eredeti instance-belépés/ACK és saját futáshoz kötött jogosultság | Több kontrollált wipe-/visszatérési eset működik. Minden instance, restart, AI-csere és vegyes csapat még nincs lefedve. |
| Feltámasztás | Aktuális csapat/session/fázis és az automatikus elfogadásnál az eredeti natív halál/instance ellenőrzése | 8 natív/8 sanitizeres eset; új csapat vagy hiányzó eredeti halál esetén nincs elfogadás/teleport. Teljes fogadáskori offer/session-eredet, régi ajánlatok visszautasítása és cross-map/restart még hátravan. |
| Utgarde Keep | Kezdeti közös gyalogos megközelítés, forge-sorrend, Frost Tomb-kiszabadítás, Smash/Dark Smash kitérés | Normal/heroic részmechanikák és az összes encounter kontrollált harca igazolt. Kezdőpozíció/pull megadott; teljes önálló útvonal/clear még nincs. |
| Pit of Saron | Eredeti Ick/Tyrannus instance-/spawn-/fázisazonosítás; Overlord’s Brand veszélyes támadásainak/castjainak leállítása és tiltása | Natív normal/heroic Brand-proc, reakciómotor, aura-lejárat és célzott sanitizer igazolt. Teljes dungeon/eventlánc és minden periodikus/proc-kölcsönhatás még nincs igazolva. |
| Helyi csapatmegfigyelés | UK/Gundrak/PoS/ToC5 közös, aktuális mapon/fázisban végzett korlátos megfigyelése | Ellenőrzött közös alap, nem a négy dungeon kész mechanikakészlete. |
| Saját csapat védelme | Saját 5/10/25 fős csapatban a bot célzottan segíthet a ténylegesen megtámadott tagnak akkor is, ha ő még nincs harcban; tag/alcsoport/jogosultság egyezése kell | 2 natív UK és 4 raidmód Engine-próba; nyugodt célpont/AoE/taghiány/hibás alcsoport/visszavont jogosultság védett. A raidellenfél és tulajdonhatár tesztbemenet; nincs autonóm raidpull vagy clear. Korábbi külön ötfős World-epizód eredeti ellenfelekkel igazolt. |

## Legutóbbi elkészült és ellenőrzött lépés

**A readiness-pillanatkép már a cast időbeli foglaltságát, GCD-jét, csatornázási/idézési idejét és az általános natív másodpercenkénti auraköltséget is másolja.** A pillanatnyi castidő és az óvatos következő-feladat időbecslés külön marad. A közös időbecslőben korlátos módosítóbejárás és ellenőrzött szorzás/összegzés akadályozza meg, hogy hibásan nagy érték nulla vagy rövid idővé csorduljon túl.

Az általános periódusköltség a core Aura::Update képlete: ManaPerSecond + ManaPerSecondPerLevel × aktuális caster-szint. A kezdeti cast kedvezményei ezt külön nem csökkentik. **A nem nulla NO_TARGET_PER_SECOND_COST eset nem ingyenes:** az eredeti Health Funnel külön, célpont/effektív gyógyítás függő önsebzést használ. Az ilyen külön effektus a becslőben még Unknown.

**649/649 alapteszt, 7/7 natív próba, 82/82 szintetikus és 7/7 natív sanitizeres eset sikeres.** Négy új readiness/periódusköltség- és három időhatár-teszt készült. A natív csomag az eredeti 10 kasztos/rangláncos adatokat és négy periodikus/absorb/mana-gyökeret, az Evocation 8000 ms-os csatornáját, az explicit eredeti Gargoyle-aurát és annak 1000 ms-os natív frissítési tickjét ellenőrzi: a 600-as runic power ténylegesen 570-re csökken. A kezdő pool, aura és tick fixture-bemenet; ez nem AI-s Gargoyle-idézés vagy teljes encounter.

A korábbi sikertelen futások megmaradtak: a DK-teszt takarítása inicializálatlan rune-tárolón bukott el; a régebbi időbecslő tesztek az alapfixture kölcsönzött játékosait nem szabadították fel. Rune-inicializálás és a meglévő tulajdonló fixture helyreállította a takarítást; nem kapcsoltunk ki leak-ellenőrzést.

A közös időbecslő változása miatt az eredeti Divine Guardian, négy natív pulzust végrehajtó Mana Tide, valamint emberi tankra célzott MD és Tricks is újra ellenőrzött. Az öt szintetikus és négy natív fordítási egység plusz takarítás instrumentált; a core archívumai nem. Az eredeti DBC-s és szintetikus sanitizeres próbák külön folyamatban futnak.

A korábbi lépésben elkészült a pillanatnyi és aktuális kedvezmények nélküli natív castköltség külön megfigyelése, beleértve az egyidejű iskolaköltség-felár/kedvezmény kezelését és az eredeti Power Infusion próbáját. A spellmegfigyelés továbbra is korlátos részhalmaz: 64 általános/117 összes tény, legfeljebb 4096 spellbook-bejegyzés automatikus kiegészítése.

**A tényleges tartós DPS/HPS-/mana-kapacitás, az adott csapat minden lehetséges célpontra igazolt mechanikai lefedettsége és a csoportalakítás utáni újraértékelés még hiányzik.** A termékkód CapacityUnknown adatot ad, mind a 25 tartalomprofil Declared; pozitív automatikus natív indulás továbbra sincs igazolva. Az új adat nem pontos jövőbeli pulse-/célpontszám, regeneráció vagy teljes csatornaköltség-bizonyíték.

A megelőző ellenőrzési ponton elkészült a saját 5/10/25 fős csapat célzott harci segítségnyújtása: négy raidmód, négy raidmegfigyelés, két UK-védekezés és nyolc feltámasztási/várakozási eset, összesen 18 natív/18 sanitizer. Nyugodt célpont/AoE/taghiány/hibás alcsoport/visszavont jogosultság védett. A raidellenfél és tulajdonhatár tesztbemenet; nincs autonóm raidpull vagy clear.

Korábbi külön World-bizonyíték a Keleseth normal utáni rendes AI-s csapatfeltámasztás (145,189 s), illetve a kontrollált három-encounter heroic UK-sorozat (468,42 s). Felszerelés/training/kezdőpozíció/pull és a feltámasztási próba előtti halál megadott bemenet; a natív harc/itemhasználat/feltámasztás az eredeti motoron futott. Régi kudarcok megőrizve; küszöböt/időablakot/eredményt nem lazítottunk.

A kapacitásbecsléshez öt szereplő/három encounter stat-/felszerelési és regenerációs/stratégiaadatai rendelkezésre állnak. A configured_solo export csapatba rendezés előtti adat, a harci napló egy címzett látókörének megfigyelése. A következő érdemi feladat a tényleges, megfelelő forrásazonossághoz kötött kapacitás és pontos csapatlefedettség megvalósítása; a raid-szervezési policy és a teljes útvonal/taktika is hátravan.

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

Azonos **1820 C++/header/SQL-fájlon négy sikeres ellenőrzés** áll rendelkezésre:

- **649/649 alapteszt**, 0 hiba, 27.321s (source-engine-foundation-20261228T115808278768).
- **7/7 natív idő-/periódusköltség- és supportpróba**, 0 hiba, 15.317s (source-native-encounter-debug-20261228T115955338478).
- **82/82 szintetikus ASan/UBSan/LSan readiness-eset**, 0 hiba, 6.545s (source-runtime-temporal-inputs-sanitized-20261228T115945623290).
- **7/7 natív ASan/UBSan/LSan idő-/periódusköltség- és supportpróba**, 0 hiba, 15.711s (source-native-temporal-inputs-sanitized-20261228T120011609218).

A szintetikus sanitizerben öt, a natívban négy releváns fordítási egység és a takarítás instrumentált; a core archívumai nem. A szintetikus és eredeti DBC-s esetek külön folyamatban futnak. A korábbi World-/boss-/RDF-ellenőrzéseket saját dokumentált forrásállapotukra őrizzük, nem az új forrás teljes világregressziójaként.

Korábbi külön ellenőrzési pontok: passzív harci működés 3 előzetes hibareprodukció/27 célzott sanitizer; mana-/stratégiaadatok 608 alapteszt, 1 natív próba az eredeti tíz kaszttal, 1+2 célzott sanitizer; vegyes 5/10/25 fős célpontválasztás 3 natív/3 sanitizer; szerepkörös felszerelés 1 natív/22 sanitizer; jelöltgyűjtés 85 célzott sanitizer. Mindegyik a saját dokumentált forrásállapotára vonatkozik. Teljes core-/világ-sanitizert nem állítunk.

A korábbi normal UK-bosssorozat 208,011 s, a healer-pihenési javítás utáni heroic 426,886 s alatt sikerült. Ezekben is megadott kezdőpozíciók/pullok voltak. Az erőforrás-felkészülés korábbi kudarcai és a javítás nélküli diagnosztikai ismétlés is megmaradtak; a konkrét ivási és evési döntési hiányt külön natív hibareprodukciók igazolták.

Saját GitHub-ág: [feature/playerbots-cooperative-pve](https://github.com/mortoize/mod-playerbots/tree/feature/playerbots-cooperative-pve). **Nincs PR, alapági merge, Release vagy éles telepítés.** A kiadás továbbra is az egész elfogadott fejlesztéshez tartozik.

A részletes bizonyítékok a munkaterület evidence könyvtárában, valamint a modul docs/cooperative-pve-validation.json, docs/cooperative-pve-provenance.json és docs/cooperative-pve-continuation.md fájljaiban vannak. A WSL és a T:-n lévő munkaterület használatban van; nincs infrastruktúra miatti leállás.
