# Playerbots fejlesztési állapot — 2026-12-28 05:24 UTC

**A teljes vállalt fejlesztés még nincs kész. A fejlesztés folytatódik.**

Működő és ellenőrzött közös alapok, valamint több valódi natív harci/mechanikai rész már elkészült. Még nincs teljesen önálló random normal/heroic dungeon-életciklus vagy 10/25 fős raid-clear. A mostani munka a meglévő komponensek összekötése és a tényleges játékmeneti hiányok feltárása.

Minden változtatás a Playerbots modulban készül, egyetlen összetartozó fejlesztésként. Nincs új kötelező modul vagy addon. A RaidCoolDowns és a vizsgált külső megoldások tanulási és hivatkozási források.

## Mi van készen, és meddig bizonyított?

| Terület | Elkészült rész | Bizonyítás és határ |
|---|---|---|
| Periodikus statisztika | Dungeon-/raid- és aktivitásadatok a meglévő botnaplózásban; frissesség és szereplőazonosság | Az alap és ellenőrzései megvannak; a teljes üzemi/performance-elfogadás hátravan. |
| Közös AI-vezérlés | Kiosztott feladatok, erőforrás- és cooldown-foglalások, kézi/vészhelyzeti végrehajtás, elavult feladatok visszavonása | Ellenőrzött alap; az összes vállalt képesség és játékszituáció még nincs lefedve. |
| Support | Tankra célzott MD/Tricks; natív Infest által indított Divine Guardian; healerigényhez kötött Mana Tide és Innervate | Több eredeti cast-, aura-, proc- és totemfolyamat igazolt. A teljes supportkör, rotáció és raidbeosztás hátravan. |
| Csapatösszeállítás | 5/10/25 fős szerep- és képességalapú tervező, alcsoportok, aktív build megfigyelése | Megadott, alkalmasnak minősített jelöltekből működik. A teljes natív futásvezérlés jelenleg öt főre épül; a 10/25 fő még nem kész. |
| Jelöltfelmérés | Korlátos világoldali gyűjtés; mapoldali foglaltság/readiness; élő futás lekérésének védelme | Komponenstesztekkel és célzott sanitizerrel ellenőrzött. Csak Ready profilhoz indulhat; ilyen kész profil még nincs. A hiányzó harci kapacitás Unknown marad. |
| Szervezés és RDF | Aszinkron tartós futás/foglalás, natív group/LFG, proposal, átadás, érkezés, instance-tulajdon és visszavonható vezérlés | Elkülönített natív tesztekben működő részfolyamatok. Még nincs teljes automatikus termékkódos futásindítás. |
| Evés, ivás, ellátás | Eredeti conjure, étel/víz/refreshment, készletmegőrzés, item-split, trade és natív használat/pihenés | Kontrollált ötfős világpróbában tényleges ellátás, heal és erőforrás-helyreállítás; nincs mesterséges HP-/mana-visszatöltés. A sérülési bemenet a tesztben megadott. |
| Halál és visszatérés | Natív halál/release, UK temetőtől gyalogos visszatérés, eredeti instance-belépés/ACK, saját futáshoz kötött jogosultság | Több kontrollált wipe-/visszatérési eset működik. Minden instance, restart, AI-csere és vegyes csapat még nincs lefedve. |
| Feltámasztás | Aktuális csapat-/fázisellenőrzés és közvetlenül a natív elfogadás előtti újraellenőrzés | Natív human/headless esetek igazoltak. Régi és másik mapről származó ajánlatok teljes rendezése hátravan. |
| Utgarde Keep | Kezdeti közös gyalogos megközelítés, forge-sorrend és natív állapot, Frost Tomb-kiszabadítás, Smash/Dark Smash kitérés | Normal/heroic részmechanikák igazoltak. Korábbi forráson az összes boss teljes harca is sikerült, a teszt által megadott kezdőpozíciókkal és pullokkal. Teljes önálló útvonal/clear még nincs. |
| Pit of Saron | Eredeti Ick/Tyrannus instance-/spawn-/fázisazonosítás; Overlord’s Brand veszélyes támadásainak/castjainak leállítása és tiltása | Eredeti normal/heroic scripten igazolt Brand-proc, reakciómotor, aura-lejárat és célzott sanitizer. A teljes dungeon/eventlánc és minden periodikus/proc-kölcsönhatás még nincs igazolva. |
| Helyi csapatmegfigyelés | UK/Gundrak/PoS/ToC5 közös, aktuális mapon/fázisban végzett korlátos megfigyelése | Ellenőrzött közös alap, nem a négy dungeon kész mechanikakészlete. |
| Saját csapat védelme | Várakozó saját bot célzottan segíthet a valóban megtámadott csapatnak akkor is, ha ő még nincs harcban | Két normal/heroic natív esetben az Engine tényleges melee-t indított; visszavont jogosultság, csendes célpont és területi nyitás tiltott. Egy teljes kontrollált, két eredeti ellenféllel vívott harci epizód és utána a szerep szerinti HP-/manaállapot is sikeres; autonóm kezdeti pull és teljes dungeon-clear még nincs. |

## Legutóbbi elkészült és ellenőrzött lépés

**A saját RDF-csapat teljes kontrollált ellenfélcsoportot zárt le, és utána elérte a vizsgált erőforrásküszöböket.** A 68-as, 1 tank/1 healer/3 DPS csapat natív buffolást, conjure/trade-ellátást és HP-/manafelkészülést végzett. A harcban ténylegesen részt vevő két eredeti UK-őr (spawn 126047 és 126048) egyaránt meghalt; mind az öt bot túlélte a harcot és kilépett belőle. A fenyegetést elvesztett mágus visszakapcsolódott, mindhárom mágus valóban sebzett.

A harc után 6,031 másodperc alatt teljesültek a megfigyelt szerepküszöbök: tank/healer HP 90%, DPS HP 80%, healer mana 70%, caster DPS mana 40%. Ez nem teljes HP-/mana-visszatöltés vagy pull-engedély. A tank HP-ja 13271-ről 13687/15164-re, a priest manája 8682-ről 9118/10071-re nőtt natív játékmenetben.

A teljes világpróba 166,491 másodperc alatt sikerült; a privát szolgáltatások rendben leálltak. A kezdőfelszerelés a modul eredeti 68-as PlayerbotFactory-jának megadott bemenete, naplózott tárgyakkal. Az ellenfél kezdő támadása és az egyik mágus combat-stopja kontrollált bemenet. A harc és az utána mért szakasz során a teszt nem adott támadást/castot/sebzést/gyógyítást/erőforrást a botok helyett.

Ez a különálló harci próba nem ad mesterséges sérülést a felkészüléshez. A korábbi sérülési/manaesési stresszteszt változatlanul megmaradt: egy korábbi állapoton sikerült, a későbbi felszereléses kontrollban nyolc kör helyreállítása mellett a priest manája 66% fölött maradt, így ott a 65%-os tesztfeltétel nem teljesült. A sikertelen kontrollt megőriztük; nem minősítettük harci AI-hibának.

A Fortitude után keletkező új HP-hiány termékkódos kezelése már a 17d4142 commitban felkerült a feature ágra. A mostani teljes harci epizódot és harc utáni állapotot vizsgáló bővítés ellenőrzése is sikeres.

A következő hiány továbbra is az autonóm kezdeti pull és annak tényleges alkalmassági feltételei, majd a teljes útvonal/futás-életciklus. Teljes önálló dungeon/raid-clear még nincs.

## Mi van hátra a teljes vállalásból?

1. **Teljes automatikus indulás:** tartalomválasztás, valós alkalmasság, kész jelöltkészlet, csapatalakítás és futásindítás összekötése termékkódban.
2. **Tényleges harci kapacitás:** felszerelés, aktív talent/build, tank/heal/DPS-teljesítmény, szükséges képességek és mechanikai munkakörök tartalomhoz/nehezséghez kötött értékelése. A szerepcímke vagy nyers stat önmagában nem elég.
3. **Random normal/heroic teljes életciklus:** sor/proposal/utazás, harc, wipe, pótlás, folytatás, befejezés, jutalom, kilépés és következő futás; legitim heroic lockout és bind kezelése.
4. **Mind a 16 dungeon:** teljes útvonal, trash/pull, veszélyek, bossok, eventek, elakadások és sikeres befejezés.
5. **Mind a 9 raid, 10/25 fő:** teljes futás- és alcsoportvezérlés; encounterenkénti szerepek, mozgások, stratégiák, váltások, eventek és befejezés. A terv 63 boss/event adapterének teljes kivitelezése és ellenőrzése hátravan.
6. **Teljes support és utility:** a terv 53 képességcsaládja és 13 utility területe; kiosztás, rotáció, konfliktuskezelés és tényleges végrehajtás. A már igazolt képességeket is ki kell terjeszteni a vállalt környezetekre.
7. **Bot-only és emberrel közös játék:** emberi döntések tiszteletben tartása, vezető/vezérlés változása, újracsatlakozás, AI-csere/restart, régi feltámasztások és félbeszakadt műveletek rendezése.
8. **Teljes elfogadási ellenőrzés:** sikeres teljes dungeon-/raidfutások, hibák/megszakítások, párhuzamos csapatok, erőforráskeretek és teljesítmény.
9. **Véglegesítés:** dokumentáció/forráshivatkozások, kész fejlesztés felhasználói elfogadása, majd a közös repository-szabályok szerinti integráció és verziózott kiadás.

## A tartalomkatalógus tényleges állapota

**25 profil: 16 dungeon és 9 raid; mind a 25 Declared.** Egyikben sincs kitöltött végrehajtható route/mechanika-lista, readiness policy vagy completion definíció. Vannak külön C++-ban működő megfigyelők és részmechanikák, de teljes Ready profillá még nincsenek integrálva. Az autonóm funkció alapértelmezésben ki van kapcsolva.

Készültségi százalékot nem adunk: a katalógusok és alaptesztek száma nem méri a ténylegesen végigjátszható tartalmat.

## Ellenőrzött állapot és Git

A legfrissebb azonos forrásállapoton 600 alapteszt, 30 natív regresszió és 1 teljes világpróba sikeres. A lentebbi célzott sanitizereredmények a saját korábbi ellenőrzési pontjaikra vonatkoznak; teljes világra kiterjedő sanitizereredményt nem állítunk.

- Legutóbbi lezárt alapellenőrzés: **600/600 teszt, 0 hiba, 28,191 másodperc** (source-engine-foundation-20261228T051423448252). Ez nem 600 teljes dungeon-/raidfutás.
- Buff utáni új étkezési igény: **1/1 natív**, és **1/1 célzott ASan/UBSan/LSan**, nyolc fordítási egység és takarítás instrumentált; az eredeti core archívumai nem (045126911304,045212380533).
- Saját csapat védelme: **2/2 natív normal/heroic teszt**; célzott ASan/UBSan/LSan **2/2**, négy fordítási egység és takarítás instrumentált, az eredeti core archívumai nem (034527038043,034603595887).
- Jelöltfelmérés: célzott ASan/UBSan/LSan **85/85**, hét fordítási egység és takarítás instrumentált (033026532396).
- Tyrannus Brand: **2/2 natív**, és **2/2 célzott sanitizer**, nyolc fordítási egység és takarítás instrumentált (025816168581,025903961304).
- Saját RDF-csapat kontrollált védekező harca: **1/1 teljes világpróba, 0 hiba, 166,491 másodperc** (native-full-world-integration-20261228T051643127857), azonos natív binárissal és 1815 C++/header/SQL-fájllal.
- A natív játékmeneti ellenőrzések privát adatbázison/in-process környezetben futnak. A teljes játékbeli elfogadást még nem helyettesítik.
- Saját GitHub-ág: **feature/playerbots-cooperative-pve**. A kód és a commitelőzmény a [feature ágon](https://github.com/mortoize/mod-playerbots/tree/feature/playerbots-cooperative-pve) követhető.
- A HP-helyreállítási javítás a 17d4142 commitban felkerült a feature ágra. A teljes kontrollált harci epizód és postcombat-ellenőrzés is sikeres; dokumentált bővítése a feature ágon követhető.
- Nincs PR, alapági merge, Release vagy éles telepítés. A fejlesztés egy csomag.
- A WSL és a T:-n lévő munkaterület használatban van; nincs infrastruktúra miatti leállás.

Korábbi teljes UK-bossharcok: native-full-world-integration-20261227T010644329218 (normal) és native-full-world-integration-20261227T010644575575 (heroic), forrás: source-engine-foundation-20261227T010340472231. Ugyanaz a tesztben felszerelt/képzett 80-as 1/1/3 csapat győzte le az összes encountert; a kezdőpozíciókat és pullokat a teszt adta. Az aktuális forráson külön újraellenőrzés kell.

A részletes bizonyítékok a munkaterület evidence könyvtárában, a modul docs/cooperative-pve-validation.json és docs/cooperative-pve-continuation.md fájljaiban találhatók.
