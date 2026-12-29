# Playerbots fejlesztési állapot — 2026-12-29 23:32 UTC

**A teljes vállalt fejlesztés még nincs kész. Az első saját UK-őrpárharc már igazolt; a munka folytatódik.** Egyetlen összetartozó fejlesztés készül a Playerbots modulban. Nincs új kötelező modul vagy addon; a RaidCoolDowns és a vizsgált külső megoldások tanulási és hivatkozási források.

## Hol tartunk most?

**Egy előkészített ötfős botcsapat saját mozgással megközelítette, megtámadta és legyőzte a normal UK eredeti két belépőőrét.** Mind az öt bot túlélte a 16,727 másodperces küzdelmet. A három mage 6, 6 és 4 tényleges sebzési eseménnyel szerepel a natív csomagfolyamban. A két eredeti spawn: 126047 és 126048.

A megfigyelő nem adott mozgást, támadást, castot, sebzést, gyógyítást, harci/threat-engedélyt vagy harc közbeni erőforrás-visszatöltést. A tank feladata saját célponthoz és visszavonható csoport-/vezérlési jogosultsághoz kötött. A harc a rendes natív AI-val zajlott.

**A bizonyíték határa:** a próba 68-as natív RDF-belépés után kifejezett harc előtti tesztbemenetként készít elő egy 80-as warrior/priest/három-Frost-mage csapatot. Megtartja az eredeti vezérlési jogosultságot és azonos buildnél az aktív stratégiákat. Ez még nem igazolt 80-as random dungeonválasztás, termékkódos karakterfejlesztés, általános csapatkapacitás, önálló heroic clear vagy teljes dungeon-/raid-clear.

A külön RDF-lezárási regresszió is sikeres: öt valódi instance-kilépés, natív csoportfeloszlatás és adatbázissal ellenőrzött foglalásfelszabadítás történt. Ebben a próbában a bossállapot és a FinishDungeon tesztbemenet; ez nem bossölési bizonyíték.

## Mi van készen, és mi részleges?

| Terület | Elkészült és ellenőrzött | Még szükséges |
|---|---|---|
| Statisztika | Dungeon-/raid-/mapállapot bekötése a periodikus Playerbots-statisztikába | Teljes futási és teljesítményelfogadás |
| Szerepek, közös AI | 5/10/25 fős szerepkiosztás; több közös MT/OT-, célpont-, heal-, mozgás-, pihenés- és AoE-javítás | Minden régi választó és mechanika teljes bot-only/emberes lefedettsége |
| Support | Natív MD/Tricks tankra; Infest→Divine Guardian; DSac/DG-átirányítási kontrollok; Mana Tide és Innervate részfolyamatok | Teljes képességlefedettség, több szereplős beosztás, rotációk, helyettesítés és minden raidmechanika |
| Szervezés, tulajdon | Tartós futás/foglalás, natív ötfős group/LFG, proposal, érkezés, visszavonható vezérlés | Pozitív automatikus jelöltkapacitás/csapatlefedettség, teljes restart-/bind-/útvonalfolyamat |
| Saját dungeonharc | Normal UK eredeti őrpár: saját kontaktus, rendes AI-harc, két őrhalál, öt túlélő | További trash, forge-események, bossok, teljes normal és heroic pilot |
| Ellátás és helyreállás | Natív evés/ivás, készlet/trade; korábban ellenőrzött halál-visszatérési részfolyamatok | A módosított közös talajút-kód halál–temető–visszafutás regressziója is sikeres; teljes wipe/restart elfogadás még kell |
| Lezárás | Öt natív visszatérés, csoportbontás, DB előtti/utáni ellenőrzés és claim release; korábbi hibainjektálási kontrollok | Teljes önálló clearhez kapcsolás és minden támogatott tartalom elfogadása |
| Random normal/heroic | Random kérésépítés és discovery→planner→beadás kódút részletei | Tényleges automatikus indulás és teljes RDF-pool lefedettség |
| 10/25 raid | Szerepkiosztási alapok, meglévő raid-AI-k feltérképezése és közös részfolyamatok | Saját szervezés, belépés, végrehajtható profilok, stratégiák, mechanikák és teljes clear |

## A mostani javítás lényege

- A 2,1 yardos érvényes lépést elnyelő 3 yardos megérkezési küszöb a mozgás tényleges 1 yardos feltételéhez igazodik.
- A tank a teljes natív folyosó mentén legfeljebb 6 yardos, frissen ellenőrzött kontaktuslépéseket kap.
- Az első navmesh-pont kis eltérése a natív spline indulópontjával egyezően kezelhető. Az eredeti pont és a tényleges indulópont talajellenőrzése, valamint minden későbbi szakasz vizsgálata megmarad.
- A lépcsőn hamisan elutasító 5 yardos szintkülönbség-korlát helyett a közös fázis, a natív 30 yardos 3D-s távolság és a rálátás számít. A profil talajútja és a healer/mage képességek használhatósága külön feltétel.
- Az eredeti őrök Second Wind képességének lehetséges gyógyulása bekerül a korlátos becslésbe. Hiányos vagy idegen aura-/scriptforrás továbbra is ismeretlen.

A 38,020 másodperces kezdeti harci becslés mellett a mért harc 16,727 másodperc volt. Ez egy ellenőrzött összeállítás egyetlen normal nyitóharca; nem általános DPS/HPS-kalibráció vagy jövőbeli túlélési garancia.

## Friss ellenőrzések

A saját nyitóharcot bevezető b5946da ellenőrzőpont hét bizonyítéka egyező 1882 C++-, header- és SQL-forrást ellenőrzött:

| Ellenőrzés | Eredmény |
|---|---|
| Alaptesztek | 1009 sikeres |
| Célzott ASan/UBSan modelltesztek | 128 sikeres |
| Eredeti adatos natív tesztek | 36 sikeres, normal/heroic térbeli kontrollokkal |
| Célzott natív sanitizeres tesztek | 36 sikeres |
| Saját normal UK-nyitóharc | 1 sikeres; két eredeti őrhalál, öt túlélő |
| RDF-lezárási regresszió | 1 sikeres; öt visszatérés és DB-ellenőrzött felszabadítás |
| Külön halál–temető–visszafutás regresszió | 1 sikeres; automatikus spirit release, saját visszafutás, eredeti instance |

**Komponensmérés:** öt perc, 30 000 páros hívás, azonos statikus csapat. Az adatgyűjtő Debug-átlaga 1,047→1,247 ms, a p95 1,437→1,653 ms; az átlagos páros többlet 0,200 ms. Ez közös aktuális helperkódot használó collector-összehasonlítás, World-/AI-tick nélkül; a teljes teljesítményelfogadás nyitott.

**Következő szakasz natív referenciái:** az új két esetet is tartalmazó 38 natív és 38 natív sanitizeres teszt, valamint az 1009 alapteszt az új 1882 forrásfájlon sikeres. A Sunder/Enrage, Cleave/stun/disarm spell- és aurareferenciák ellenőrzöttek; tényleges forge-NPC-harcot vagy új húzást ez még nem igazol. Csak egy natív tesztfájl változott; a korábbi World-/modell-/komponensbizonyítékok termékkódja változatlan, az ismert tesztfájl-különbség külön rögzített.

A sanitizeres bizonyítékok célzott modul-/tesztfordításokra vonatkoznak; a teljes core nincs sanitizerrel ellenőrizve. A nyitóharc és a lezárási próba saját privát szolgáltatásai leálltak; nincs éles SQL-módosítás vagy telepítés. A részletes korábbi előzmények a cooperative-pve-validation.json, cooperative-pve-provenance.json, cooperative-pve.md és a helyi bizonyítékok részei.

## Mi van még hátra?

1. **Teljes UK-pilot:** következő trash-csoportok, mozgó patrolok és natív segítséghívás; Sunder Armor/Enrage, Cleave/stun/disarm; forge-események; valamennyi boss; normal és heroic teljes útvonal, wipe és újrapróbálás.
2. **Általános harci kapacitás:** további tank/healer/DPS kasztok és összeállítások, teljes rotáció és valódi harci kalibrálás, erőforrások és mechanikai munkakörök. A mostani három-Frost-mage kezdeti becslés részhalmaz.
3. **Teljes automatikus random szervezés:** jelöltkapacitás és pontos csapat-/tartalomlefedettség; aktuális gear/build, nehézség, bind/lockout; tényleges pozitív natív beadási ág.
4. **A teljes 16 dungeon és 9 raid végrehajtása:** route-ok, mechanikák, események, readiness és completion, 10/25 fős helyes szerepek és beosztások.
5. **Teljes közös AI- és supportlefedettség:** minden vállalt képesség és mechanika bot-only és emberes csapatban, saját futáson kívül is; több szereplős cooldown-rotáció, helyettesítés, megszakítás és helyreállás.
6. **Tartósság és elfogadás:** teljes restart-/crash-/wipe-/bind-helyzetek, vegyes emberes csapatok, nagyobb botlétszám és teljesítményelfogadás. A korábbi komponensmérések nem a teljes fejlesztés teljesítményelfogadásai.
7. **Integráció és kiadás:** az egész összetartozó fejlesztés elkészülte és ellenőrzése után, a felhasználói elfogadás és a közös kiadási szabályok szerint. Jelenleg feature ág; nincs PR, merge, Release vagy éles telepítés.

**Mind a 25 tartalomprofil továbbra is Declared.** A végrehajtható route-/mechanika-listák, readiness policy-k és completion definíciók még nincsenek teljes profilokba integrálva. Az autonóm funkció alapértelmezésben ki van kapcsolva. A párosított core nyers SQL-mező igazítási problémája külön nyitott tétel; a célzott sanitizeres siker nem core-javítás.

Az eredeti feladatból nem hagytunk el vállalt területet. A jelenlegi készültség részleges; a következő konkrét fejlesztési pont az UK forge felé vezető trash- és eseményszakasz.
