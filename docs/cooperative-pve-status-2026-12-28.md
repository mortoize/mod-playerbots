# Playerbots fejlesztési állapot — 2026-12-28 18:04 UTC

**A teljes vállalt fejlesztés még nincs kész. A munka folytatódik.** A közös alapok és több valódi natív AI-/harci részfolyamat működik; teljesen önálló random normal/heroic dungeon-életciklus vagy 10/25 fős raid-clear még nincs.

Minden fejlesztés a Playerbots modulban, egyetlen összetartozó feature részeként készül. Nincs új kötelező modul vagy addon. A RaidCoolDowns és a vizsgált külső megoldások tanulási/hivatkozási források.

## Mi van készen, és meddig bizonyított?

| Terület | Elkészült rész | Bizonyítás és határ |
|---|---|---|
| Periodikus statisztika | Dungeon-/raid- és aktivitásadatok a meglévő botnaplózásban; frissesség és szereplőazonosság | Az alap megvan; a teljes üzemi és teljesítményelfogadás hátravan. |
| Közös AI-vezérlés | Kiosztott feladatok, erőforrás-/cooldown-foglalások, kézi/vészhelyzeti végrehajtás, elavult feladatok visszavonása | Ellenőrzött alap; az összes vállalt képesség és helyzet még nincs lefedve. |
| Support | Tankra célzott MD/Tricks; natív Infest által indított Divine Guardian; healerigényhez kötött Mana Tide és Innervate | Több eredeti cast/aura/proc/totemfolyamat igazolt. A teljes supportkör, rotáció és raidbeosztás hátravan. |
| Csapatösszeállítás | 5/10/25 fős szerep-/képességalapú tervező, alcsoportok, aktív build megfigyelése | Megadott alkalmas jelöltekből működik. A tulajdon-/staging-/recovery-/readiness-keretek már 10/25 főt is kezelnek; négy natív raidmegfigyelési eset igazolt. A teljes raidindítás és végrehajtás még nincs kész. |
| Tank-/offtank-szerepforrás és index | Közös encounter-getterek és PlayerbotAI fő-/offtank-predikátumok, tanklétszám és index instance-ban aktuális helyi/session/szerepforrásból; assistant-elsőbbség, stabil GUID-sorrend, rögzített MT mellett halálkori stabil vagy külön élőkre tömörített index; egyetlen élő bot főtank | Két külön 3-as natív hibareprodukció, majd 15 natív/15 célzott sanitizer és két kontrollált World-regresszió. A főtank-GUID hívások megfigyelőt adnak át. Nem teljes raidbeosztás/role-swap vagy minden hívóhely csoportbejárásának javítása. |
| Jelöltfelmérés | Korlátos világoldali gyűjtés; mapoldali foglaltság/readiness; élő futás lekérésének védelme | Komponenstesztekkel és célzott sanitizerrel ellenőrzött. A hiányzó harci kapacitás Unknown; kész Ready profil még nincs. |
| Szerepkörös felszerelés | Natív használhatóság/tartósság; warrior/paladin tank tényleges pajzsa a tervezésben, gyűjtésben és map-readinessben | Tényleges pajzs/proficiency/level/ownership/durability-próbák és célzott sanitizer igazolt. Nem teljes gearminőség vagy teljesítménymodell. |
| Aktív harci működés | Passzív/üres motor kizárása; hiányzó/hibás stratégiaadat Unknown; passzív harci változáskor azonnali jogosultság-visszavonás | Három előzetes hibareprodukció és 27 célzott sanitizer igazolt; nem kész teljesítmény-/kapacitásmodell. |
| Területi célpontszámlálás | Gyorsítótárazott támadók friss map/fázis/jelenlét/támadhatóság/baráti viszony szerinti ellenőrzése és egyedi GUID-számolása; a stratégiai kizárások megmaradnak | Öt natív hibareprodukció, kilenc kontroll, majd 14/14 natív és célzott sanitizeres eset. Alapvető friss alkalmasság; nem teljes spellfüggő láthatóság/immunitás/PvP/geometria vagy friss támadókeresés. |
| Mind Sear és sugármegfigyelés | Natív csatornacélpont és saját aura, ranghelyes sebzési segédspell sugara, elsődleges célpont kihagyása; állapotot nem módosító sugárszámítás | Három tiszta hibareprodukció, majd 29 natív kontroll/négy sugárteszt, külön sanitizer és kontrollált Keleseth. Töltetes sugármódosító vagy hiányzó adat Unknown; nem teljes Shadow-rotáció vagy friss támadófelderítés. |
| Csatornázott földi AoE | Blizzard, Rain of Fire, Volley és Hurricane közös natív rang-/saját aktuális földi effektuskezelése; map/caster/phase és érvényes geometria; kötött megszakítás | 23 natív/23 célzott sanitizeres eset és kontrollált Keleseth normal. A másik három kasztnál az eredeti cast és a típusos megszakítás igazolt, teljes automatikus harci rotáció nincs. A Mind Sear külön célpontközpontú adaptert használ; teljes rotáció/felderítés/kapacitás még nincs. |
| Tervezett manaigény | Opcionális, explicit cast-/aurapéldány-/fenntartásiidő-terv összköltsége és maradékmanája a pull-readinessben | Túlcsordulás, hiányzó/speciális adat és spellelnevezési kettőzés védett; a natív teljesítmény-/cooldown-kapuk megmaradnak. Termékkódbeli workload-provider és tartós DPS/HPS-/mana-modell még nincs. |
| Spellidő és periódusköltség | GCD, castfoglaltság, csatorna-/idézési idő és általános másodpercenkénti auraköltség a readiness-adatban; túlcsordulás helyett Unknown | Natív Evocation-csatorna és Gargoyle-runicdrain, plusz DG/Tide/MD/Tricks regresszió. Health Funnel külön költségadaptere és a teljes tartós kapacitás még hiányzik. |
| Spell-erőforrásigény | Külön pillanatnyi és aktuális kedvezmények nélküli natív castköltség a readiness-adatban; a felárak megmaradnak | Öt új szintetikus szerződés, 10 kaszt és az eredeti Power Infusion aurájának megfigyelése ellenőrzött. Ez nem tartós DPS/HPS-, regeneráció- vagy mana-kapacitásmodell. |
| Harci spelladatok | Tényleges aktív, megtanult támadó/gyógyító/erőforrás-spellgyökerek korlátos megfigyelése; ismert legmagasabb rang, natív cast/cooldown/power és item/form tények | Tíz kaszt eredeti ranglánca, négy periodikus/absorb/mana-gyökér és 58 szintetikus szerződés ellenőrzött. 64 általános tény, 4096 spellbook-bejegyzés korlát; részhalmaz, nem teljes repertoár vagy DPS/HPS-kapacitás. |
| Szervezés és RDF | Aszinkron tartós futás/foglalás, natív group/LFG, proposal, érkezés, instance-tulajdon és visszavonható vezérlés | Natív tesztekben működő részfolyamatok. A random kérésépítő és discovery→planner→beadás kódút bekötve, beadás előtt pontos csapatforráshoz kötve; hiányzó kapacitás/csapatlefedettség és Declared profilok miatt még nem indul valódi automatikus futás. A pozitív automatikus natív ág nincs igazolva. |
| Evés, ivás, ellátás | Eredeti conjure, étel/víz/refreshment, készletmegőrzés, item-split, trade és natív használat/pihenés | Kontrollált ötfős világpróbában tényleges ellátás, heal és erőforrás-helyreállítás; a sérülési tesztbemenet külön megadott. |
| Healer pihenése saját futáson kívül | Nyugodt helyi, irányító nélküli headless dungeon-/raidcsapatban a healer a meglévő 70%-os mana-felkészülési küszöb alatt ivást kérhet | 7 natív és 7 célzott sanitizeres eset; teljes heroic UK-bosssorozat és saját RDF-regresszió. Emberi tag/irányító, harc, saját futásfoglalás, hiányzó víz és DPS/kültéri esetek védettek. |
| Egészség felkészülése saját futáson kívül | Nyugodt helyi, irányító nélküli headless instance-csapatban rendes evési igény a változatlan 90/80%-os küszöb alatt | 17 natív/17 célzott sanitizer és kontrollált heroic/RDF-regresszió igazolt. Nem teljes emberes csapat-/gear-/kapacitáskezelés vagy autonóm clear. |
| Közös gyógyítás/manasegítség | Heal, shield, healer-mana és védelem helyi map/fázis/jelenlét alapján; focus-heal és párhuzamos heal-cast felismerése | 5/10/25 fős vegyes natív kiválasztás, célzott sanitizer és ötfős világpróbák igazoltak. Nem teljes raid-HPS/taktika/admission vagy az összes régi célpontválasztó átírása. |
| Általános party-/res-célpontválasztás | Instance-ban helyi, aktuális map-/fázis-/jelenlétalapú közös kiválasztás; a spell-/aura-/corpse-predikátum előtt ellenőrzött szereplők; master/healer/tank/egyéb sorrend és natív range/LOS | Három natív 5/10/25 hibareprodukció, majd 6 natív/6 sanitizeres eset, kontrollált Keleseth és saját RDF-mozgási kontroll. Megadott holttestállapoton célpontválasztás igazolt; battle-res cast/koordináció/elfogadás hátravan. A külön tank-/snare-forrásjavítások a saját soraikban szerepelnek. |
| Mozgásakadályozott társ kiválasztása | A külön snared-target érték is helyi, aktuális instance/map/fázis/jelenlét alapján választ; a legközelebbi alkalmas társ, az önmaga kizárása és a natív LOS megmarad | Három natív 5/10/25 hibareprodukció, majd 9 natív/9 sanitizeres kiválasztási eset. A root állapot tesztbemenet; root-/Hand of Freedom-/dispel-cast vagy teljes kasztrotáció nincs ebből igazolva. |
| Halál és visszatérés | Natív halál/release, UK temetőtől gyalogos visszatérés, eredeti instance-belépés/ACK és saját futáshoz kötött jogosultság | Több kontrollált wipe-/visszatérési eset működik. Minden instance, restart, AI-csere és vegyes csapat még nincs lefedve. |
| Feltámasztás | Eredeti halál/instance és session/fázis; saját automatafutásban a natív spellből rögzített eredeti ajánlat és bizonyított sessioncsere esetén külön natív elutasító művelet; új valódi ajánlat újra elfogadható | 2 új normal/heroic életciklus-próba, majd 12 natív/12 célzott sanitizer. Hibás roster/más fázis/hiányzó mapreferencia nem töröl; natív handler, ismételt hívás hatástalan; új eredeti2006 cast/ACK/alive igazolt. Meglévő pending-trigger bekötve, önálló stale-trigger queue-replay nincs külön bizonyítva. Hiányzó/historikus/cross-map/restart és teljes manuális/vegyes életciklus hátravan. |
| Utgarde Keep | Eredeti őrpár és teljes forrásellenőrzés; őrökhöz igazított gyalogos cél; tankhoz kötött, friss teljes readinesshez és natív melee-kontaktushoz kötött feltételes nyitó művelet; változatlan forrású publikációfrissítés; forge-/boss-részmechanikák | 681 alapteszt, 21 célzott modell/jelentés-sanitizer, 2 natív/2 natív sanitizer és saját RDF-mozgási világpróba. A megadott cached Ready mellett a natív célkiválasztás működik; a friss tényleges nem Ready állapot a támadást megállítja. Pozitív natív opening, kontaktusig vezető pull-mozgás, kapacitás, teljes útvonal és clear hátravan. |
| Pit of Saron | Eredeti Ick/Tyrannus instance-/spawn-/fázisazonosítás; Overlord’s Brand veszélyes támadásainak/castjainak leállítása és tiltása | Natív normal/heroic Brand-proc, reakciómotor, aura-lejárat és célzott sanitizer igazolt. Teljes dungeon/eventlánc és minden periodikus/proc-kölcsönhatás még nincs igazolva. |
| Helyi csapatmegfigyelés | UK/Gundrak/PoS/ToC5 közös, aktuális mapon/fázisban végzett korlátos megfigyelése | Ellenőrzött közös alap, nem a négy dungeon kész mechanikakészlete. |
| Saját csapat védelme | Saját 5/10/25 fős csapatban a bot célzottan segíthet a ténylegesen megtámadott tagnak akkor is, ha ő még nincs harcban; tag/alcsoport/jogosultság egyezése kell | 2 natív UK és 4 raidmód Engine-próba; nyugodt célpont/AoE/taghiány/hibás alcsoport/visszavont jogosultság védett. A raidellenfél és tulajdonhatár tesztbemenet; nincs autonóm raidpull vagy clear. Korábbi külön ötfős World-epizód eredeti ellenfelekkel igazolt. |

## Legutóbbi elkészült és ellenőrzött lépés

**A saját automatafutás botja külön natív művelettel elutasítja a bizonyítottan elavult ajánlatot, és utána új ajánlatot fogadhat.** A korábban elkészült eredetkövetésre épül: az eredeti célpont/session/AI/halálhelyzet és a friss világoldali roster/helyi map/session tények bizonyítják a caster sessioncseréjét. Hiányzó adat, dirty roster, más fázis vagy hiányzó natív mapreferencia nem enged törlést. A natív handler előtt az aktuális vezérlés és a pontos függő caster-GUID újra ellenőrződik.

A meglévő, állandó idejű függő-ajánlat trigger a külön elutasító műveletet a normál elfogadás előtt kínálja fel. A végrehajtó kizárólag eredeti CMSG_RESURRECT_RESPONSE(status0) útján töröl; nincs közvetlen request-adatállítás, feltámasztás, teleport vagy ghost release. Az eredeti haláladat megmarad az új valódi ajánlathoz. Ismételt elutasítás nem végez új műveletet.

**681/681 alapteszt, 12/12 natív és 12/12 célzott ASan/UBSan/LSan eset sikeres.** A két új normal/heroic eset előzetesen a hiányzó typed actionnél állt meg; utána dirty/fázis/mapreferencia-védelem, natív elutasítás, holtan maradás/teleport hiánya, tényleges GCD-lejárat, új eredeti Priest2006 cast és elfogadás/ACK/alive egyaránt igazolt. A tíz korábbi halál-/ajánlat-/session-kontroll sikeres maradt.

Ezek natív typed/direct/DoSpecificAction próbák. A pending-trigger bekötése megvan, de a stale-offer automatikus queue-sorrendjét külön nem játszottuk vissza és nem injektáltuk a teljes World-próbába. A sessioncsere natív tesztbemenet, teljes hálózati reconnect nincs igazolva. Az elutasítás csak aktuális, saját irányító nélküli futásban, biztosan bizonyított régi caster-sessionre érvényes; a hiányzó/historikus/cross-map/restart és teljes általános manuális/vegyes életciklus még hátravan.

SQL nem változott, a korábbi eredeti updaterrel előkészített friss adatbázis SQL-egyezése megmaradt. A kontrollált Keleseth/party-helyreállítás és a saját RDF-megközelítés világpróbái is sikeresek. Ezek megadott kezdőpozíciót/pullt vagy szervezési policyt használnak. A teljes kapacitásbecslés, support, önálló dungeon/raid-futás nincs kész. Mind a 25 profil Declared.

A korábbi részletes ellenőrzési pontok és hibareprodukciók a [validációs nyilvántartásban](https://github.com/mortoize/mod-playerbots/blob/feature/playerbots-cooperative-pve/docs/cooperative-pve-validation.json) és a [technikai folytatási leírásban](https://github.com/mortoize/mod-playerbots/blob/feature/playerbots-cooperative-pve/docs/cooperative-pve-continuation.md) maradnak meg.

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

Azonos **1830 C++/header/SQL-fájlon öt sikeres ellenőrzés** áll rendelkezésre:

- **681/681 alapteszt**, 0 hiba, 27.475s (source-engine-foundation-20261228T174954020832).
- **12/12 natív ajánlat-/elutasítási életciklus-próba**, 0 hiba, 8.448s (source-native-encounter-debug-20261228T175218199932).
- **12/12 natív ASan/UBSan/LSan próba**, 0 hiba, 8.544s (source-native-resurrect-stale-decline-regressions-sanitized-20261228T175218980947).
- **1/1 kontrollált normal Keleseth/party-recovery**, 0 hiba, 224.265s (native-full-world-integration-20261228T175255068206).
- **1/1 saját RDF/őrcél-mozgási világpróba**, 0 hiba, 256.256s (native-full-world-integration-20261228T175803971312).

Az alap-, natív és két világpróba azonos párosított unit-test binárisra hivatkozik. A célzott sanitizer nyolc natív fordítási egységet és takarítást instrumentál; a core archívumai nem instrumentáltak. A korábbi friss teljes adatbázis eredeti updater-/Worldserver-nyugtája a saját korábbi 1828 fájlos állapotához tartozik; a jelenlegi változás SQL-t nem érint, az eredeti SQL-egyezési kapu érvényesült. Minden korábbi ellenőrzés a saját dokumentált forrásállapotára vonatkozik.

Korábbi külön ellenőrzési pontok: passzív harci működés 3 előzetes hibareprodukció/27 célzott sanitizer; mana-/stratégiaadatok 608 alapteszt, 1 natív próba az eredeti tíz kaszttal, 1+2 célzott sanitizer; vegyes 5/10/25 fős célpontválasztás 3 natív/3 sanitizer; szerepkörös felszerelés 1 natív/22 sanitizer; jelöltgyűjtés 85 célzott sanitizer. Mindegyik a saját dokumentált forrásállapotára vonatkozik. Teljes core-/világ-sanitizert nem állítunk.

A korábbi normal UK-bosssorozat 208,011 s, a healer-pihenési javítás utáni heroic 426,886 s alatt sikerült. Ezekben is megadott kezdőpozíciók/pullok voltak. Az erőforrás-felkészülés korábbi kudarcai és a javítás nélküli diagnosztikai ismétlés is megmaradtak; a konkrét ivási és evési döntési hiányt külön natív hibareprodukciók igazolták.

Saját GitHub-ág: [feature/playerbots-cooperative-pve](https://github.com/mortoize/mod-playerbots/tree/feature/playerbots-cooperative-pve). **Nincs PR, alapági merge, Release vagy éles telepítés.** A kiadás továbbra is az egész elfogadott fejlesztéshez tartozik.

A részletes bizonyítékok a munkaterület evidence könyvtárában, valamint a modul docs/cooperative-pve-validation.json, docs/cooperative-pve-provenance.json és docs/cooperative-pve-continuation.md fájljaiban vannak. A WSL és a T:-n lévő munkaterület használatban van; nincs infrastruktúra miatti leállás.
