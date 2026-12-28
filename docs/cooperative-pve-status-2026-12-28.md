# Playerbots fejlesztési állapotjelentés

### Újabb ellenőrzött AI-javítás — 2026-12-28 03:48 UTC

A saját futásban várakozó bot most már akkor is megkezdheti a célzott védekezést, ha ő maga még nincs natív harcban, de a jelenlegi saját csapat tagja ténylegesen harcol az adott ellenféllel. Az ellenfél kiválasztása önmagában nem elég; aktuális csapat-/vezérlési jogosultság és natív combat/threat bizonyíték kell. A csendes célpont, eltérő fázis, visszavont jogosultság és területre ható nyitóvarázslat továbbra is tiltott.

Eredmény: 600 alapteszt sikeres; két normal/heroic natív próba sikeres a normál Engine által indított tényleges melee-támadással; négy fordítási egység és takarítás ASan/UBSan/LSan ellenőrzése is sikeres. A natív próba kontrollált öt szereplőt és tulajdonosi bemeneteket használ, és nem teljes csapatharc-/kapacitás-/clear-bizonyíték. A teljes fejlesztés továbbra is folyamatban van.

## Legfrissebb fejlesztési frissítés — 2026-12-28 03:32 UTC

A korlátos automatikus jelöltfelmérés első világoldali bekötése elkészült és ellenőrzött. Meglévő futás adatlekérését nem írja felül, külön figyeli a natív foglaltságot, és a hiányzó harci alkalmasság továbbra is Unknown. A gyűjtő kizárólag Ready profilnál indulhat; mind a25 profil továbbra is Declared. Teljes automatikus futásindítás, kapacitásértékelés és önálló dungeon/raid-clear még nincs.

Legfrissebb teljes ellenőrzés: **600/600 alapteszt, 0 hiba, 26,907 másodperc**. Célzott ASan/UBSan/LSan: **85/85 teszt, 0 hiba, 6,374 másodperc**, hét fordítási egység és a teszttakarítás instrumentálva; az eredeti core archívumai nem. A Ready-profilos világoldali ág fordított, a komponensei teszteltek; teljes készprofillal futó automatikus szervezést ez még nem igazol.

A Brand-védelem felkerült a feature ágra: 9c51f41b5a31c5fcc5dbaf801ee12185621ef692. A lentebbi részletes állapotfelvétel és történeti kiegészítések a hozzájuk írt időpontra vonatkoznak.

Állapotfelvétel: 2026-12-28, 02:59 UTC. A fejlesztés folytatódik.

## Hol tartunk?

**A teljes vállalt fejlesztés még nincs kész.** Sok közös alap és több ténylegesen működő, natív játékmenettel ellenőrzött rész már elkészült. Jelenleg azonban még nincs olyan kész rendszer, amely önállóan összeállít egy csapatot, bejelentkezik random normal/heroic dungeonre, majd azt elejétől végéig végigviszi; a teljesen önálló 10/25 fős raid sem működik még.

A legfontosabb hiány: a meglévő szervezési, RDF-, szerepkiosztási és AI-komponensek még nem alkotnak teljes, automatikusan induló és sikeresen végződő játékmeneti folyamatot. A következő nagy feladat ezek összekötése, a tényleges harci alkalmasság vizsgálata és a teljes útvonalak/mechanikák megvalósítása.

Minden módosítás a Playerbots modulban készül, egyetlen összetartozó fejlesztésként. Nincs új kötelező modul vagy addon. A RaidCoolDowns és a vizsgált külső megoldások tanulási és hivatkozási források.

## Mi készült el, és meddig bizonyított?

| Terület | Elkészült rész | Ellenőrzési határ |
|---|---|---|
| Periodikus statisztika | Dungeon/raid- és aktivitásadatok bekötése a meglévő botnaplózásba, frissesség és szereplőazonosság kezelése | Az alap és az ellenőrzések megvannak; a teljes üzemeltetési/performance-elfogadás még hátravan. |
| Közös AI-vezérlés | Kiosztott feladatok, erőforrás- és cooldown-foglalások, kézi/vészhelyzeti végrehajtás, elavult feladatok visszavonása | Működő és tesztelt alap; minden képesség minden helyzetére még nincs bizonyíték. |
| Support | Tankra célzott MD/Tricks nyitások; natív Infest által indított Divine Guardian; healerigényhez kötött Mana Tide és Innervate | Több eredeti cast-, aura-, proc- és totemfolyamat ellenőrzött. Az összes vállalt képesség és raidbeosztás még nincs végigellenőrizve. |
| Csapatösszeállítás | 5/10/25 fős szerep- és képességalapú összeállítási tervező, alcsoportkiosztás, tényleges aktív build megfigyelése | Megadott, alkalmasnak minősített jelöltekből működik. Az automatikus jelöltgyűjtő és a valós harci alkalmasság teljes értékelése még hiányzik. |
| Szervezés és RDF | Aszinkron tartós futás/foglalás, natív group- és LFG-műveletek, proposal/átadás/érkezés és instance-tulajdon ellenőrzése | Elkülönített natív tesztekben működő részfolyamatok. Éles termékkódból még nincs teljes automatikus futásindítás. |
| Evés, ivás és ellátás | Valódi conjure, étel/víz/refreshment, készletmegőrzés, eredeti item-split és trade, tényleges itemhasználat és pihenés | Ötfős kontrollált natív AI-jelenetben igazolt ellátás, heal és erőforrás-helyreállítás; nincs hozzá mesterséges mana/HP-visszatöltés. A teljes általános és vegyes csapatos kezelés még nem kész. |
| Halál és visszatérés | Natív halál/release, UK temetőtől gyalogos visszajutás, eredeti instance-belépés/ACK, saját futáshoz kötött jogosultság | Több kontrollált teljes csapatos wipe/visszatérési eset működik. Minden instance, újraindítás, AI-csere és vegyes csapat még nincs lefedve. |
| Feltámasztás | Aktuális csapat- és fázisellenőrzés, a tényleges elfogadó dispatch előtti újraellenőrzés | Natív human/headless esetek ellenőrzöttek. Régi ajánlatok eredetének, másik mapről érkező és tartósan beragadt ajánlatoknak a teljes kezelése hátravan. |
| Utgarde Keep | Kezdeti közös gyalogos megközelítés, forge-sorrend és natív állapotmegfigyelés, Frost Tomb kiszabadítás, Smash/Dark Smash kitérés és visszaállás | Normal/heroic mechanikai résztesztek működnek; teljes önálló UK-clear még nincs. |
| Pit of Saron | Eredeti Ick/Tyrannus-azonosítás; névfüggetlen, instance/spawn/fázis/threat alapú ellenőrzések | Eredeti normal/heroic boss- és instance-scripteken ellenőrzött; teljes RP/vehicle/event lánc és bossfight még nincs. |
| Közeli csapattagok megfigyelése | UK/Gundrak/PoS/ToC5 közös, aktuális mapon és fázisban végzett, korlátos megfigyelés | A közös megoldás fordított és ellenőrzött; ez önmagában nem jelenti e dungeonök teljes mechanikáinak készségét. |

## Mi van éppen ellenőrzés alatt?

A Tyrannus-féle **Overlord’s Brand** AI-kezelése:

- Az eredeti Smite ténylegesen sebzi a tankot is, az eredeti Flash Heal ténylegesen gyógyítja Tyrannust az eredeti procokon keresztül. Ez a kontroll megmutatja a kezelendő játékszabályt.
- Az új AI-védelem a tényleges, aktuális Tyrannustól származó aurát követi; a saját threat megszűnése nem kapcsolja ki.
- A reakciómotor megszakítja a veszélyes folyó castot és az automatikus támadást.
- Brand alatt tiltja az új automatikus sebző/gyógyító műveleteket, miközben a vizsgált mitigáció és mozgás engedélyezett marad.
- Az eredeti auraidő lejárta után visszatér a normál engedélyezés. Egy érvénytelen kézi engedély nem kerüli meg az ellenőrzést.

**Mindkét natív normal/heroic teszt sikerült.** A célzott memóriabiztonsági ellenőrzés most fut. A periodikus Brand-hatások tényleges végrehajtása és az összes glyph/proc-kölcsönhatás még nem bizonyított. Ez a módosítás az állapotfelvételkor még nincs commitolva/pusholva.

## Mi van hátra a teljes vállalásból?

1. **Automatikus indulás:** termékkódból működő jelöltgyűjtés és ütemezés; alkalmas tartalom választása; csapatalakítás és futásindítás. Az eddigi komponensek összekötése teljes folyamattá.
2. **Tényleges alkalmasság:** felszerelés, talent/build, tank/heal/DPS-teljesítmény, szükséges képességek és mechanikai munkakörök vizsgálata az adott dungeon/raid nehézségéhez. A szerepcímke vagy egy nyers statisztika önmagában nem elég.
3. **Random normal és heroic teljes életciklus:** sor/proposal/utazás után harc, wipe-kezelés, pótlás, folytatás, befejezés, jutalom, kilépés és következő futás. A legitim heroic lockout és új instance-bind kezelése is része.
4. **Mind a 16 dungeon:** teljes útvonal, trash, pull, veszélyek, bossok, eventek, elakadások és sikeres befejezés. A jelenlegi UK/PoS-részek nem jelentenek kész dungeon-clear képességet.
5. **Mind a 9 raid, 10/25 fő:** teljes csapat- és alcsoportkezelés, encounterenkénti szerepek, mozgások, stratégiák, váltások, eventek és teljesítési feltételek. A 63 boss/event adapter teljes kivitelezése és ellenőrzése hátravan.
6. **A teljes support és utility kör:** a terv 53 képességcsaládjának és 13 utility területének tényleges végrehajtása, kiosztása, rotációja, konfliktuskezelése és ellenőrzése. A DSac/DG/Tide/MD/Tricks/Innervate eddigi bizonyítékait is ki kell terjeszteni a vállalt környezetekre.
7. **Bot-only és emberrel közös játék:** emberi döntések tiszteletben tartása, vezető/vezérlés változása, újracsatlakozás, AI-csere, újraindítás, régi feltámasztási ajánlatok és félbeszakadt műveletek rendezése.
8. **Teljes elfogadási ellenőrzés:** sikeres teljes dungeon- és raidfutások, hibás és megszakított helyzetek, párhuzamos csapatok, idő- és erőforráskeretek, naplózás és teljesítmény.
9. **Véglegesítés:** dokumentáció és forráshivatkozások, kész fejlesztés felhasználói elfogadása, majd az érvényes repository-szabályok szerinti integráció és verziózott kiadás.

## A tartalomkatalógus tényleges állapota

A gépi katalógusban **25 profil van: 16 dungeon és 9 raid; mind a 25 `Declared`.** Jelenleg egyikben sincs kitöltött végrehajtható route/mechanika-lista, readiness policy vagy completion definíció. Vannak már külön C++-ban működő megfigyelők és részmechanikák, de ezek még nincsenek teljes, kész profilokká integrálva. Az autonóm funkció alapértelmezésben ki van kapcsolva.

Ezért félrevezető lenne készültségi százalékot mondani: a katalógusok, tesztesetek és alapkomponensek száma nem méri a ténylegesen végigjátszható tartalmat.

## Ellenőrzési és Git-állapot

- Legfrissebb teljes párosított build: sikeres; **591 alapteszt, 0 hiba**, 27,419 másodperc. Ezek nem 591 teljes dungeon/raid-futást jelentenek.
- Legfrissebb natív Brand-ellenőrzés: **2/2 sikeres**, 6,427 másodperc; normal és heroic, kontrollált szereplőkkel és bemenetekkel.
- A natív játékmeneti ellenőrzések privát adatbázison/in-process környezetben futnak. A teljes játékbeli, több encounteres elfogadást még nem helyettesítik.
- Saját GitHub-ág: `feature/playerbots-cooperative-pve`. Legutóbbi felküldött commit az állapotfelvételkor: `f7ef990df6ae24c865b9baa79bc2fb5c2ef1fd0e`.
- A Brand-módosítás még munkapéldányban van; sikeres végellenőrzés után felkerül erre az ágra.
- Nincs PR, alapági merge, Release vagy éles telepítés. A fejlesztés továbbra is egy csomag.
- A WSL-környezet és a T:-n lévő munkaterület használatban van; jelenleg nincs infrastruktúra miatti leállás.

Bizonyítékok az aktuális ellenőrzéshez: `source-engine-foundation-20261228T025616818025/validation/receipt.json` és `source-native-encounter-debug-20261228T025816168581/validation/receipt.json` a munkaterület `evidence` könyvtárában. A korábbi ellenőrzések és határaik a modul `docs/cooperative-pve-validation.json` és `docs/cooperative-pve-continuation.md` fájljaiban szerepelnek.

### Frissítés: Brand memóriabiztonsági ellenőrzés

A célzott ASan/UBSan/LSan futás is sikeres: 2/2 natív teszt, 0 hiba, 6,560 másodperc. Nyolc módosított/érintett fordítási egység és a teszttakarítás instrumentált; az eredeti core archívumai nem. A teljes fejlesztés továbbra is befejezetlen.

### Kiegészítés: korábbi teljes UK-bossharcok

A korábbi forrásállapoton ugyanaz az ötfős, 80-as szintű, a tesztben felszerelt és képzett natív botcsapat az összes UK-encountert legyőzte normalon és heroicon is: Keleseth; Skarvald/Dalronn; Ingvar. A kezdőpozíciókat és a pullokat a teszt adta, az ezt követő harcot és boss-scriptet a normál World/Player/AI-frissítések hajtották. Ez történetileg sikeres teljes bossharc-bizonyíték, és nem teljes önálló útvonal/clear vagy általános kapacitásigazolás. A két sikeres futás: native-full-world-integration-20261227T010644329218 és native-full-world-integration-20261227T010644575575; forrásuk: source-engine-foundation-20261227T010340472231. Az aktuális forrásállapothoz ezeket külön újra kell ellenőrizni.
