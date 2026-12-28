# Playerbots fejlesztési állapot — 2026-12-28 15:21 UTC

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
| Halál és visszatérés | Natív halál/release, UK temetőtől gyalogos visszatérés, eredeti instance-belépés/ACK és saját futáshoz kötött jogosultság | Több kontrollált wipe-/visszatérési eset működik. Minden instance, restart, AI-csere és vegyes csapat még nincs lefedve. |
| Feltámasztás | Aktuális csapat/session/fázis és az automatikus elfogadásnál az eredeti natív halál/instance ellenőrzése | 8 natív/8 sanitizeres eset; új csapat vagy hiányzó eredeti halál esetén nincs elfogadás/teleport. Teljes fogadáskori offer/session-eredet, régi ajánlatok visszautasítása és cross-map/restart még hátravan. |
| Utgarde Keep | Eredeti őrpár és teljes forrásellenőrzés; őrökhöz igazított gyalogos cél; tankhoz kötött, friss teljes readinesshez és natív melee-kontaktushoz kötött feltételes nyitó művelet; forge-/boss-részmechanikák | 680 alapteszt, 20 célzott candidate-/jelentés-/célmodell-sanitizer és saját RDF-mozgási világpróba. Öt tényleges AI-kontextusban a művelet regisztrált, a jelenlegi hiányos felkészültségnél a végrehajtás elutasított. Pozitív natív opening, kontaktusig vezető pull-mozgás, kapacitás, teljes útvonal és clear hátravan. |
| Pit of Saron | Eredeti Ick/Tyrannus instance-/spawn-/fázisazonosítás; Overlord’s Brand veszélyes támadásainak/castjainak leállítása és tiltása | Natív normal/heroic Brand-proc, reakciómotor, aura-lejárat és célzott sanitizer igazolt. Teljes dungeon/eventlánc és minden periodikus/proc-kölcsönhatás még nincs igazolva. |
| Helyi csapatmegfigyelés | UK/Gundrak/PoS/ToC5 közös, aktuális mapon/fázisban végzett korlátos megfigyelése | Ellenőrzött közös alap, nem a négy dungeon kész mechanikakészlete. |
| Saját csapat védelme | Saját 5/10/25 fős csapatban a bot célzottan segíthet a ténylegesen megtámadott tagnak akkor is, ha ő még nincs harcban; tag/alcsoport/jogosultság egyezése kell | 2 natív UK és 4 raidmód Engine-próba; nyugodt célpont/AoE/taghiány/hibás alcsoport/visszavont jogosultság védett. A raidellenfél és tulajdonhatár tesztbemenet; nincs autonóm raidpull vagy clear. Korábbi külön ötfős World-epizód eredeti ellenfelekkel igazolt. |

## Legutóbbi elkészült és ellenőrzött lépés

**Elkészült az eredeti UK-őrpárhoz tartozó, tankra kötött feltételes nyitó művelet kódja és AI-regisztrációja.** A célkiválasztás a pontos aktuális csapathoz, tankhoz, őrforráshoz és teljes Ready jelentéshez kötött. Ismeretlen vagy blokkolt kapacitás, eltérő/lejárt forrás, halott vagy harcoló tag, megváltozott jogosultság és már folyó/megváltozott instance-állapot mellett nincs célkijelölés.

A végrehajtás közvetlenül a támadás előtt frissen újraellenőrzi a tényleges natív csapat-readinesst. Csak a helyben álló, csendes csapat és a tényleges natív közelharci távolságban/LOS-ban álló, megfelelő eredeti őr esetén hívja a szokásos AttackActiont. Nincs hozzáadott sebzés, threat, harci állapot, erőforrás, felszerelés, aura vagy encounter-készreállítás; üldöző-/kontaktusig vezető mozgást ez a művelet még nem végez.

**680/680 alapteszt és 20/20 célzott ASan/UBSan/LSan candidate-/jelentés-/célmodellteszt sikeres.** A nyolc új pozitív/negatív modelltesztben a teljes Ready értékelés megadott tesztbemenet; ez nem éles kapacitásmérés és nem pozitív natív támadáspróba. Az ötfős saját RDF-csapat világpróbájában mind az öt tényleges AI-kontextus regisztrálta az új műveletet, annak hasznossági/lehetőségi/végrehajtási próbáját pedig az aktuális felkészületlen/mozgó helyzetben elutasította. Ez nem kizárólag kapacitáshiányt izoláló natív teszt. A korábbi nyugodt őrmegközelítés öt natív spline-nal, ugyanabban az instance-ban továbbra is működik.

**Valódi önálló opening pull és annak harca még nincs elfogadva.** A kapacitásszolgáltató továbbra is hiányzik, mind a 25 profil Declared, ezért az éles végrehajtást a meglévő kapuk blokkolják. Hátravan a kontaktusig vezető kiosztott pull-megközelítés, az opening support koordinációja, a pozitív natív végrehajtás/harc és a teljes dungeon-/raid-útvonalak, mechanikák, életciklusok ellenőrzése.

### Megelőző őrpárjelentés-ellenőrzési pont


**Az őrpárjelentés teljes forrásellenőrzése elkészült a közös tároló írási és olvasási határán.** A jelentés most a teljes natív forrást is megtartja: instance/mód/fázis, pontos őrök, aktuális harci résztvevők, holttest-/respawn-adatok és egyedi mintavételi idők. A tároló ebből újraszámolja és ellenőrzi a közölt döntést; ellentmondó vagy hiányos állapotot elutasít.

Az olvasás sem nyújthatja meg egy régebbi natív adat érvényességét: az eddigi 500 ms-os jelentéskorláton belül az egyes őr-/respawn-minták korát is ellenőrzi. Az ismeretlen állapothoz nem társulhat állított cél vagy harc. A korábbi forrásmodell időkorlátja és a pull feltételei nem lazultak.

A négy új regressziós teszt a javítás előtt mind hibát jelzett, miközben a korábbi 668 kontroll sikeres volt. **A javítás után 672/672 alapteszt és 12/12 célzott ASan/UBSan/LSan jelentés-/célmodellteszt sikeres.** Az ötfős saját RDF-csapat megismételt, rendes AI-ciklusú világpróbája is sikeres: öt natív spline, ugyanaz az instance és a pontos két őr; érkezés utáni megadott mozgatás/elhelyezés, supportszünet vagy AI-késleltetés nélkül. A kezdeti csapat-/beadási döntés, training és felszerelés továbbra is tesztbemenet.

Ez a következő pull-feladat előtt az állapotjelentést teszi ellenőrzötté; **önálló pull még nem indult, a kapacitásszolgáltató és a teljes útvonal továbbra is hátravan.** Mind a 25 profil Declared; a teljes fejlesztés nincs kész.

### Megelőző őrpár-/megközelítési ellenőrzési pont


**A bejárati két őr külön állapotmegfigyelése és az első útvonalcél összekötése elkészült.** Az eredeti spawnforrás/map/mód/fázis/hely alapján felismert őrök állapota külön jelenik meg a helyi csapatjelentésben. Amíg élnek, a nyugodt első megközelítés hozzájuk igazodik; a forge-cél kiválasztása csak utánuk következik. Hiányzó vagy ellentmondásos forrás nem jelent legyőzött ellenfelet.

Normal és heroic módban tényleges natív harci állapot, holttest és respawn-adat ellenőrzött; a harc és a halált okozó sebzés ebben megadott tesztbemenet. A bejárati pack teljesülése nem ír boss-/forge-állapotot készre és nem ad dungeon-clear jogosultságot. **668/668 alapteszt, 6/6 natív eset, 8/8 célmodell-sanitizer és 6/6 natív sanitizer sikeres**. A hat natív eset a két új őrpróbát és négy korábbi forge-sorrend/evade kontrollt tartalmazza.

**A saját RDF-csapat rendes AI-ciklusú világpróbájában mind az öt bot natív spline-nal elindult az új őrcél felé, ugyanabban az instance-ban.** A céljelentés az eredeti két őrt és a bejárati packot mutatta; a hiányzó harci kapacitás mellett a pull-readiness továbbra sem Ready, új pull nem történt. Nem volt megadott érkezés utáni mozgatás/elhelyezés, supportszünet vagy AI-késleltetés. Az induló csapat-/beadási policy, training és felszerelés tesztbemenet, így ez nem pozitív automatikus discovery-/indulási elfogadás.

Az új tesztfájl először kimaradt az explicit CMake-/tesztfuttató-regisztrációból: a korábbi 660 teszt sikeres volt, a 668-as minimum elutasította a futást. A két regisztráció javult, a lelet megmaradt. Az eredményfeltételek és a minimum változatlanok. Egy korábbi világpróba még belépés előtt elakadt: az induló tesztadatból hiányzott az időközben kötelezővé vált pontos ötfős cohort-forrás. A planner ezt helyesen elutasította; a teszt most a ténylegesen átadott öt jelölt azonosítóit is tartalmazza. Ez megadott tesztbemenet, kapacitást vagy automatikus indulást továbbra sem igazol. A hibás futás nyoma megmaradt.

A mozgás korábbi aggro-/veszély-/útvonal-/grid-/egészség-/csapat-/jogosultság-ellenőrzései megmaradtak. A tényleges, tankra kiosztott és felkészültséghez kötött önálló pull még hátravan, ahogy a kapacitásszolgáltató, a teljes útvonal és az összes tartalom végrehajtása is. Mind a 25 profil Declared; a teljes vállalás nincs kész.

### Megelőző Mind Sear-ellenőrzési pont


**A Mind Sear célpontkezelése és a módosítás nélküli sugármegfigyelés elkészült.** Az AI a csatornázás natív célpontja körül számol, az eredeti sebzési segédspell sugarával, és kihagyja az elsődleges célpontot. A csatorna két natív célpontazonosítójának egyeznie kell; saját aura, aktuális map/fázis/jelenlét és érvényes geometria szükséges. Az AI célpontváltása nem változtatja meg a középpontot.

A tiszta javítás előtti próbában pontosan három AI-eset hibázott, 26 kontroll sikeres volt. Az eredeti priest sebzési script tényleges periodikus célpontkiválasztása is átment. A javítás után **660/660 alapteszt, 29/29 natív eset, négy sugárteszt külön sanitizerben és 29/29 natív sanitizeres eset sikeres**.

A sugár megfigyelése a natív szintfüggést/maximumot és a tartós százalékos/fix módosítókat követi, közben nem regisztrál módosítót az aktuális caston és nem fogyaszt auratöltetet. A natív sorrend alap×százalék+fix. Töltetes módosító, hibás/túlcsorduló adat vagy 256-nál több módosító Unknown; a 256-os pozitív határt is teszteltük. Az alapvető támadhatósági és stratégiai kizárások a közös számlálóban megmaradnak.

A rendes bot-AI-ciklusú Keleseth normal próba és a harc utáni rendeződés sikeres; a natív harcidő 45,961 s. Az alapteszt és a sugár-sanitizer a végleges 1822 fájlra vonatkozik. A három natív/világpróbában a termékkód és a NativeEncounter teszt megegyezik; csak a külön sugárteszt utólagos enum-bemenete tér el (1821/1822 fájl). Ezek a korábbi párosított bináris bizonyítékai. A natív sanitizer kilenc, a külön sugárteszt kettő releváns fordítási egységet és takarítást instrumentál; a core archívumait nem.

Az eredeti 31 rangsoradat és priest script a privát tesztkörnyezet része. Kezdőállapot, elhelyezés, célpontlista, fázis-/AI-célpontváltás, natív üres grid és az explicit 1000 ms-os Aura::UpdateOwner tesztbemenet. A korábbi periodikus fixture-hibák, a modell/méret hiányából származó leletek és a sugárteszt hibás enum-bemenetének UBSan-lelete megmaradtak; a javítás nem core-patch, elnyomás vagy lazított eredmény. Teljes automatikus Shadow-rotáció és teljes/friss célpontfelderítés még nincs igazolva. Mind a 25 profil Declared; a teljes önálló dungeon/raid végrehajtás hátravan.

### Megelőző közös földi effektus-ellenőrzési pont


**A Blizzard, Rain of Fire, Volley és Hurricane földi effektuskezelése közös natív megfigyelőt használ.** A bot a jelenlegi saját effektus tényleges helyét és sugarát nézi. A natív rangcsaládnak, casternek, mapnak és fázisnak egyeznie kell; érvénytelen geometria vagy hiányzó adat nem kér megszakítást. Három kézi ranglista kikerült.

Kilenc új eredeti adatos natív esetből öt hibázott a javítás előtt, 18 kontroll sikeres volt: Rain/Volley a bot melletti ellenfelet számolta a földi területen kívül, Rain/Volley/Hurricane pedig más fázisú területből is döntött. A javítás után **656/656 alapteszt, 23/23 natív és 23/23 célzott ASan/UBSan/LSan eset sikeres**. A kasztonkénti típusos művelet ténylegesen megszakítja az elégtelen aktuális területet, és megtagadja a fázishibás esetet. A legmagasabb foglalt rangok is megmaradnak a megadott minimális célpontszám mellett.

A rendes bot-AI-ciklusú Keleseth normal világpróba és a harc utáni rendeződés sikeres; a natív harcidő 38,035 s. Azonos 1822 C++/header/SQL-forrásállapoton és párosított binárison futott az alap-, natív és világpróba. A célzott sanitizer hét releváns fordítási egységet, az inline megfigyelőt a hívóiban és a takarítást instrumentálja; a core archívumait nem.

Az új próbák a Warlock/Hunter/Druid tényleges kasztját és normál natív castját használják. A 27 eredeti rangsoradat és a kapcsolt spelladatok a privát fixture-ben vannak; kezdőállapot, elhelyezés, gyorsítótárazott célpont és a fázisváltás tesztbemenet. Ez nem igazolja a három kaszt teljes automatikus harci rotációját. A Mind Sear célpont körüli, elsődleges célpontot kihagyó területe külön adaptert kíván. Teljes önálló dungeon/raid végrehajtás továbbra sincs; mind a 25 profil Declared.

### Megelőző gyorsítótárazott célpont-ellenőrzési pont


**A területi támadások célpontlistájának frissességi és kettőzési hibája javítva.** A közös számláló már csak az aktuálisan világban lévő, azonos mapon és fázisban található, natívan támadható és nem baráti egységeket számolja, GUID-onként egyszer. A meglévő távolságszabály és stratégiai kizárások megmaradtak.

A javítás előtti natív próbában pontosan öt eset hibázott: duplikált GUID, másik fázis, már eltávolított, időközben baráti, illetve támadhatatlan célpont. Kilenc kontroll akkor is átment. **656/656 alapteszt, 14/14 natív és 14/14 célzott ASan/UBSan/LSan eset sikeres** a javított kódon. Ez magában foglalja a korábbi Blizzard- és kötött megszakítási kontrollokat.

A rendes bot-AI-ciklusú, kontrollált Keleseth normal próba és a harc utáni rendeződés is sikeres; a natív harcidő 32,720 s. Az alap-, natív és világpróba azonos 1821 C++/header/SQL-forrásállapothoz és binárishoz tartozik. A sanitizer négy releváns fordítási egységet és takarítást instrumentál, a core archívumait nem. Felszerelés/training/elhelyezés/pull tesztbemenet.

A javítás alapvető friss alkalmasságot ellenőriz, nem teljes spellfüggő láthatóságot, immunitást, PvP-szabályt vagy új célpontfelderítést. A többi kaszt földi effektusainak és a Mind Sear célpont körüli területének kezelése külön feladat maradt. Mind a 25 profil Declared; a teljes önálló dungeon/raid végrehajtás nincs kész.

### Megelőző kötött csatornamegszakítási ellenőrzési pont


**A várakozó automatikus csatornamegszakítás védelme elkészült.** A Blizzard, Rain of Fire, Volley, Hurricane és Mind Sear külön megszakító műveletet kapott a meglévő modulban. Végrehajtás előtt az aktuális natív rangcsaládnak és az adott spell frissen újraértékelt megszakítási feltételének is egyeznie kell. A kézi, általános megszakítás megtartotta a korábbi működését.

A javítás előtti nyolc natív esetből pontosan kettő hibázott: a régi Blizzard-megszakítás leállította az új Evocationt és az új, már foglalt Blizzard-területet is. A javítás után **656/656 alapteszt, 8/8 natív és 8/8 célzott ASan/UBSan/LSan eset sikeres**. A Blizzard pozitív megszakítása és a kézi általános művelet is megmaradt. Mind az öt új művelet Evocation alatti tiltását ellenőriztük; más kasztok saját területi logikája nem vált ezzel teljessé.

A rendes bot-AI-ciklusú, kontrollált Keleseth normal próba és a harc utáni rendeződés sikeres; a natív harcidő 46,246 s. Felszerelés/training/elhelyezés/pull tesztbemenet. Azonos 1821 C++/header/SQL-forrásállapoton és párosított binárison futott az alap-, natív és világpróba; a célzott sanitizer három releváns fordítási egységet és takarítást instrumentál, a core archívumait nem.

Ez az elavult művelet végrehajtási határának ellenőrzése: nem teljes Engine-sorreplay vagy cast-példányazonosítás. A régi Evocation-megszakadás okát nem bizonyítja. Az összes profil továbbra is Declared; a teljes automatikus indulás és tartalomvégrehajtás hátravan.

### Megelőző Blizzard-területi ellenőrzési pont


**A Blizzard csatornázásának célterület- és rangkezelési hibája javítva.** A régi kézi lista kihagyta az eredeti legmagasabb csatornarangot, a 42940-et, miközben a 42938-as sebzési segédspell szerepelt benne. A trigger a bot körüli látótáv helyett most a saját, aktuális natív földi effektus tényleges helyét és sugarát használja. Map/caster/phase-azonosság és véges pozitív sugár szükséges; hiányzó vagy másik csatorna adata nem kér megszakítást.

A javítás előtti eredeti adatos natív próba pontosan két hibát mutatott: legmagasabb rang és a bot melletti, földi területen kívüli ellenfél számolása. A foglalt terület és az Evocation megkülönböztetése akkor is átment. **656/656 alapteszt, 4/4 natív próba és 4/4 célzott sanitizeres eset sikeres.** A kezdeti látótávos fixture-hibát és a későbbi 4035 bájtos takarítási leletet megőriztük; a native dynamic-object eltávolítási sort a unit teszt most még az eredeti map bontása előtt feldolgozza. Nincs leak-ellenőrzés kikapcsolva vagy core-javítás.

**A normál AI-ciklusú, kontrollált heroic Utgarde Keep-próba mindhárom encountert és az utána szükséges rendeződést teljesítette.** A natív mérés Kelesethnél132,702 s, Skarvald/Dalronnnál69,603 s, Ingvarnál106,197 s. A Keleseth-harcban a frost mage ténylegesen meghalt; a következő harc előtt mind az öt tag natívan visszarendeződött, az előkészítés94,203 s volt. Ez nem veszteség nélküli bizonyítás. Az Ingvar előtti rendeződés25,781 s.

A training/felszerelés, elhelyezés és pullok továbbra is tesztbemenetek; a próba nem önálló útvonal-/dungeon-clear. Egyetlen futásból nem állítunk statisztikailag bizonyított gyorsulást. A világpróba után csak a külön NativeEncounter unit teszt takarítása változott; a termékkód megegyezik. A két releváns natív fordítási egység és a takarítás instrumentált, a core archívumai nem.

A korábbi mana-munkaterv, kedvezmény nélküli költség, idő-/periódusköltség és korlátos harcispell-adat lépések ellenőrzöttek maradtak a saját forrásállapotukon. Termékkódbeli workload-provider, jövőbeli költségváltozás, tartós DPS/HPS-/mana-modell, célpontonkénti mechanikai lefedettség és teljes önálló végrehajtás még hiányzik. Mind a 25 tartalomprofil Declared; pozitív automatikus natív indulás továbbra sincs igazolva.

Korábbi vizsgálati megjegyzés pontosítása: a21,868 s-os Evocation-minta a régi074259-világpróbában a frost mage-é (GUID4), nem a Fire mage-é. A bejövő sebzés és mozgás egybeesett a megszakadással, de az okozati kapcsolat nem bizonyított. A régi packet-adatfolyam csak sebzés/heal/periodic-power típusokat tartalmazott.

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

Azonos **1827 C++/header/SQL-fájlon három sikeres ellenőrzés** áll rendelkezésre:

- **680/680 alapteszt**, 0 hiba, 26.763s (source-engine-foundation-20261228T151336317054).
- **20/20 célzott ASan/UBSan/LSan candidate-/jelentés-/célmodellteszt**, 0 hiba, 0.011s (source-opening-pull-candidate-sanitized-20261228T151715020174).
- **1/1 saját RDF/őrcél-mozgási világpróba**, 0 hiba, 168.228s (native-full-world-integration-20261228T151712800668).

Az alap- és világpróba azonos párosított binárisra hivatkozik. A célzott sanitizer hat candidate-/jelentés-/célmodell-fordítási egységet és takarítást instrumentál; a core archívumai nem instrumentáltak. A korábbi hat natív őr-/forge-próba és minden további ellenőrzés a saját dokumentált forrásállapotára vonatkozik.

Korábbi külön ellenőrzési pontok: passzív harci működés 3 előzetes hibareprodukció/27 célzott sanitizer; mana-/stratégiaadatok 608 alapteszt, 1 natív próba az eredeti tíz kaszttal, 1+2 célzott sanitizer; vegyes 5/10/25 fős célpontválasztás 3 natív/3 sanitizer; szerepkörös felszerelés 1 natív/22 sanitizer; jelöltgyűjtés 85 célzott sanitizer. Mindegyik a saját dokumentált forrásállapotára vonatkozik. Teljes core-/világ-sanitizert nem állítunk.

A korábbi normal UK-bosssorozat 208,011 s, a healer-pihenési javítás utáni heroic 426,886 s alatt sikerült. Ezekben is megadott kezdőpozíciók/pullok voltak. Az erőforrás-felkészülés korábbi kudarcai és a javítás nélküli diagnosztikai ismétlés is megmaradtak; a konkrét ivási és evési döntési hiányt külön natív hibareprodukciók igazolták.

Saját GitHub-ág: [feature/playerbots-cooperative-pve](https://github.com/mortoize/mod-playerbots/tree/feature/playerbots-cooperative-pve). **Nincs PR, alapági merge, Release vagy éles telepítés.** A kiadás továbbra is az egész elfogadott fejlesztéshez tartozik.

A részletes bizonyítékok a munkaterület evidence könyvtárában, valamint a modul docs/cooperative-pve-validation.json, docs/cooperative-pve-provenance.json és docs/cooperative-pve-continuation.md fájljaiban vannak. A WSL és a T:-n lévő munkaterület használatban van; nincs infrastruktúra miatti leállás.
