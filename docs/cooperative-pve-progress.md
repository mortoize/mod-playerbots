# Playerbots — aktuális fejlesztési riport

Frissítve: 2026-12-30 10:30 UTC

**A teljes vállalt fejlesztés nincs kész.** Az önálló dungeonfutás első tényleges harca és az azt követő rendezett mozgás már működött ellenőrzött környezetben. Teljes önálló normal/heroic dungeon- vagy raid-clear még nincs igazolva. A munka folytatódik, egyetlen összetartozó fejlesztésként a Playerbots modulban.

| Terület | Elkészült és ellenőrzött | Hátralévő munka |
|---|---|---|
| Statisztika | Dungeon-/raid-/mapállapot a periodikus Playerbots-statisztikában | Teljes futási és teljesítményelfogadás |
| Szerepek, közös AI | 5/10/25 fős szerepkiosztás; több MT/OT-, célpont-, heal-, mozgás-, pihenés- és AoE-javítás | Minden vállalt mechanika és régi választó bot-only/emberes lefedettsége |
| Support képességek | Natív MD/Tricks tankra; Infest→Divine Guardian; DSac/DG-átirányítási kontrollok; Mana Tide és Innervate részfolyamatok | Teljes képességkészlet, közös beosztás, cooldown-rotáció, helyettesítés |
| Csoport és dungeonbelépés | Tartós futás/foglalás; natív ötfős group/LFG, proposal és érkezés; visszavonható vezérlés | Pozitív automatikus jelöltkapacitás/csapatlefedettség, teljes restart-/bind-/útvonalfolyamat |
| Saját botcsapatos harc | Normal UK eredeti két belépőőre legyőzve; öt túlélő saját mozgással együtt megáll a következő ellenfelek előtt | Következő trash-csoportok, forge-események, bossok, teljes normal és heroic pilot |
| Pet-AI | Védekező/passzív állás engedése saját futásban; a fő Guardian követési parancsának javítása; külön guardian-aggróbemenet | Tényleges követési megérkezés, további idézések és teljes petvezérlés |
| Helyreállás és lezárás | Evés/ivás, készlet/trade; halál–temető–visszafutás; öt natív kilépés és DB-ellenőrzött csoportbontás | Teljes saját clearhez kapcsolás, wipe/restart/crash elfogadás |
| Random normal/heroic | Random kérésépítés és szervezési kódút részletei | Tényleges automatikus indulás, teljes 16 dungeon és nehézségeik |
| 10/25 fős raidek | Szerepkiosztási alapok, meglévő raid-AI-k feltérképezése, közös részfolyamatok | Saját szervezés/belépés, végrehajtható profilok, stratégiák és teljes clear mind a 9 raidre |

## Amin most dolgozom

Az UK következő ellenfélcsoportjának harci felmérésén és a közös AI harcindítási szabályain. A Metalworker Sunder/Enrage/Fiery Weapon és a Weaponsmith Cleave/Concussion Blow/Disarm eredeti normal/heroic viselkedése, sebzési szakaszai és több célpontra ható részei külön ellenőrzöttek. Mind a négy eredeti Weaponsmith teljes járőrköre is ellenőrzött. A natív segítséghívási próbában az első társ 2, egy későbbi 11 másodpercnél csatlakozott. A korlátos élő segítséghívási bemenet elkészült; a teljes időbeli ellenfélcsoport, az aktív CC és a csapat kapacitásának összekötése még hátravan.

A közös AI már nem engedélyez új, még harcon kívüli NPC elleni melee-/közvetlen varázslati támadást pusztán azért, mert a birtokolt bot már harcban van. A natív ön-/csapatvédekezés működik. Ennek korábban elbukó hat 5/10/25 fős normal/heroic esete és az előző 75 natív regresszió külön megőrzött bizonyítékkal sikeres.

A koordinátás varázslás közös ellenőrzése is megkapta a futás várakozási szabályát. Korábban mind a hat 5/10/25 fős normal/heroic kontroll engedélyezte a Blizzard, a Rain of Fire és a Hurricane koordinátás útját, miközben az egységre célzó ellenőrzés már tiltotta őket. A javítás után mindhárom engedély elutasított; a foglalás nélküli és már harcoló állapot, a támogató előkészület és az érvényes kézi felhatalmazás kontrolljai sikeresek. A hat új natív kontrollban nem castoltunk: ezek az engedélyezési kódutat igazolják.

A koordinátás varázslás előző ellenőrzőpontján, azonos 1892 forrással 1014 alapteszt, 29 natív, 29 célzott natív sanitizeres, 134 célzott közös AI-/modell-sanitizeres eset és egy friss World-próba sikeres. A 29 natív eset a meglévő 23 területi/csatornázási regressziót is tartalmazza. A World saját UK-őrpárharca 16.734 másodperc; öt túlélő és rendezett megállás a műhely előtt, új forge-kihúzás nélkül. A harc közbeni teljes AoE-/láncolási lefedés és a teljes dungeon-/raidfejlesztés továbbra is hátravan.

A segítséghívási felmérés már nem tekinti ismert eredménynek a be nem töltött objektumrácsok kihagyását. A legfeljebb 100 méteres keresés legfeljebb négy rácsának natív betöltöttségét olvasással ellenőrzi; a terepadat önmagában nem elég. Nem tölt be rácsot, és nem módosít NPC-t vagy konfigurációt. A kikapcsolt sugár továbbra is ismert üres eredményt ad. Normal/heroic módban két korábban elbukó rácskontroll, a négy meglévő segítséghívási kontroll, valamint 1014 alapteszt és hat célzott natív sanitizeres eset sikeres, azonos 1892 forrással.

Ez a felmérés továbbra sincs a futásvezérlőbe kötve. Ehhez a változáshoz nem futott új World-próba; az előző, 16,734 másodperces saját őrpárharc és rendezett megállás bizonyítéka az előző ellenőrzőpont forrásához tartozik. A teljes időbeli ellenfélcsoport és a következő saját műhelyharc még hátravan.

A közvetlen közelségi aggró és a járőrözés új kontrolljai is elkészültek. 80-as, nagy életerejű tesztcélpont mellett, eredeti 16 műhely-NPC-vel, 60 másodperc szimulált frissítés és natív látótér-értesítések során kikapcsolt segítséghívás mellett is 3 NPC lépett harcba normal, 5 heroic módban. A négy új esetben kezdeti támadási parancs nincs; a natív AI kezeli az aggrót. Az aktuálisan sorsolt NPC-szint, az aggrósugár, a szorzó és a belépési idő rögzített bemenet/eredmény. A szintsorsolás miatt a bekapcsolt/kikapcsolt esetek nem azonos szintű párosított kísérletek.

Az előző, közelségi kontrollokat bővítő ellenőrzőpont termékkódja változatlan volt. Azonos 1892 forrással 1014 alapteszt, tíz natív és tíz célzott natív sanitizeres eset sikeres; ebben a hat korábbi rács-/segítséghívási kontroll is benne van. Ez 16 NPC és előkészített célpont vizsgálata, nem teljes World-látótérütemezés, csapatkapacitás vagy saját új kihúzás. A teljes időbeli ellenfélcsoport és a futásvezérlőbe kötés továbbra is hátravan.

Elkészült az eredeti 16 műhely-NPC korlátos, élő közelségiaggró-felmérése is. Értékadatként másolja a térkép-, instance-, fázis-, címzett- és forrásazonosságot, pozíciót, aktuális szintet és életerőt, az aggrósugarat, a külön harci távolságot, a reakcióállapotot és az agresszív natív támadáskezdési jelöltséget. A segítséghívási konfigurációtól független; hibás szorzó, fázis, kettős vagy hiányzó eredeti forrás és aktív harc esetén ismeretlen. Az aktuális jelöltek egyeznek a natív kontroll kezdeti jelöltjeivel.

Azonos 1892 forrással 1014 alapteszt, tíz natív és tíz célzott natív sanitizeres eset sikeres. A korábbi minimális rácstesztből hiányzó játékosmodell okozta leállás diagnózisa külön megmaradt; a tesztben a natív geometriai bemenetet javítottuk. A felmérés teljes, élő és nyugodt eredeti műhelyállományt igényel, legfeljebb 100 méteres effektív aggrótávolságot támogat. Idegen NPC-ket, jövőbeli mozgást, teljes térképet vagy csapatkapacitást nem igazol, és továbbra sincs a futásvezérlőbe kötve. Saját új kihúzás még nincs.

Az élő közelségi bemenet a játékos mellett a közvetlenül játékoshoz tartozó, nem charmolt egységet is kezeli; a tulajdonos GUID-ját és a játékos/egység típust külön másolja. A natív Water Elemental (510, eredeti 70907-idézési tulajdonságok) kontrolljában a gazda a valódi UK-belépési metaadat pozícióján nulla eredeti műhelyjelöltet kapott. A guardian külön megadott, Metalworker melletti tesztpozícióján 2 normal és 3 heroic jelöltet kapott, a natív feltétellel egyezően. Ez valódi fő guardian, miközben a GetPet mutató üres.

Azonos 1892 forrással 1014 alapteszt, tizenkét natív és tizenkét célzott natív sanitizeres eset sikeres. A két új eset explicit natív idézési és elhelyezési bemenet; nem bot-cast, követési megérkezés vagy teljes idézés-/erőforrásfolyamat. A teljes kontrollált-egység-roster és a további idézések még hátravannak. A korábbi egyszeri váratlan World-harc oka továbbra sincs bizonyítva, és ez a felmérés még nincs a futásvezérlőbe kötve.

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
