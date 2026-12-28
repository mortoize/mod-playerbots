# Playerbots fejlesztési állapot — 2026-12-28 11:24 UTC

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

**A kapacitásbecslés bemenete kiegészült a bot ténylegesen megtanult aktív harci/erőforrás-spelljeinek egy korlátos részhalmazával.** Natív első-rang gyökér és a ténylegesen ismert legmagasabb aktív rang, castidő/cooldown/power, reagens/eszköz/felszerelés/formátum tények kerülnek a meglévő pillanatképbe. Direkt és periodikus sebzés/heal, weapon, energize/leech, absorb és natív egészség-/power-aura is megfigyelhető. Az eredeti Evocation12051 itt 21/20-as aurát használ.

Az explicit kérések elsőbbsége és a 64 általános spelladat korlátja megmarad. Az automatikus kiegészítés 4096 spellbook-bejegyzésig dolgozik; rendezett, determinisztikus gyökér-részhalmazt választ. A hiányzó adat nem teljes repertoár- vagy alkalmassági bizonyíték. Az 53 supportcsalád és a legfeljebb 117 összes spelltény korlátja megmaradt.

**637/637 alapteszt, 2/2 natív próba, 58/58 szintetikus és 2/2 natív sanitizeres eset sikeres.** A két natív próba tíz valódi kaszt/race szereplő eredeti rangláncát és négy periodikus/absorb/mana-gyökeret ellenőriz. Megfigyelés közben HP, mana és cooldown nem változott. A training/alapállapot explicit fixture-bemenet; castot és tényleges tartós DPS/HPS-t nem állítunk.

A tesztelőkészítés hibáit megőriztük: hibás kézi rangsorösszeg, hiányzó kezdőszintből származó hibás inicializálás, korábbi SpellInfo-részhalmaz, teljes táblára tett téves darabszám és emiatt kihagyott esetek. Az eredeti 159 rangsor/13 gyökér célzottan került a privát adatbázisba. A core addSpell visszatérése rangcsere után nem sikerbizonyíték; a tényleges ismert/aktív rangot ellenőrizzük. A natív OBS_MOD_POWER/HEALTH hatástípust a DBC alapján pótoltuk. A kudarcokat nem számítjuk sikeres tesztnek.

A megelőző random-szervezési ponton elkészült a kérésépítő, discovery→planner→tartós beadási út és a csoportalakítás előtti pontos csapatforrás ellenőrzése. **A tényleges tartós DPS/HPS-/mana-kapacitás, az adott csapat minden lehetséges célpontra igazolt mechanikai lefedettsége és a csoportalakítás utáni újraértékelés még hiányzik.** A termékkód CapacityUnknown adatot ad, mind a 25 tartalomprofil Declared; pozitív automatikus natív indulás továbbra sincs igazolva.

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

- **637/637 alapteszt**, 0 hiba, 27.284s (source-engine-foundation-20261228T111857293462).
- **2/2 natív spelladat-próba (10 kaszt és 4 periodikus/absorb/mana-gyökér)**, 0 hiba, 0.382s (source-native-encounter-debug-20261228T112105042506).
- **58/58 szintetikus ASan/UBSan/LSan readiness-eset**, 0 hiba, 6.492s (source-runtime-combat-spell-input-sanitized-20261228T112055090197).
- **2/2 natív ASan/UBSan/LSan spelladat-próba**, 0 hiba, 0.584s (source-native-combat-spell-input-sanitized-20261228T112154442374).

Mindkét sanitizerben két releváns fordítási egység és a takarítás instrumentált; a core archívumai nem. A szintetikus és eredeti DBC-s esetek külön folyamatban futnak. A korábbi World-/boss-/RDF-ellenőrzéseket saját dokumentált forrásállapotukra őrizzük, nem az új forrás teljes világregressziójaként.

Korábbi külön ellenőrzési pontok: passzív harci működés 3 előzetes hibareprodukció/27 célzott sanitizer; mana-/stratégiaadatok 608 alapteszt, 1 natív próba az eredeti tíz kaszttal, 1+2 célzott sanitizer; vegyes 5/10/25 fős célpontválasztás 3 natív/3 sanitizer; szerepkörös felszerelés 1 natív/22 sanitizer; jelöltgyűjtés 85 célzott sanitizer. Mindegyik a saját dokumentált forrásállapotára vonatkozik. Teljes core-/világ-sanitizert nem állítunk.

A korábbi normal UK-bosssorozat 208,011 s, a healer-pihenési javítás utáni heroic 426,886 s alatt sikerült. Ezekben is megadott kezdőpozíciók/pullok voltak. Az erőforrás-felkészülés korábbi kudarcai és a javítás nélküli diagnosztikai ismétlés is megmaradtak; a konkrét ivási és evési döntési hiányt külön natív hibareprodukciók igazolták.

Saját GitHub-ág: [feature/playerbots-cooperative-pve](https://github.com/mortoize/mod-playerbots/tree/feature/playerbots-cooperative-pve). **Nincs PR, alapági merge, Release vagy éles telepítés.** A kiadás továbbra is az egész elfogadott fejlesztéshez tartozik.

A részletes bizonyítékok a munkaterület evidence könyvtárában, valamint a modul docs/cooperative-pve-validation.json, docs/cooperative-pve-provenance.json és docs/cooperative-pve-continuation.md fájljaiban vannak. A WSL és a T:-n lévő munkaterület használatban van; nincs infrastruktúra miatti leállás.
