# Playerbots — aktuális fejlesztési riport

Frissítve: 2026-12-30 09:20 UTC

**A teljes vállalt fejlesztés nincs kész.** Az önálló dungeonfutás első tényleges harca és az azt követő rendezett mozgás már működött ellenőrzött környezetben. Teljes önálló normal/heroic dungeon- vagy raid-clear még nincs igazolva. A munka folytatódik, egyetlen összetartozó fejlesztésként a Playerbots modulban.

| Terület | Elkészült és ellenőrzött | Hátralévő munka |
|---|---|---|
| Statisztika | Dungeon-/raid-/mapállapot a periodikus Playerbots-statisztikában | Teljes futási és teljesítményelfogadás |
| Szerepek, közös AI | 5/10/25 fős szerepkiosztás; több MT/OT-, célpont-, heal-, mozgás-, pihenés- és AoE-javítás | Minden vállalt mechanika és régi választó bot-only/emberes lefedettsége |
| Support képességek | Natív MD/Tricks tankra; Infest→Divine Guardian; DSac/DG-átirányítási kontrollok; Mana Tide és Innervate részfolyamatok | Teljes képességkészlet, közös beosztás, cooldown-rotáció, helyettesítés |
| Csoport és dungeonbelépés | Tartós futás/foglalás; natív ötfős group/LFG, proposal és érkezés; visszavonható vezérlés | Pozitív automatikus jelöltkapacitás/csapatlefedettség, teljes restart-/bind-/útvonalfolyamat |
| Saját botcsapatos harc | Normal UK eredeti két belépőőre legyőzve; öt túlélő saját mozgással együtt megáll a következő ellenfelek előtt | Következő trash-csoportok, forge-események, bossok, teljes normal és heroic pilot |
| Pet-AI | Védekező/passzív állás engedése saját futásban; a fő Guardian követési parancsának javítása | Tényleges követési megérkezés, további idézések és teljes petvezérlés |
| Helyreállás és lezárás | Evés/ivás, készlet/trade; halál–temető–visszafutás; öt natív kilépés és DB-ellenőrzött csoportbontás | Teljes saját clearhez kapcsolás, wipe/restart/crash elfogadás |
| Random normal/heroic | Random kérésépítés és szervezési kódút részletei | Tényleges automatikus indulás, teljes 16 dungeon és nehézségeik |
| 10/25 fős raidek | Szerepkiosztási alapok, meglévő raid-AI-k feltérképezése, közös részfolyamatok | Saját szervezés/belépés, végrehajtható profilok, stratégiák és teljes clear mind a 9 raidre |

## Amin most dolgozom

Az UK következő ellenfélcsoportjának harci felmérésén: Metalworker Sunder/Enrage/Fiery Weapon és Weaponsmith Cleave/Concussion Blow/Disarm.

Az eredeti NPC-k saját normal/heroic AI-harca, sebzési szakaszai, közös Sunder-stackjei és a Weaponsmith másodlagos Cleave-célpontja már külön ellenőrzött. A c22b3de ellenőrzőpont feltételes közös becslése 1014 alaptesztet, a teljes 63 esetből álló natív regressziót, 133 célzott közös AI-/modell-sanitizeres és négy célzott natív sanitizeres esetet teljesített, azonos 1890 forrással. Az új időtartamcsökkentő kontrollokban a tényleges stun 4000 ms, a disarm 2500 ms.

Az eltolt kezdeti aggrós próba azóta kimutatta a másik Sunder-forrás pending castja melletti hiányzó elutasítást. A javítás minden megadott forrás spell-slotját ellenőrzi. A korábban elbukó két eset most sikeres; 1014 alapteszt, két érintett natív és két érintett natív sanitizeres eset azonos 1890 forrással ellenőrzött. Az előző teljes sorozatok történeti határa megmarad.

Új mozgási kontrollként mind a négy eredeti Weaponsmith teljes járőrköre sikeres normal/heroic módban, a 24 natív útvonal és az eredeti megállások ellenőrzésével. 1014 alapteszt, két natív és két célzott natív sanitizeres eset azonos 1890 forrással sikeres; a termékkód változatlan. Ez szimulált natív mozgási frissítés, nem teljes World-futás vagy teljes segítséghívási lefedés.

Az új segítséghívási kontrollban egyetlen kezdeti Metalworker-aggró után a natív késleltetés 2 másodpercnél, az ismétlődő keresés 11 másodpercnél csatlakoztatott további eredeti NPC-t. Kikapcsolt sugárnál csak a kezdeti NPC maradt harcban. Normal/heroic módban 1014 alapteszt, négy natív és négy célzott natív sanitizeres eset sikeres azonos 1890 forrással. Ez 16 NPC/célpont szimulált frissítése és előkészített célpont; teljes térképi aggrót, jövőbeli csoportot és csapatkapacitást még nem igazol.

Elkészült a korlátos, csak olvasó élő segítséghívási bemenet is: natív aktuális jelöltek, másolt forrásadatok és konfiguráció, legfeljebb 256 vizsgált objektum/16 jelölt. A hibás konfiguráció és kétértelmű spawn-forrás elutasítása, a mellékhatás-mentesség és a négy natív esettel való egyezés ellenőrzött. 1014 alapteszt, négy natív és négy célzott natív sanitizeres eset sikeres, azonos 1892 forrással.

A forge-becslések és az élő segítséghívási bemenet még nincsenek a futásvezérlőbe kötve. A teljes mozgó patrol-/segítséghívási ellenfélcsoport, a további módosítók és aktív kontrollok, valamint a csapat tényleges kapacitása még szükséges a saját következő harc előtt.

Új közös AI-javítás is készült: birtokolt instance-harcban egy új, még harcon kívüli NPC közvetlen megtámadását nem engedélyezi pusztán a bot harci állapota. A natív ön-/csapatvédekezés működik. A korábban elbukó hat 5/10/25 fős normal/heroic eset sikeres; 1014 alapteszt, 75 natív, hat natív sanitizeres, 133 közös AI-/modell-sanitizeres eset és egy friss World-próba azonos 1892 forrással sikeres. A saját UK-őrpárharc 16.403 másodperc, öt túlélővel és rendezett továbbhaladással. A teljes területi/láncoló/pet/célpontválasztási/mozgási lefedés, a következő saját forge-harc és a teljes fejlesztés továbbra is hátravan.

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
