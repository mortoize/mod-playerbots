# Playerbots — aktuális fejlesztési riport

Frissítve 2026-12-30 18:20 UTC

**A teljes vállalt fejlesztés nincs kész.** Az önálló dungeonfutás első tényleges harca és az azt követő rendezett mozgás már működött ellenőrzött környezetben. Teljes önálló normal/heroic dungeon- vagy raid-clear még nincs igazolva. A munka folytatódik, egyetlen összetartozó fejlesztésként a Playerbots modulban.

| Terület | Elkészült és ellenőrzött | Hátralévő munka |
|---|---|---|
| Statisztika | Dungeon-/raid-/mapállapot a periodikus Playerbots-statisztikában | Teljes futási és teljesítményelfogadás |
| Szerepek, közös AI | 5/10/25 fős szerepkiosztás; több MT/OT-, célpont-, heal-, mozgás-, pihenés- és AoE-javítás | Minden vállalt mechanika és régi választó bot-only/emberes lefedettsége |
| Support képességek | Natív MD/Tricks tankra; Infest→Divine Guardian; DSac/DG-átirányítási kontrollok; Mana Tide és Innervate részfolyamatok | Teljes képességkészlet, közös beosztás, cooldown-rotáció, helyettesítés |
| Csoport és dungeonbelépés | Tartós futás/foglalás; natív ötfős group/LFG, proposal és érkezés; visszavonható vezérlés | Pozitív automatikus jelöltkapacitás/csapatlefedettség, teljes restart-/bind-/útvonalfolyamat |
| Saját botcsapatos harc | Normal UK eredeti két belépőőre legyőzve; az öt túlélő önállóan legyőzte az első fegyverkovácsot | Következő trash-csoportok, forge-események, bossok, teljes normal és heroic pilot |
| Pet-AI | Védekező/passzív állás engedése saját futásban; a fő Guardian követési parancsának javítása; a fő guardian támadójának felismerése | Az idézések lejárata, pótlása és a további petek vezérlése |
| Helyreállás és lezárás | Evés/ivás, készlet/trade; halál–temető–visszafutás; öt natív kilépés és DB-ellenőrzött csoportbontás | Teljes saját clearhez kapcsolás, wipe/restart/crash elfogadás |
| Random normal/heroic | Random kérésépítés és közös szinttartományú ötfős jelöltek | Tényleges automatikus indulás, teljes 16 dungeon és nehézségeik |
| 10/25 fős raidek | 24 kezdő összeállítás, 63 boss- vagy eseményspecifikus szerepigény | Saját szervezés/belépés, végrehajtható profilok, stratégiák és teljes clear mind a 9 raidre |

## Az első műhelyharc

Az elkülönített szerverpróbán az előkészített harcos, pap és három mágus legyőzte a bejárati őröket, majd önállóan eljutott az első fegyverkovácsig. A naplóban a tank Heroic Throw képessége szerepel az elsőként harcba lépő 125906-os ellenfélre. A szerver 23 sebzési eseményt rögzített a csapattól. A harc az első kapcsolattól a halálig 9,927 másodpercig tartott. Mind az öten túlélték, a megfigyelő nem adott harci parancsot.

A változathoz tartozó 1065 alapteszt sikerült. A kilenc külön natív esetből nyolc ment át. A Forge Master közvetlen AI-támadással sebzett, de az eseményjelző nem váltott. A következő ellenőrzésben a core harcba lépési eseményét is vizsgáljuk. A próba egy előkészített normal UK-csapatra vonatkozik. A teljes kategóriára történő önálló jelentkezés és a teljes útvonal még nincs igazolva.

## Raidbejutás, közös képességek és Utgarde Keep

Azonos fordítással 1105 alapteszt, 98 elkülönített MySQL-teszt és 35 natív szerverteszt sikerült. A forrás és a tesztek azonosítói a cooperative-pve-validation.json fájlban szerepelnek.

- A raid útvonala a közeli bejárattól indul. A vezérlő tagonként naplózza a portálhasználatot, ellenőrzi az érkezést és a mentést, majd a teljesítéshez közös, korábban befejezetlen célt kér számon. Hazatéréskor minden tagnak használható Hearthstone kell. A csoport feloszlatását mentés- és adatbázis-ellenőrzés védi. A teljes 10/25 fős szerveres út még nincs igazolva.
- Kelesethnél a Frost Tomb mentése és az újraéledő csontvázak tankolása, a sárkányoknál a frontális támadás és a dühítés kezelése, Skarvald és Dalronn esetében az emberi sebzők figyelembevétele, Ingvarnál a fejsze, a frontális támadás és a látszólagos halál kapott tesztet. Több esetben a teszt biztosítja a fenyegetést, az aurát vagy a sebzést.
- Festergut és a Lich King négy nehézségi változatán a jelzés, továbbá natív Divine Guardian-végrehajtás is működött. A Guardian Spirit és a Pain Suppression kritikus tankra osztható. A Hand of Sacrifice automatikus használata még hiányzik. A Mana Tide tesztje a tényleges pulzusokat és a nettó manaváltozást méri.
- A megszakítás kiosztásához elsődleges és tartalék bot tartozik. Onyxia leszállása után külön MD és Tricks alkalom nyílhat. A kiosztást teszteltük, a teljes Onyxia-harc még hátravan.

Az első két egymást követő harcot vizsgáló műhelypróbán a 125906-os fegyverkovács és a 125894-es fémmunkás ugyanabban a harcban halt meg. A csapat 480 másodperc alatt sem indította el a következő harcot. Az új változat elveszett útvonalállapotnál újra felméri a tényleges akadályt. A szerveres ismétlés eredménye külön kerül a riportba.

## Két külön műhelyharc az Utgarde Keepben

A teljes szerverpróba 305,306 másodperc alatt sikerült. A 68-as normál RDF-belépés után előkészített 80-as csapat az őrök után a 125906-os fegyverkovácsot, majd külön harcban a 125900-as fémmunkást is legyőzte. Az első harc lezárásától a következő kontaktusig 59,939 másodperc telt el. Mind az öt karakter túlélte a harcokat, a megfigyelő nulla játékparancsot adott. Az első kovácsmester, a teljes dungeon és a 80-as automatikus RDF még ellenőrizendő.

## Harci feltámasztás, raidbelépés és a Keleseth utáni út

Az azonos forrású fordításon 1114 motorteszt, 35 natív szerverteszt és 98 adatbázisteszt ment át. A négy új Rebirth-eset lefedi a két druida közös célfoglalását, a lélek elengedését, a reagens és a cooldown ellenőrzését, az ember által elutasított ajánlatot és a tank elsőbbségét. Az elfogadás a játékos döntése marad.

A raid szervezése előtt a közös fázis, a bejárat, a megközelítés első szakasza és a visszaút feltételei is számítanak. A normál Utgarde Keepben az AI ellenőrzi a kohómesterek halálát és a sárkánycsarnok elérhető ellenfeleit. Keleseth után a páros főnökig rövid, csapatonként újraellenőrzött lépéseket tervez. A tényleges bejárás, a sárkánycsarnok önálló harcai és a teljes raid még nincsenek igazolva.

## Utgarde Keep, Onyxia és Hand of Sacrifice

A 600 másodperces első kovácsmesterpróbán az előző változatban a 125906-os ellenfél halála után egy mágus 22,9 yarddal a tank mögött maradt. Mind az öten túléltek, a cél nem teljesült. A javítás önálló, harcon kívüli felzárkózást és egyetlen azonosított segítő újraellenőrzését adja hozzá. A sárkányterem próbaútján külön felállási helyek, ismételt útvonalvizsgálat és hat másodperces megfigyelés előzi meg az elszigetelt sárkány elleni támadást. A teljes bejárás még nincs igazolva.

Az új fordításon 1128 motorteszt, 98 adatbázisteszt és 39 natív teszt sikerült. Az első natív indításnál hiányzó 61988-as szerveroldali sort a párosított core eredeti spell_dbc adataiból pótoltuk a tesztadatbázisban. A négy új Hand of Sacrifice-próba lefedi az utolsó átirányított találatot, a már védett paladint, az emberi tankot, egy új aura megőrzését és a Guardian Spirit elsőbbségét. Az Onyxia-mérések a 10 és 25 fős csapat terhelését, valamint a pillanatnyi célpontadatokat értékelik. A teljes harc teljesíthetősége még nyitott. A szokásos statisztikában megjelenik a térkép és terület neve, a nehézség, a létszámkorlát és a helyszínenkénti aktivitás.

## Ötfős és raidcsapatok

A normal és heroic RDF-jelölteknél a szint mellett számít a szerver saját felszerelésszintje, a frakció, a vezető nehézsége és a közös hozzáférés. A jogosultságot és az adott öt karakter képességeit külön értékeljük. A teljes kategóriára még hiányoznak a mért harci követelmények.

Naxxramas 25-ben az összeállítás két Mind Controlt ismerő sebzőnek tart fenn helyet. A Mana Tide-ot ismerő gyógyítók lehetőség szerint külön alcsoportba kerülnek. A Divine Guardian végrehajtója közvetlenül a használat előtt ellenőrzi a csapatot, a hatótávot és a már meglévő védelmet. Ha minden kijelölt játékoson legalább 20%-os védelem marad a becsapódásig és azon túl, nem használ újabb képességet.

Az első műhelyharc előtt a tank, a pap és a három mágus aktuális állapotával számolunk. Az első gyógyításig beérkező sebzés és a harc utáni életerőtartalék külön feltétel. A 16:12 UTC-kor indított szerverpróbán az őrpár után 240 másodperc alatt sem indult új harc. A járőr elkülönülésekor a csapat becsült harci ideje 15,36 másodperc volt, de a tank nem tudott biztonságosan közelebb menni.

A korábbi közös forrásváltozaton 1056 alapteszt és öt natív Infest-, Divine Guardian- és Divine Sacrifice-eset sikerült. Az öt natív eset a célzott memóriaellenőrzéssel is átment. A teljes dungeon és raid befejezését ezek a tesztek nem igazolják.

## Mit tud most egy botcsapat?

Az ellenőrzött ötfős csapat a normal Utgarde Keepben saját AI-val legyőzte a két eredeti belépőőrt. A 14:18 UTC-kor indított próba harca 16,556 másodpercig tartott. Mind az öten túléltek, felmentek a lépcsőn és együtt megálltak a műhely előtt. A próba 68-as RDF-belépés után előkészített 80-as warrior, priest és három Frost mage karakterrel futott.

**Önállóan végigjátszható tartalom jelenleg 0/16 dungeon és 0/9 raid.** Mind a 25 profil kezdeti állapotban van. Az automatikus indulás alapból ki van kapcsolva. A 10 és 25 fős tesztek a szerepkiosztás és a közös AI egyes döntéseit ellenőrzik. A teljes raid összeállítása, beléptetése és vezetése még hátravan.

## A műhelyharc előtti terhelésbecslés

A 20261230T141827904717 World-próbában az öt bot előtt a 125906-os Weaponsmith állt. Az aktuális felmérésben nem volt azonnali segítő. A tank páncélja 22 839 volt. A 35 másodperces összehasonlítási időszakra a vezérlő legfeljebb 15 másodpercnyi kábítással számolt. A próba itt megállt. A számított sebzés a lehetséges ütések felső becslése, tényleges életerővesztést ebben a harcban még nem mértünk.

Külön ellenőrzésben két Metalworker és egy Weaponsmith közös terhelését számoltuk ki. A 20 000 páncélos tesztkarakter számított minimuma normal módban 15 860, heroic módban 12 500 lett. A számítás elutasítja az ismétlődő forrást és az egyelőre nem támogatott Forge Mastert. A névleges támadási ütemet, a gyógyítást és az ölési időt az újabb futásban már összevetettük.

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
