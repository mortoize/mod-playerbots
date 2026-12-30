# Playerbots — aktuális fejlesztési riport

Frissítve 2026-12-30 14:26 UTC

**A teljes vállalt fejlesztés nincs kész.** Az önálló dungeonfutás első tényleges harca és az azt követő rendezett mozgás már működött ellenőrzött környezetben. Teljes önálló normal/heroic dungeon- vagy raid-clear még nincs igazolva. A munka folytatódik, egyetlen összetartozó fejlesztésként a Playerbots modulban.

| Terület | Elkészült és ellenőrzött | Hátralévő munka |
|---|---|---|
| Statisztika | Dungeon-/raid-/mapállapot a periodikus Playerbots-statisztikában | Teljes futási és teljesítményelfogadás |
| Szerepek, közös AI | 5/10/25 fős szerepkiosztás; több MT/OT-, célpont-, heal-, mozgás-, pihenés- és AoE-javítás | Minden vállalt mechanika és régi választó bot-only/emberes lefedettsége |
| Support képességek | Natív MD/Tricks tankra; Infest→Divine Guardian; DSac/DG-átirányítási kontrollok; Mana Tide és Innervate részfolyamatok | Teljes képességkészlet, közös beosztás, cooldown-rotáció, helyettesítés |
| Csoport és dungeonbelépés | Tartós futás/foglalás; natív ötfős group/LFG, proposal és érkezés; visszavonható vezérlés | Pozitív automatikus jelöltkapacitás/csapatlefedettség, teljes restart-/bind-/útvonalfolyamat |
| Saját botcsapatos harc | Normal UK eredeti két belépőőre legyőzve; öt túlélő saját mozgással együtt megáll a következő ellenfelek előtt | Következő trash-csoportok, forge-események, bossok, teljes normal és heroic pilot |
| Pet-AI | Védekező/passzív állás engedése saját futásban; a fő Guardian követési parancsának javítása; a fő guardian támadójának felismerése | Az idézések lejárata, pótlása és a további petek vezérlése |
| Helyreállás és lezárás | Evés/ivás, készlet/trade; halál–temető–visszafutás; öt natív kilépés és DB-ellenőrzött csoportbontás | Teljes saját clearhez kapcsolás, wipe/restart/crash elfogadás |
| Random normal/heroic | Random kérésépítés és közös szinttartományú ötfős jelöltek | Tényleges automatikus indulás, teljes 16 dungeon és nehézségeik |
| 10/25 fős raidek | 24 kezdő összeállítás, 63 boss- vagy eseményspecifikus szerepigény | Saját szervezés/belépés, végrehajtható profilok, stratégiák és teljes clear mind a 9 raidre |

## Mit tud most egy botcsapat?

Az ellenőrzött ötfős csapat a normal Utgarde Keepben saját AI-val legyőzte a két eredeti belépőőrt. A legutóbbi harc 16,556 másodpercig tartott. Mind az öten túléltek, felmentek a lépcsőn és együtt megálltak a műhely előtt. A próba 68-as RDF-belépés után előkészített 80-as warrior, priest és három Frost mage karakterrel futott.

**Önállóan végigjátszható tartalom jelenleg 0/16 dungeon és 0/9 raid.** Mind a 25 profil kezdeti állapotban van. Az automatikus indulás alapból ki van kapcsolva. A 10 és 25 fős tesztek a szerepkiosztás és a közös AI egyes döntéseit ellenőrzik. A teljes raid összeállítása, beléptetése és vezetése még hátravan.

## A műhelyharc előtti terhelésbecslés

A 20261230T141827904717 World-próbában az öt bot előtt a 125906-os Weaponsmith állt. Az aktuális felmérésben nem volt azonnali segítő. A tank páncélja 22 839 volt. A 35 másodperces összehasonlítási időszakra a vezérlő legfeljebb 15 másodpercnyi kábítással számolt. A próba itt megállt. A számított sebzés a lehetséges ütések felső becslése, tényleges életerővesztést ebben a harcban még nem mértünk.

Külön ellenőrzésben két Metalworker és egy Weaponsmith közös terhelését számoltuk ki. A 20 000 páncélos tesztkarakter számított minimuma normal módban 15 860, heroic módban 12 500 lett. A számítás elutasítja az ismétlődő forrást és az egyelőre nem támogatott Forge Mastert. A névleges támadási ütem, a gyógyítás és az ölési idő összevetése még hátravan.

Azonos forráson 1034 alapteszt, hat natív eset, ugyanaz a hat célzott sanitizeres ellenőrzéssel és egy World-próba sikerült.

## Előző mérés és szerepkiosztás

- Az RDF-szervező egy tankot, egy gyógyítót és három sebzőt keres, akiknek legalább egy közös, szint alapján elérhető dungeonjuk van. A teljes kategória és a natív belépési feltételek ellenőrzése továbbra is szükséges.
- A 9 raid 24 támogatott változatához elkészült az első csapatkiosztás ötfős alcsoportokkal. A 63 boss és esemény szerepigénye külön számolható. Razuvious 25 fős változatában két Mind Controlra képes sebzőt jelölünk ki, Valithriánál külön portálos és kint maradó gyógyítókat. A tényleges portálhasználat, a kristályok, a szerepváltások és a teljes raidre szóló alkalmasság még nincs igazolva.
- Az Infesthez rendelt Divine Guardian és az alcsoportonkénti Mana Tide feladatai váltakoznak az alkalmas botok között. A helyettesítés a korábbi feladat megfigyelt állapotától függ. A többi képesség teljes közös beosztása hátravan.
- A műhely előtti megállásnál a vezérlő öt játékost és négy járőr útvonalát vizsgálta. Az utolsó mintában már egyik Water Elemental sem volt jelen. Az útvonalat elzáró NPC-vel együtt 2 különböző ellenfelet azonosított. Az aktuális egyenes szakaszokból álló járőrút végét követő mozgást, az üldözést és a későbbi segítséghívásokat még nem fedi le.

A közös forrásváltozaton 1034 alapteszt, 16 natív eset, ugyanez a 16 eset célzott sanitizeres ellenőrzéssel és egy World-próba sikerült. A következő harcot a botok még nem kezdték meg.

## Korábbi guardian-javítás

Ha egy NPC csak a csapattárs Water Elementalját támadta, a bot korábban nem találta meg a támadót, és a futásvezérlő sem engedte a védekezést. A javítás után a bot felismeri a fő guardian tényleges támadóját. Eltérő fázis vagy visszavont vezérlés esetén a védekezéshez nem kap engedélyt.

Mind a hat 5, 10 és 25 fős normal és heroic eset átment. Ezekben a próbákban a teszt indította el a harci kapcsolatot. A célpontfelismerést és az engedélyezést ellenőriztük. A tényleges önálló mentőakció és a többi idézett lény kezelése még nyitott.

A korábbi guardian-javítás forrásverzióján 1014 alapteszt, 83 natív regresszió, két célzott sanitizeres vizsgálat (6 és 151 eset), valamint egy World-próba sikerült. A hat guardian-eset a 83 között is szerepel.

## Eljutottak-e a petek a csapattal a műhelyig?

A 20261230T105238538861 World-próba 51,135 másodperces szakaszán mindhárom Water Elemental mind a 96 mintában azonosítható volt. Egyikük sem harcolt a mintavételek idején. A kezdőpontjuktól 54,57–55,26 yardra jutottak, végül mindhárman 2,85 yardra álltak a gazdájuktól.

Egy korábbi sikeres próbában a három közül csak egy volt jelen az utolsó mintában. A másik kettő eltűnésének oka a pozíciókból nem állapítható meg. A döntéshez az aktuális idézéseket újra fel kell mérni. A napló a megérkezést igazolja az adott futásban, a követési parancs és a mozgás közötti oksági kapcsolatot nem.

A [naplóelemző](../scripts/native_pve/guardian_arrival.py) a 20261230T105238538861 és a 20261230T090750581529 World-próba könyvtárával futott. Hiányzó utolsó minta esetén a végső távolság ismeretlen marad.

## Következő játékmeneti cél

A csapatnak meg kell ítélnie, mely ellenfelek csatlakozhatnak a műhelyharcba, kibírja-e a tank a várható sebzést, és elegendő-e a gyógyítás és a kontroll. A 16 eredeti NPC közelségi aggróját, a segítséghívást és négy járőr útvonalát külön már vizsgáltuk. A futásvezérlő a kezdeti kockázatokat már együtt vizsgálja. A későbbi csatlakozók és a csapat kapacitásának összevetése még hiányzik.

## Következő feladatok

1. A járőr-/üldözési mozgás, a késleltetett/ismételt segítség és a közvetlen aggró közös, időbeli lefedése.
2. A teljes ellenfélcsoport és a sebzés/CC összekapcsolása a csapatkapacitással és a futásvezérlővel.
3. Saját következő UK-harc, majd teljes normal/heroic pilot, bossokkal és helyreállással.
4. Általános kaszt-/rotáció-/összeállítás-lefedettség és tényleges automatikus random szervezés.
5. Mind a 25 tartalom végrehajtható profiljai, 10/25 fős raidmechanikák és beosztások.
6. Teljes közös AI/support, emberes csapatok, restart/crash/wipe és nagy létszámú teljesítményelfogadás.

**Mind a 25 tartalomprofil továbbra is Declared.** A végrehajtható route-/mechanika-listák, readiness policy-k és completion definíciók még nincsenek teljes profilokba integrálva. Az autonóm funkció alapértelmezésben ki van kapcsolva.

## Nyitott hibák és a bizonyíték határa

- A korábbi egyszeri műhely előtti váratlan harc oka nincs bizonyítva. Későbbi sikeres ismétlések és két külön igazolt petjavítás nem bizonyítják ennek megoldását.
- A saját első harc próbája 68-as natív RDF-belépés után kifejezett 80-as warrior/priest/három-Frost tesztcsapatot készít elő. Ez még nem általános gear-/build-/DPS-/HPS-kapacitás vagy 80-as automatikus dungeonválasztás.
- A célzott sanitizeres ellenőrzések nem a teljes core ellenőrzései. A párosított core nyers SQL-mező igazítási problémája külön nyitott tétel.
- A korábbi komponensmérések nem a teljes fejlesztés teljesítményelfogadásai.

A korábbi modulok és a RaidCoolDowns tanulási/hivatkozási források; nem vezetünk be új kötelező modult vagy addont. A munkából nem hagytunk el vállalt területet; a készültség részleges. Feature ágban dolgozunk, nincs PR, merge, Release vagy éles telepítés.

Részletes bizonyítékok és előzmények: [állapotnapló](cooperative-pve-status-2026-12-28.md), [validáció](cooperative-pve-validation.json), [forráshivatkozások](cooperative-pve-provenance.json).
