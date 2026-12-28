# Playerbots fejlesztési állapot — 2026-12-28 10:09 UTC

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
| Szervezés és RDF | Aszinkron tartós futás/foglalás, natív group/LFG, proposal, érkezés, instance-tulajdon és visszavonható vezérlés | Natív tesztekben működő részfolyamatok. Még nincs teljes automatikus termékkódos futásindítás. |
| Evés, ivás, ellátás | Eredeti conjure, étel/víz/refreshment, készletmegőrzés, item-split, trade és natív használat/pihenés | Kontrollált ötfős világpróbában tényleges ellátás, heal és erőforrás-helyreállítás; a sérülési tesztbemenet külön megadott. |
| Healer pihenése saját futáson kívül | Nyugodt helyi, irányító nélküli headless dungeon-/raidcsapatban a healer a meglévő 70%-os mana-felkészülési küszöb alatt ivást kérhet | 7 natív és 7 célzott sanitizeres eset; teljes heroic UK-bosssorozat és saját RDF-regresszió. Emberi tag/irányító, harc, saját futásfoglalás, hiányzó víz és DPS/kültéri esetek védettek. |
| Egészség felkészülése saját futáson kívül | Nyugodt helyi, irányító nélküli headless instance-csapatban rendes evési igény a változatlan 90/80%-os küszöb alatt | 17 natív/17 célzott sanitizer és kontrollált heroic/RDF-regresszió igazolt. Nem teljes emberes csapat-/gear-/kapacitáskezelés vagy autonóm clear. |
| Közös gyógyítás/manasegítség | Heal, shield, healer-mana és védelem helyi map/fázis/jelenlét alapján; focus-heal és párhuzamos heal-cast felismerése | 5/10/25 fős vegyes natív kiválasztás, célzott sanitizer és ötfős világpróbák igazoltak. Nem teljes raid-HPS/taktika/admission vagy az összes régi célpontválasztó átírása. |
| Halál és visszatérés | Natív halál/release, UK temetőtől gyalogos visszatérés, eredeti instance-belépés/ACK és saját futáshoz kötött jogosultság | Több kontrollált wipe-/visszatérési eset működik. Minden instance, restart, AI-csere és vegyes csapat még nincs lefedve. |
| Feltámasztás | Aktuális csapat-/fázisellenőrzés és a natív elfogadás előtti újraellenőrzés | Natív human/headless esetek igazoltak. Régi és másik mapről származó ajánlatok teljes rendezése hátravan. |
| Utgarde Keep | Kezdeti közös gyalogos megközelítés, forge-sorrend, Frost Tomb-kiszabadítás, Smash/Dark Smash kitérés | Normal/heroic részmechanikák és az összes encounter kontrollált harca igazolt. Kezdőpozíció/pull megadott; teljes önálló útvonal/clear még nincs. |
| Pit of Saron | Eredeti Ick/Tyrannus instance-/spawn-/fázisazonosítás; Overlord’s Brand veszélyes támadásainak/castjainak leállítása és tiltása | Natív normal/heroic Brand-proc, reakciómotor, aura-lejárat és célzott sanitizer igazolt. Teljes dungeon/eventlánc és minden periodikus/proc-kölcsönhatás még nincs igazolva. |
| Helyi csapatmegfigyelés | UK/Gundrak/PoS/ToC5 közös, aktuális mapon/fázisban végzett korlátos megfigyelése | Ellenőrzött közös alap, nem a négy dungeon kész mechanikakészlete. |
| Saját csapat védelme | Várakozó saját bot célzottan segíthet a valóban megtámadott csapatnak akkor is, ha ő még nincs harcban | Natív normal/heroic Engine-eset és kontrollált két eredeti ellenfeles teljes harci epizód igazolt. Autonóm kezdeti pull és teljes dungeon-clear még nincs. |

## Legutóbbi elkészült és ellenőrzött lépés

**A saját futás csapatkeretei és mapoldali megfigyelése már az eredeti 10 és 25 fős raidmódokat is kezelik.** Profil/verzió, létszám/nehezség, minimum szerepkörök, egyedi tagok, legfeljebb ötfős alcsoportok és változatlan tulajdonazonosság szükséges. Az alcsoport a visszatérési adatok része is; az elavult vagy visszavont jogosultság nem éled újra.

**Négy natív ICC-mappróba sikeres:** 10 normal, 25 normal, 10 heroic és 25 heroic. Tényleges Player-/AI-/group-reference szereplőkkel az összes tag megfigyelhető; taghiány, helyi alcsoportváltozás és hibás nehézség elutasítást ad. A tulajdonhatár megadott tesztbemenet: ez nem raidbelépési vagy tartós DB-foglalási bizonyíték. A hiányzó harci kapacitás miatt a csapat egyik esetben sem lett Ready.

A korábbi ötfős korlát négy új teszten reprodukálhatóan hibázott. A javítás után 617 alapteszt, 4 natív raidpróba és 33 célzott sanitizeres eset sikeres. Az ötfős RDF-regresszió is sikeres; az RDF továbbra is pontosan öt fő, az UK-specifikus útvonal/visszatérés és az eddigi ötfős ellátás nem vált automatikusan raidképes végrehajtássá.

**Önálló raidindítás, utazás/belépés és teljes taktikai raid-clear továbbra sincs.** A teljes fejlesztés, a harci kapacitásértékelő és a 25 Ready tartalomprofil még hátravan.

### Előző ellenőrzési pont: natív evési döntés és kontrollált heroic harcok

**Az önálló egészség-helyreállítás döntése javult a nyugodt, helyi, irányító nélküli headless instance-csapatokban.** A bot a meglévő 90%-os tank/healer- vagy 80%-os DPS-küszöb alatt rendes evést kérhet. A pull-readiness és az evési igény ugyanazokat a változatlan konstansokat használja; a profil szigoríthatja a pull-feltételt. Használható saját étel kell hozzá. Az emberi helyi tag/irányító, a harc, mozgás, pause, jármű/transport/trade és saját futásfoglalás meglévő kizárásai megmaradtak. A saját futás 100%-os pihenési célját és jogosultságát ez nem helyettesíti.

A célzott hibareprodukcióban DPS 79%, tank 89% és healer 89% állapotban a régi Engine nem indított evést, miközben ugyanazzal az eredeti étellel a natív közvetlen használat sikerült. A másik 14 eset átment. A javítás után **mind a 17 natív és 17 célzott sanitizeres eset sikeres**, beleértve a pontos 80/90%-os határokat, a védelmi eseteket és a korábbi hét ivási regressziót.

Az aktuális kontrollált heroic UK-próba **468,42s** alatt sikerült: Keleseth **129,453 s**, Skarvald/Dalronn **62,463 s**, Ingvar **116,190 s**. Mindhárom eredeti encounter és natív aftermath rendeződött. A két következő harc előtti felkészülés **35,654 / 34,734 s**, az eredeti 120 s-os ablakban. A World-naplóban **16 új egészségtrigger és 3 sikeres natív evési akció** látszik; a frost mage és a healer készletfogyása is megfigyelhető.

A saját RDF-regresszió **146,226s** alatt sikerült: öt bot mozgott, nem indult új pull, a pull-readiness hamis maradt. A healer megfigyelt manája **60%**-ig csökkent, a natív pihenés **12,358 s** volt. A privát szolgáltatások mindkét World-futás után leálltak.

Az előző heroic futás **430,037 s alatt sikertelenül zárult**: Keleseth sikerült, a következő harc előtti 120 s alatt a frost mage HP-ja 80% alatt maradt, miközben a healer manája helyreállt. Skarvald/Dalronn és Ingvar ott nem indult el. A kudarc és a külön natív hibareprodukció megmaradt; az időablakot, küszöböket és elvárt eredményeket nem lazítottuk. A hibás kezdeti fixture-étel és a konstanskiemelés típusegyezési hibája is külön szerepel; ezek nem termékkódos hibareprodukciók.

A kapacitásbecsléshez az új regenerációs/alapérték-/stratégiaadatokat tartalmazó **öt szereplő/három encounter** elemzése elkészült. A stat-/felszerelési export configured_solo, csapatba rendezés előtti adat, nem élő csoportharci policy. A harci napló egy címzett látókörének megfigyelése. **Termékkódos kapacitásértékelő vagy CapacityReady továbbra sincs.**

A felszerelés/talent/training és a harcok kezdőpozíciója/pullja tesztbemenet. A harc, regenerálás és ellenőrzött itemhasználat a rendes szervermotoron és AI-n fut. Ezek **nem önálló dungeon/raid-clearek**.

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

- **617/617 alapteszt**, 0 hiba, 26.953s (source-engine-foundation-20261228T095920219353).
- **4/4 natív raidcsapat-megfigyelés**, 0 hiba, 0.873s (source-native-encounter-debug-20261228T100116856802).
- **33/33 célzott ASan/UBSan/LSan**, 0 hiba, 1.039s (source-native-raid-roster-frame-sanitized-20261228T100117522013).
- **1/1 saját ötfős RDF útvonal/ellátás/regenerálás**, 0 hiba, 314.896s (native-full-world-integration-20261228T100143221154).

A sanitizerben hét fordítási egység és a takarítás instrumentált; a core archívumai nem. Az előző 1819 fájlos állapoton a 17 natív/17 sanitizeres evési-ivási eset és a 468,42 s-os, három eredeti heroic encounter külön igazolt ellenőrzési pont. Ezeket történeti bizonyítékként őrizzük, nem az új forrás teljes bossregressziójaként.

Korábbi külön ellenőrzési pontok: passzív harci működés 3 előzetes hibareprodukció/27 célzott sanitizer; mana-/stratégiaadatok 608 alapteszt, 1 natív próba az eredeti tíz kaszttal, 1+2 célzott sanitizer; vegyes 5/10/25 fős célpontválasztás 3 natív/3 sanitizer; szerepkörös felszerelés 1 natív/22 sanitizer; jelöltgyűjtés 85 célzott sanitizer. Mindegyik a saját dokumentált forrásállapotára vonatkozik. Teljes core-/világ-sanitizert nem állítunk.

A korábbi normal UK-bosssorozat 208,011 s, a healer-pihenési javítás utáni heroic 426,886 s alatt sikerült. Ezekben is megadott kezdőpozíciók/pullok voltak. Az erőforrás-felkészülés korábbi kudarcai és a javítás nélküli diagnosztikai ismétlés is megmaradtak; a konkrét ivási és evési döntési hiányt külön natív hibareprodukciók igazolták.

Saját GitHub-ág: [feature/playerbots-cooperative-pve](https://github.com/mortoize/mod-playerbots/tree/feature/playerbots-cooperative-pve). **Nincs PR, alapági merge, Release vagy éles telepítés.** A kiadás továbbra is az egész elfogadott fejlesztéshez tartozik.

A részletes bizonyítékok a munkaterület evidence könyvtárában, valamint a modul docs/cooperative-pve-validation.json, docs/cooperative-pve-provenance.json és docs/cooperative-pve-continuation.md fájljaiban vannak. A WSL és a T:-n lévő munkaterület használatban van; nincs infrastruktúra miatti leállás.
