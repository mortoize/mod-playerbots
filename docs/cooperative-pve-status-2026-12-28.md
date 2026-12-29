# Playerbots fejlesztési állapot — 2026-12-29 20:32 UTC

**A teljes vállalt fejlesztés még nincs kész. A munka folytatódik.** A közös alapok és több valódi natív AI-/harci részfolyamat működik; teljesen önálló random normal/heroic dungeon-életciklus vagy 10/25 fős raid-clear még nincs.

Minden fejlesztés a Playerbots modulban, egyetlen összetartozó feature részeként készül. Nincs új kötelező modul vagy addon. A RaidCoolDowns és a vizsgált külső megoldások tanulási/hivatkozási források.

## Hol tartunk most?

- **Kész, ellenőrzött alapok:** szerepalapú 5/10/25 fős összeállítás; futás-/tulajdonkezelés; dungeon-/raid-statisztika; több közös AI-javítás és natív support-részfolyamat.
- **Működő játékbeli részletek:** többek között MD/Tricks tankra, Infest→Divine Guardian, Mana Tide/Innervate, evés/ivás, halál-visszatérés, UK- és PoS-részmechanikák. Ezek ellenőrzött helyzetek, teljes tartalomelfogadásuk még hátravan.
- **Aktuális fejlesztési pont:** a friss tank-/gyógyító-/DPS-/terhelésadatok, cast/GCD, manafoglalás és véges auraidő már közös kezdeti UK-becslésbe kerülnek. Következik ennek tényleges küzdelmes kalibrálása és a saját UK-megközelítés/húzás/küzdelem. A normal lezárás hiányzó értesítéssel, adatbázisos hibákkal, mentett 0-s ponttal és külön homebind-visszatéréssel is ellenőrzött.
- **Következő használható eredmény célja:** az első teljesen önálló dungeon-életciklus, majd normal/heroic lefedettség, a további dungeonok és a raidfutások teljes kivitelezése ugyanebben a fejlesztésben.
- **Még nincs kész:** teljes autonóm random normal/heroic clear; 10/25 fős önálló raid-clear; minden vállalt mechanika és supportbeosztás; teljes bot-only/emberes/restart- és teljesítményelfogadás.

## Folyamatban — a saját húzás első összekötött változata

A belépőszakasz megkezdhetősége, az aktuális supportfoglalások, a spellhatótáv, az öt szereplő biztonságos helyzete és a tank natív kontaktusútja első változatban összekapcsolódott. A mozgás a saját célponthoz és visszavonható csoport-/vezérlési jogosultsághoz kötött feladat.

Külön nyitóharci World-jelenet figyeli a tényleges megközelítést, az eredeti őrpár halálát és mindhárom mage saját sebzését, külső harci beavatkozás nélkül. A natív RDF-belépés a tesztben 68-as szinten történik; ezután kifejezett harc előtti tesztbemenetként készül elő a 80-as Frost-csapat. Ez nem igazolt 80-as véletlen dungeonválasztás vagy termékkódos karakterfejlesztés. A régi 68-as kontroll megmarad.

**Az aktuális változat 1004 alaptesztje, 123 célzott sanitizeres modelltesztje, 36 eredeti adatos és 36 natív sanitizeres esete sikeres.** Mind a négy kör pontosan egyezik az aktuális 1882 C++/header/SQL-forrással. A korábbi fordítási és tesztbeállítási hibák bizonyítékai is megmaradtak.

A két első World-próba a privát MySQL indulásánál, még a World előtt leállt. A saját konténerek eltávolítása visszaellenőrzött. Az indulási diagnosztika után a négy eredeti alapadatbázis 119 MB-os tömörített exportja elkészült; külön kisebb tesztalap importja fut a munkalemezen. Az összes korábbi névtér és bizonyíték megmarad. A játékbeli feltételek és a World-próba indulási határideje változatlan.

**A tényleges saját húzás és őrpárharc még nincs igazolva.** A nyitóharci és a korábbi lezárási World-próba sikeres lefuttatása, a harci kalibrálás és az új munka teljesítménymérése hátravan. A teljes funkció, az automatikus profilműködés és a dungeon-/raid-clear továbbra sem kész.

## Mi van készen, és meddig bizonyított?

A táblázat egyes sorai a saját ellenőrzési pontjuk bizonyítékait jelölik. A legfrissebb, pontos forrásállapothoz kötött eredményeket a „Legutóbbi elkészült és ellenőrzött lépés” szakasz tartalmazza.

| Terület | Elkészült rész | Bizonyítás és határ |
|---|---|---|
| Fizikai NPC-alapütés csapat-/célpontadat | Aktuális saját map/NPC/kiosztott tank/fázis/HP; eredeti fegyverminimum és -maximum; külön ismeretlen stádium; forrás-/publikáció-/500 ms-os korhatár | 948 alapteszt, 48 célzott sanitizer, 29 eredeti adatos/29 natív sanitizer és teljes RDF-lezárási regresszió; 1881 egyező forrás. Időablakos terhelés, teljes kapacitás és teljesítményelfogadás hátravan. |
| Fizikai NPC-alapütés bónuszstádium | Közvetlen natív fegyverdobástartomány, majd célpontfüggő Done/Taken; spellágak elkülönítve; változatlan játékállapot | 944 alapteszt, 44 célzott sanitizer, 29 eredeti adatos/29 natív sanitizer és teljes RDF-lezárási regresszió. Új API; mapoldali bekötés, időablakos terhelés és teljes kapacitás még hátravan. |
| Közvetlen NPC-spell csapat-/célpontadat | Aktuális saját map/NPC/spell/effect/kiosztott tank/fázis/HP; külön ismeretlen stádium; forrás-/publikáció-/500 ms-os korhatár | 939 alapteszt, 39 célzott sanitizer, 29 eredeti adatos/29 natív sanitizer és teljes RDF-lezárási regresszió; 1881 egyező forrás. Időablakos terhelés, teljes kapacitás és teljesítményelfogadás hátravan. |
| Közvetlen NPC-spell bónuszstádium | Natív generic/physical SchoolDamage Done/Taken; Ringing Slap külön a melee/weapon-úttól; korlátos, állapotot nem módosító megfigyelés | 935 alapteszt, 35 célzott NPC-sanitizer, 29 eredeti adatos/29 natív sanitizer; 64 referencia natív futásonként, normál+heroic adatokkal. Még nincs üzemi map-/időablakos terhelés- vagy kapacitásbekötés. |
| Natív homebind-visszatérés | Egy megadott hiányzó mentett pont mellett saját homebind; négy további saját mentett pont; öt valódi megérkezés és felszabadítás | 930 alapteszt és eredeti normal World; független naplóban négy SavedEntry és egy NativeHomebind, mind map0. A ponteltűnés keletkezése, heroic és teljes hibamátrix hátravan. |
| Natív DB-hibák lezáráskor | Eltérő vezetőadat feloszlatás előtt; árva tagsági sor eredeti Disband után; foglalások megtartása a javításig | 930 alapteszt és eredeti normal World; két valódi recovery-próbán át blokkolt elengedés, majd Released59/Clear1. Egy hiányzó jutalomértesítéssel együtt. Teljes hiba-/restart-/heroic mátrix hátravan. |
| Hiányzó RDF-jutalomértesítés kezelése | Az öt natív FINISHED bot és független bossállapot külön a 0–5 opcionális értesítéstől; botonkénti ismeretlen jutalom a tartós naplóban | 930 alapteszt, 22/123 célzott sanitizer, 16 DB/16 DB-sanitizer és két eredeti normal World. Valódi egybotnyi NO_PLAY_TIME-hiány mellett öt kilépés, Released59/Clear1 és öt felszabadult foglalás. Végső jutalomdelta és további ágak hátravan. |
| Natív törlés előtti/utáni lezárási ellenőrzés | Pontos natív DB-csoport/tag/RDF adatok a Disband előtt, ugyanahhoz a futáshoz/művelethez kötött tényleges DB-hiány utána; memóriabeli hiány önmagában elégtelen | 928 alapteszt, 123 célzott sanitizer, 16 DB/16 DB-sanitizer és eredeti normal World: öt bot felszabadul, Released14/revízió59, Clear1. Teljes hiba-/restart-/heroic mátrix hátravan. |
| Natív csoportadatok aszinkron olvasása | Korlátos, típusos olvasó; csoport/tag/RDF adatok; hiány/árva adat/Unknown megkülönböztetése; frissesség és leállítás | 927 alapteszt, 122 célzott sanitizer, 15 DB/15 DB-sanitizer. A törlés előtti/utáni lezárási bekötés és a teljes eredeti karakter-DB World-próba hátravan. |
| Rendezett natív csoportlezárás | Öt tartós exit-ACK után külön cleanup-szándék, eredeti Disband, tényleges natív hiány és pontos DB-/lease-egyeztetés után modul DB-/RAM-felszabadítás | 924 alapteszt, 119 célzott sanitizer, 11 DB/11 DB-sanitizer és normal World: Released14/revízió59, Clear1, öt felszabadult bot. Natív karakter-DB törlési ACK/restart, heroic teljes út és autonóm clear hátravan. |
| Botonkénti natív visszatérés | Saját mentett pont/homebind, tartós exit-szándék, egyszeri natív hívás, tényleges megérkezés után DB-ACK; DPS/tank/healer sorrend | 923 alapteszt, 118 célzott sanitizer, 8 DB/8 DB-sanitizer és friss World: öt valódi visszatérés, revízió57. Csoportfeloszlatás/elengedés és teljes autonóm clear még nincs. |
| Natív lezárás összekötése | Független aktuális instance-adat + öt befejezett RDF-bot + öt eredeti értesítés → DB-visszaigazolt Completed/Returning | 918 alapteszt,20 megfigyelő-sanitizer,8 DB/8 DB-sanitizer és friss World. A bossállapot tesztelőfeltétel; tényleges exit és teljes autonóm clear nincs igazolva. |
| Lezárt futás és tartós eredmény | Befejezett RDF esetén harci kontextus leáll, tulajdon/jutalomadat megmarad; típusos Completed-adatbázisművelet | 912 alapteszt,8 natív DB/8 sanitizeres DB és friss RDF World. A natív eredményhez kötött automatikus Completed és a kilépési életciklus még bekötendő. |
| Natív RDF-jutalom megfigyelése és lezárt tulajdon | Eredeti packet hook, bot-/futás-/instance-azonosság, ismétlésvédelem; eredeti befejezett backend-állapot felismerése | 912 alapteszt,14 célzott sanitizer és friss RDF World öt eredeti értesítéssel. A lezárás tesztelőfeltétel; nincs ebből autonóm clear, végső jutalomdelta vagy kilépés. |
| Periodikus statisztika | Dungeon-/raid- és aktivitásadatok a meglévő botnaplózásban; frissesség és szereplőazonosság | Az alap megvan; a teljes üzemi és teljesítményelfogadás hátravan. |
| Közös AI-vezérlés | Kiosztott feladatok, erőforrás-/cooldown-foglalások, kézi/vészhelyzeti végrehajtás, elavult feladatok visszavonása | Ellenőrzött alap; az összes vállalt képesség és helyzet még nincs lefedve. |
| Support | Tankra célzott MD/Tricks; natív Infest által indított Divine Guardian; healerigényhez kötött Mana Tide és Innervate | Több eredeti cast/aura/proc/totemfolyamat igazolt. A teljes supportkör, rotáció és raidbeosztás hátravan. |
| Csapatösszeállítás | 5/10/25 fős szerep-/képességalapú tervező, alcsoportok, aktív build megfigyelése | Megadott alkalmas jelöltekből működik. A tulajdon-/staging-/recovery-/readiness-keretek már 10/25 főt is kezelnek; négy natív raidmegfigyelési eset igazolt. A teljes raidindítás és végrehajtás még nincs kész. |
| Tank-/offtank-szerepforrás és index | Közös encounter-getterek és PlayerbotAI fő-/offtank-predikátumok, tanklétszám és index instance-ban aktuális helyi/session/szerepforrásból; assistant-elsőbbség, stabil GUID-sorrend, rögzített MT mellett halálkori stabil vagy külön élőkre tömörített index; egyetlen élő bot főtank | Két külön 3-as natív hibareprodukció, majd 15 natív/15 célzott sanitizer és két kontrollált World-regresszió. A főtank-GUID hívások megfigyelőt adnak át. Nem teljes raidbeosztás/role-swap vagy minden hívóhely csoportbejárásának javítása. |
| Natív belépési szint | A saját instance map-readinesse a core aktuális minimumát/maximumát és ignore-level/GM-viselkedését követi; a generikus policy explicit 80-as alapértéke megmarad | Három valódi natív hibareprodukció, majd 13 natív/13 sanitizeres eset, 10 modell-sanitizer és két World-regresszió. UK normal map-minimum65, heroic80; a külön RDF-jogosultság nem változik. Nem teljes progression/gear/lockout vagy harci alkalmasság. |
| Jelöltfelmérés | Korlátos világoldali gyűjtés; mapoldali foglaltság/readiness; élő futás lekérésének védelme | Komponenstesztekkel és célzott sanitizerrel ellenőrzött. A hiányzó harci kapacitás Unknown; kész Ready profil még nincs. |
| Szerepkörös felszerelés | Natív használhatóság/tartósság; warrior/paladin tank tényleges pajzsa a tervezésben, gyűjtésben és map-readinessben | Tényleges pajzs/proficiency/level/ownership/durability-próbák és célzott sanitizer igazolt. Nem teljes gearminőség vagy teljesítménymodell. |
| Aktív harci működés | Passzív/üres motor kizárása; hiányzó/hibás stratégiaadat Unknown; passzív harci változáskor azonnali jogosultság-visszavonás | Három előzetes hibareprodukció és 27 célzott sanitizer igazolt; nem kész teljesítmény-/kapacitásmodell. |
| Területi célpontszámlálás | Gyorsítótárazott támadók friss map/fázis/jelenlét/támadhatóság/baráti viszony szerinti ellenőrzése és egyedi GUID-számolása; a stratégiai kizárások megmaradnak | Öt natív hibareprodukció, kilenc kontroll, majd 14/14 natív és célzott sanitizeres eset. Alapvető friss alkalmasság; nem teljes spellfüggő láthatóság/immunitás/PvP/geometria vagy friss támadókeresés. |
| Mind Sear és sugármegfigyelés | Natív csatornacélpont és saját aura, ranghelyes sebzési segédspell sugara, elsődleges célpont kihagyása; állapotot nem módosító sugárszámítás | Három tiszta hibareprodukció, majd 29 natív kontroll/négy sugárteszt, külön sanitizer és kontrollált Keleseth. Töltetes sugármódosító vagy hiányzó adat Unknown; nem teljes Shadow-rotáció vagy friss támadófelderítés. |
| Csatornázott földi AoE | Blizzard, Rain of Fire, Volley és Hurricane közös natív rang-/saját aktuális földi effektuskezelése; map/caster/phase és érvényes geometria; kötött megszakítás | 23 natív/23 célzott sanitizeres eset és kontrollált Keleseth normal. A másik három kasztnál az eredeti cast és a típusos megszakítás igazolt, teljes automatikus harci rotáció nincs. A Mind Sear külön célpontközpontú adaptert használ; teljes rotáció/felderítés/kapacitás még nincs. |
| Aktuális mage-sebzésszázalék konkrét NPC-re | Natív fagyott/glyph/szint-, Torment the Weak és Molten Fury feltételek; szerephez, tanult spellhez és belépőőrhöz kötött rövid életű adat | 7 szintetikus natív/4 jelentésteszt; módonként 6 eredeti Frostbolt/őr-referencia. Nem tényleges talent/glyph-cast, végső sebzés, rotáció vagy DPS-/kapacitásmodell. |
| Aktuális sebző spell power és mage Done-tartomány | Natív iskola/item/stat/AP, tanult rangú együttható, százalék/spellmod-sorrend; célponthoz és effecthez kötött adat | 5 új power-/6 Done-/3 jelentésteszt; eredeti 42842 Frostbolt és két UK-őr, 192 natív referencia/kontroll. Nem végső sebzés, tényleges mage-cast, rotáció vagy DPS-/kapacitásmodell. |
| Aktuális mage célpontoldali Taken-tartomány | Natív iskola/caster/mechanika/fix bónusz, erősebb pozitív/negatív választás, együttható és cap/bypass-sorrend; Done-hoz kötött adat | 8 új runtime-/3 jelentésteszt; eredeti 42842 Frostbolt és UK-őrök, 192 natív referencia/kontroll. Nem végső sebzés, tényleges mage-cast, rotáció vagy teljes kapacitás. |
| Natív statisztikák ellenőrzött lekérése | Közös AP-prefixellenőrzés; iskolánkénti damage/healing power; natív pajzsblokkolás biztonságos konverziója | 6 új teszt és 3 régi regresszió; érvényes értékek natív egyezése, hibás bemenetnél Unknown és helyreállítás. Nem gear-/DPS/HPS-kapacitás. |
| Natív játékos fegyversebzés-bemenet | Külön első/AP- és második sebzésrész, iskola és natív egész dobástartomány az aktuális readiness-mintában | 768 natív dobás, három új modellteszt; World-módonként 480 felszerelt szereplős kontroll. Nem végső sebzés, támadási jogosultság, DPS/HPS vagy teljes kapacitás. |
| Instance-csapat megőrzése véletlen teleportnál | A szintlépéses/közvetlen és végső véletlen áthelyezési utak is használják a meglévő aktuális instance-/corpse-csapatvédelmet | Valódi UK→Dalaran hibás futás megőrizve; módonként 15 közvetlen natív belépési kontroll; World-helyzet/csoport/gear/HP/power/homebind ellenőrzés. Nem teljes raid/restart/emberes életciklus vagy új utazási jogosultság. |
| Natív belépőőr-alapterhelés | UK eredeti őrpárjából származó aktuális szint/élet/sebzés/iskola/fegyveradat; élő forrásonként egy nem kritikus alapütés a saját tank map-readinessében | 8 forrásmodell-szerződés, normal/heroic eredeti őrök és két map-oldali 1 HP-s határeset, 8 natív/8 sanitizeres regresszió, két World-próba. Ez az első tartalomból képzett aktuális alapkomponens; nem teljes boss-/crit-/extraattack-/rotáció-/kapacitásmodell vagy csoportalakítás előtti provider. |
| Natív támadási időköz és időablakos őralapterhelés | A játékos és az eredeti UK-őr tényleges natív resetidőköze, két kerekítéssel; megadott, legfeljebb 120 s-os ablak alapütései | 8 szerződés, 48 natív resetreferencia, normal/heroic eredeti őrök és 13 natív/13 sanitizeres kontroll, két World-regresszió. A termékkód nem állít időzítőt; a mostani map-provider továbbra is egy azonnali alapütést vizsgál. A valódi kill-időablak és teljes harci kapacitás még hátravan. |
| Tervezett bejövő sebzés | Opcionális, explicit ütés-/sebzés-/páncélalkalmassági terv és megmaradó élet ellenőrzése; natív páncélképlet, ütésenkénti kerekítés, 64 bites összeg | 10 szerződés és 120 megadott natív referenciakombináció, 11 célzott sanitizeres eset. Nem tényleges bossütés, jövőbeli statgarancia vagy termékkódbeli tank/heal/DPS-kapacitásmodell; a teljes encounter-workload-provider még hiányzik, az első natív belépőőr-alapkomponens külön sorban szerepel. |
| Tervezett manaigény | Opcionális, explicit cast-/aurapéldány-/fenntartásiidő-terv összköltsége és maradékmanája a pull-readinessben | Túlcsordulás, hiányzó/speciális adat és spellelnevezési kettőzés védett; a natív teljesítmény-/cooldown-kapuk megmaradnak. Termékkódbeli workload-provider és tartós DPS/HPS-/mana-modell még nincs. |
| Spellidő és periódusköltség | GCD, castfoglaltság, csatorna-/idézési idő és általános másodpercenkénti auraköltség a readiness-adatban; túlcsordulás helyett Unknown | Natív Evocation-csatorna és Gargoyle-runicdrain, plusz DG/Tide/MD/Tricks regresszió. Health Funnel külön költségadaptere és a teljes tartós kapacitás még hiányzik. |
| Spell-erőforrásigény | Külön pillanatnyi és aktuális kedvezmények nélküli natív castköltség a readiness-adatban; a felárak megmaradnak | Öt új szintetikus szerződés, 10 kaszt és az eredeti Power Infusion aurájának megfigyelése ellenőrzött. Ez nem tartós DPS/HPS-, regeneráció- vagy mana-kapacitásmodell. |
| Aktuális heal-absorb és feltételes HP/overheal | A konkrét címzett iskolának megfelelő pozitív elnyelőaurái; külön taken/kritikus bemenet, maradék heal, változatlan állapotra számolt HP-növekedés és túlgyógyítás; signed köztes összeadások védelme és értékadatok konzisztencia-ellenőrzése | 8 új modell-szerződés, 5020 tartományminta, 32 natív absorb/DealHeal referencia és 64 valódi eredeti healcast négy HP-hiánnyal; 808 alapteszt, 82 modell-sanitizer, 19 natív/19 sanitizer és két aktuális World-kontroll. Nem végső script-/auralevétel-/AI-/proc-eredmény vagy teljes kapacitás. |
| NPC támadói bónuszok a konkrét kijelölt tankra | Aktuális fegyveres bemenet, lénytípus-/AP-/állapotbónuszok; korlátos célponti adat az instance readinessében | Natív összehasonlítás, töltetváltozatlanság, túlcsordulás, forrás/szerep/frissesség és normal/heroic eredeti őrök ötfős keretben. A célpontoldali módosítók már külön sorban szerepelnek; végső sebzés és teljes kapacitás még hátravan. |
| Elkülönített eredeti őrképesség-találatok | Normal/heroic Heroic Strike natív következő ütéses sor/végrehajtás; Ringing Slap külön kontrollált cast; tényleges HP-veszteség, találat/kritikus állapot | Két új natív eset, módonként 32 ütéses és 32 Slap-kérés; megadott eredeti Shield Wall, nulla armor/block és triggerelt költség-/cooldown-kivétel. Nem normál időzítés/mana, bot AI-rotáció, teljes tartós terhelés vagy autonóm pull. |
| Ülő tank elleni natív kritikus őrspellek | Eredeti normal/heroic képességadatok, natív ülő állapot és valódi kritikus találat/HP-veszteség; Heroic Strike sorbaállítás és ütéshelyettesítés megmarad | Két új kontroll; módonként 32 ütéses és 32 Slap-kérés. Nincs közvetlen kritikus találat kényszerítése. Megadott Shield Wall, ülő állapot, magasabb maxHP és triggerkivételek; nem a bot harci felállási reakciója vagy teljes kapacitás. |
| NPC célpontoldali sebzésmódosítók a kijelölt tankon | Iskola-/melee-/caster-/mechanikai százalékok és fix értékek; Cheat Death ratingadat, Shield Wall; natív sorrend és biztonságos konverzió | 13 új runtime-/jelentésteszt; 198 nullás/negatív, 31 összetett módosító-, 31 Cheat Death-referencia és 100 változatlan töltetes megfigyelés; eredeti normal/heroic őrök, megadott eredeti Shield Wall aura és 128 referencia/mód. Nem bot Shield Wall cast vagy végső sebzés/kapacitás. |
| Harci felállás és master testhelyzete | Harcoló bot nem másolja az ülő master pózát; saját natív felállás az akciókésleltetés előtt és közvetlen akcióbelépésnél | Előzetes reprodukció, majd megerősített852 teszt/1 hibás eset/2 hibás testhelyzet-állítás; javítás után 853 alapteszt és127 célzott modellkontroll. Békés követés és négy pose/delay-környezet megmarad. A master megadott headless szereplő; nem csatlakozott emberi jogosultság- vagy teljes vehicle/CC-játékmenet elfogadása. |
| Aktuális NPC-fegyverszázalékos sebzési köztes érték | A valódi főkézfegyver minimum–maximum adatai és a képesség százaléka; natív lebegőpontos és egészre alakítási sorrend | 1875 teljes kis tartománybeli,57 kerekítési határ-,256 natív véletlen fegyverroll-referencia; eredeti normal/heroic őrök. Nem végső sebzés, kritikus/találati modell vagy teljes bejövő terhelés. |
| Aktuális iskolazár a support- és pull-readinessben | Külön iskolazár-adat, natív iskola-/tiltástípus-kezelés; azonnal szükséges zárolt képesség kizárása akkor is, ha nincs spellcooldown | Előzetes hibareprodukció,27 natív referenciakombináció/2700 olvasás, snapshot-/policy-kontrollok és eredeti normal/heroic Ringing Slap. Nem silence-aura-, teljes castadmission-, pontos lejárati vagy rotációs modell. |
| Natív castmegszakítás és Holy school lock | Az eredeti normal/heroic őr saját ütemezett Ringing Slapje megszakítja a célpont megadott, normál idő-/manaköltségű Greater Heal castját; találati állapot és valódi iskolazár ellenőrzése | Mindkét módban kötelező pozitív megszakítási és school-lock eredmény; 23 natív/23 célzott sanitizer, 816 alapteszt és korábbi pontos körű 90 modell-sanitizer/két World. Nem pontos lejárati/időablak-modell, bot-healrotációs helyreállás vagy teljes kapacitás. |
| Eredeti őr-AI tényleges spellvégrehajtása | Normal és heroic UK-őr eredeti SmartAI-ja, teljes natív tickek és ismétlődő Heroic Strike/Ringing Slap; megadott célpont és kezdő aggro mellett saját spellválasztás, valódi összesített HP-veszteség | 2 új kontroll, módonként 1000×25ms natív tick és valós várakozás; nincs kézi NPC-cast vagy megadott sebzés. 23 natív/23 célzott sanitizer, 816 alapteszt és korábbi pontos körű 90 modell-sanitizer/két World. Nem automatikus pull, elkülönített abilitysebzés, interrupt-/kapacitásmodell vagy clear. |
| Aktuális NPC SmartAI-spellforrás | Az adott NPC natív, nehézség szerint szűrt eseményei és tényleges időzítői; külön fegyversebzés-százalék, sebzési alap és interrupt effektus; korlátos, csak olvasó forrás és feltételes ütemezési felső korlát | 8 új modell-szerződés/192 natív alapreferencia; eredeti normal/heroic UK-őrök 2/2 forrással, módonként 4 ütemezett adattal és 64 natív alapreferenciával; 816 alapteszt, 90 modell-sanitizer, 21 natív/21 sanitizer és két World-kontroll. Nem tényleges abilitycast, végső sebzés/megszakítás vagy teljes kapacitás; a meglévő baseline továbbra is csak alapütés. |
| Feltételes kritikus healstádium | Külön olvasó kritikus bónuszmódosító; natív egész felezés, float/kerekítés, pozitív bónusz és kritikus-heal aura; korlátos tartomány öncélpontra és a tényleges healer→tank párra | 8 új modell-szerződés, 16+301 natív skalárreferencia és 64 valódi kontrollált kritikus healcast 16 eredeti alacsony/magas rangon; 74 modell-sanitizer, 18 natív/18 sanitizer, két World-regresszió. Nem kritikus esély, végső script/absorb/effektív heal vagy teljes HPS-kapacitás. |
| Csoportfeloszlatás akcióvárakozás közben | A megváltozott csoportazonosító korai ellenőrzése frissíti a szerepet a pihenési/cast-várakozás előtt; stabil csoportnál marad a szokásos irányítókezelés | Tényleges harc utáni hiba, majd külön 30 másodperces késleltetéses reprodukció változatlan 15 másodperces küszöbbel; a javított natív szerepváltás mellett az akciókésleltetés aktív marad. Nem teljes emberes/controller-/restart-életciklus. |
| Fázis és mellékhatás nélküli support-lefedettség | Közös tényleges fázisbit; DG/Tide tervezőben olvasó sugárszámítás; Tide-nál külön bizonyított hiány, lefedettség és ismeretlen állapot, az utóbbi visszatartja az új automatikus kiosztást/castot | Két előzetes hibareprodukció; 343 fázismetszet, töltetfoglalás-változatlanság, hiányzó/ismeretlen forrás, valódi totem és négy pulzus; 66 célzott modell-sanitizer, 17 natív/17 sanitizeres kontroll és két World-regresszió. Nem teljes kapacitás vagy autonóm clear. |
| Konkrét healer→tank natív healadat | Az öncélponti adat helyett a kiosztott healer és tank tényleges identitásához/epochjához, rangjához, csoportjához, mapjéhez és fázisához, HP-jához és időpontjához kötött done/taken tartomány; korlátos map-oldali gyűjtés | 6 natív modell- és 3 publikációs szerződés, 4 10/25 fős normal/heroic natív mappróba megadott csapattal 4/8 párral; 11 natív/11 sanitizeres regresszió, két World-próba. Nem végső heal/crit/absorb/overheal/rotáció vagy teljes HPS-kapacitás; a readiness ettől nem lesz Ready. |
| Egyszerű heal tényleges natív HP-referenciája | Nyolc eredeti healgyökér alacsony és legmagasabb rangja; 16 rangváltozatban összesen 64 valódi, kontrollált triggered cast HP-növekedése a done/taken tartományban; termékkód-változás nélkül | 7 natív/7 célzott sanitizeres eset. Megadott SP1111, nullázott critmezők, nagy HP-hiány, eredeti49-es modell és köztes World-tick nélküli próba. A triggered flag megkerüli az időzítést/költséget; nem teljes AI-rotáció, mana/HPS-kapacitás, crit/overheal/HoT vagy tetszőleges scriptelt végrehajtás. |
| Aktuális direct heal natív taken-stádium | Külön tartomány a címzett heal-százalékaiból, fix iskolabónuszából, saját szint-/spellmódosítóiból, a casterhez kötött HoT-/received feltételekből és a natív műveletsorrendből; külön öncélponti adat | 9 modell-szerződés/sanitizer, 16 eredeti alacsony/magas rang és esetenként 16 referencia, 6 natív/6 sanitizeres kontroll, két World-regresszió. Töltetes/veszélyes/ismeretlen scriptadat Unknown; crit/script/overheal/rotáció és teljes HPS-kapacitás még hátravan. |
| Aktuális direct heal natív done-stádium | Tanult rang alapértéktartományából, ellenőrzött healing powerből, class-advertised tagból, ranghelyes SP/AP-szorzóból, szintlevonásból és a natív százalékos/fix műveletsorrendből számolt tartomány; a readiness-ben öncélponti adat | 9 natív modell-szerződés/sanitizer, 16 eredeti alacsony/magas rang és esetenként 16 referencia, 6 natív/6 sanitizeres kontroll, két World-regresszió. Még crit/taken/script/overheal/rotáció és teljes HPS-kapacitás előtti stádium. |
| Aktuális célpontfüggő heal-százalék | A négy healer spellcsalád tanult direct/periodikus healjének natív százalékos stádiuma; helyi map/fázis/élet és korlátos aurabejárás; a readiness-ben külön öncélponti adat | 8 natív modell-szerződés/sanitizer, Test of Faith HP-küszöb, töltetváltozatlanság; 4 eredeti healer család másik aktuális címzettel és 5 natív/5 sanitizeres kontroll, két World-regresszió. Nem végső heal/crit/taken/script/rotáció/HPS vagy másik célpontra átemelhető/későbbi állapotra biztosnak tekinthető adat. |
| Becslőfüggvények közös módosító-érintettsége és cooldown-határok | Hat preview-hurok közös, külső hookot nem futtató natív family/mask/early-exit vizsgálata; a cooldown natív float/fix/kerekítési sorrendje, nullaszorzós kihagyása és ellenőrzött számtartománya; hibás duration abs védelme | 10 új szerződés, 36 natív referencia és mind a 46 capability eset sanitizerrel; 6 eredeti spelladatos/6 natív sanitizeres kontroll és két World-regresszió. Töltetes/ismeretlen hook/veszélyes adat Unknown; nem teljes scriptvéglegesített cooldown, rotáció vagy harci kapacitás. |
| Spellmódosítók olvasó számítása | A tanult rang bónusz-/közvetlen-/periodikus spellmódosítóinak natív összeadási, szorzási és fix tag-sorrendje; valódi konténerbejárás, korlátos értékmásolat | 10 natív modell-szerződés és célzott sanitizer, 4 eredeti spelladatos/4 natív sanitizeres eset, két World-regresszió. Töltetes/hibás adatnál Unknown előrejelzés, a nyers rangadat megmarad. Nem teljes kaszt-/célpont-/scriptmódosítás vagy végső sebzés/heal/kapacitás. |
| Ranghelyes spellszorzók | A tanult rang natív iskolája, sebzésosztálya, három kliensszorzója, aktuális szintlevonása és opcionális négy DB-szorzója; saját rang előbb, alaprangsor csak natív fallback esetén | 7 szintetikus/72 natív szintreferencia; 4 eredeti spelladatos eset, köztük 4 eltérő alacsony/magas rangpár, Retribution Aura-fallback és hiányzó override. Külön sanitizeres ellenőrzés és két World-regresszió. Ez még bemenet, nem végső sebzés/heal vagy teljes DPS/HPS-kapacitás. |
| Spellhatás alapértéke | A tanult rang három opcionális hatásának natív szint-/kocka-/combo-/módosítófüggő tartománya; külön alap periódusmetaadat | 9 célzott sanitizeres szerződés, 10 kaszt eredeti rangjain végzett natív referencia-összehasonlítás, két natív/2 sanitizeres kontroll. Nincs RNG/procfogyasztás. Ez alapadat, még nem végső sebzés/heal, rotáció vagy harci kapacitás. |
| Harci spelladatok | Tényleges aktív, megtanult támadó/gyógyító/erőforrás-spellgyökerek korlátos megfigyelése; ismert legmagasabb rang, natív cast/cooldown/power és item/form tények | Tíz kaszt eredeti ranglánca, négy periodikus/absorb/mana-gyökér és 58 szintetikus szerződés ellenőrzött. 64 általános tény, 4096 spellbook-bejegyzés korlát; részhalmaz, nem teljes repertoár vagy DPS/HPS-kapacitás. |
| Szervezés és RDF | Aszinkron tartós futás/foglalás, natív group/LFG, proposal, érkezés, instance-tulajdon és visszavonható vezérlés | Natív tesztekben működő részfolyamatok. A random kérésépítő és discovery→planner→beadás kódút bekötve, beadás előtt pontos csapatforráshoz kötve; hiányzó kapacitás/csapatlefedettség és Declared profilok miatt még nem indul valódi automatikus futás. A pozitív automatikus natív ág nincs igazolva. |
| Evés, ivás, ellátás | Eredeti conjure, étel/víz/refreshment, készletmegőrzés, item-split, trade és natív használat/pihenés | Kontrollált ötfős világpróbában tényleges ellátás, heal és erőforrás-helyreállítás; a sérülési tesztbemenet külön megadott. |
| Healer pihenése saját futáson kívül | Nyugodt helyi, irányító nélküli headless dungeon-/raidcsapatban a healer a meglévő 70%-os mana-felkészülési küszöb alatt ivást kérhet | 7 natív és 7 célzott sanitizeres eset; teljes heroic UK-bosssorozat és saját RDF-regresszió. Emberi tag/irányító, harc, saját futásfoglalás, hiányzó víz és DPS/kültéri esetek védettek. |
| Egészség felkészülése saját futáson kívül | Nyugodt helyi, irányító nélküli headless instance-csapatban rendes evési igény a változatlan 90/80%-os küszöb alatt | 17 natív/17 célzott sanitizer és kontrollált heroic/RDF-regresszió igazolt. Nem teljes emberes csapat-/gear-/kapacitáskezelés vagy autonóm clear. |
| Közös gyógyítás/manasegítség | Heal, shield, healer-mana és védelem helyi map/fázis/jelenlét alapján; focus-heal és párhuzamos heal-cast felismerése | 5/10/25 fős vegyes natív kiválasztás, célzott sanitizer és ötfős világpróbák igazoltak. Nem teljes raid-HPS/taktika/admission vagy az összes régi célpontválasztó átírása. |
| Általános party-/res-célpontválasztás | Instance-ban helyi, aktuális map-/fázis-/jelenlétalapú közös kiválasztás; a spell-/aura-/corpse-predikátum előtt ellenőrzött szereplők; master/healer/tank/egyéb sorrend és natív range/LOS | Három natív 5/10/25 hibareprodukció, majd 6 natív/6 sanitizeres eset, kontrollált Keleseth és saját RDF-mozgási kontroll. Megadott holttestállapoton célpontválasztás igazolt; battle-res cast/koordináció/elfogadás hátravan. A külön tank-/snare-forrásjavítások a saját soraikban szerepelnek. |
| Mozgásakadályozott társ kiválasztása | A külön snared-target érték is helyi, aktuális instance/map/fázis/jelenlét alapján választ; a legközelebbi alkalmas társ, az önmaga kizárása és a natív LOS megmarad | Három natív 5/10/25 hibareprodukció, majd 9 natív/9 sanitizeres kiválasztási eset. A root állapot tesztbemenet; root-/Hand of Freedom-/dispel-cast vagy teljes kasztrotáció nincs ebből igazolva. |
| Halál és visszatérés | Natív halál/release, UK temetőtől gyalogos visszatérés, eredeti instance-belépés/ACK és saját futáshoz kötött jogosultság | Több kontrollált wipe-/visszatérési eset működik. Minden instance, restart, AI-csere és vegyes csapat még nincs lefedve. |
| Feltámasztás | Eredeti halál/instance és session/fázis; saját futásban eredeti ajánlatból bizonyított régi caster-session natív elutasítása, majd új jogos ajánlat fogadása | 14 natív/14 célzott sanitizer; két új normal/heroic esetben a tényleges dead Engine és meglévő pending-trigger várólistája választja ki az elutasítást, közvetlen decline-hívás nélkül. Eredeti 10 iterációs konfiguráció tesztbemenet. Az új ajánlat elfogadása továbbra is közvetlen natív próba; hiányzó/historikus/cross-map/restart és teljes manuális/vegyes életciklus hátravan. |
| Utgarde Keep | Eredeti őrpár és teljes forrásellenőrzés; őrökhöz igazított gyalogos cél; tankhoz kötött, friss teljes readinesshez és natív melee-kontaktushoz kötött feltételes nyitó művelet; változatlan forrású publikációfrissítés; forge-/boss-részmechanikák | 681 alapteszt, 21 célzott modell/jelentés-sanitizer, 2 natív/2 natív sanitizer és saját RDF-mozgási világpróba. A megadott cached Ready mellett a natív célkiválasztás működik; a friss tényleges nem Ready állapot a támadást megállítja. Pozitív natív opening, kontaktusig vezető pull-mozgás, kapacitás, teljes útvonal és clear hátravan. |
| Pit of Saron | Eredeti Ick/Tyrannus instance-/spawn-/fázisazonosítás; Overlord’s Brand veszélyes támadásainak/castjainak leállítása és tiltása | Natív normal/heroic Brand-proc, reakciómotor, aura-lejárat és célzott sanitizer igazolt. Teljes dungeon/eventlánc és minden periodikus/proc-kölcsönhatás még nincs igazolva. |
| Helyi csapatmegfigyelés | UK/Gundrak/PoS/ToC5 közös, aktuális mapon/fázisban végzett korlátos megfigyelése | Ellenőrzött közös alap, nem a négy dungeon kész mechanikakészlete. |
| Saját csapat védelme | Saját 5/10/25 fős csapatban a bot célzottan segíthet a ténylegesen megtámadott tagnak akkor is, ha ő még nincs harcban; tag/alcsoport/jogosultság egyezése kell | 2 natív UK és 4 raidmód Engine-próba; nyugodt célpont/AoE/taghiány/hibás alcsoport/visszavont jogosultság védett. A raidellenfél és tulajdonhatár tesztbemenet; nincs autonóm raidpull vagy clear. Korábbi külön ötfős World-epizód eredeti ellenfelekkel igazolt. |

## Legutóbbi elkészült és ellenőrzött lépés

**Az UK első őrpárjához már összekapcsolódik a tank, healer és három tényleges frost mage kezdeti becslése.** A friss célpontadat, cast/GCD/foglaltság, még ki nem fizetett mana, várható beérkező terhelés és lehetséges gyógyítás közös, korlátos ablakba kerül. Az aurák hátralévő idejének a megközelítéssel együtt le kell fednie ezt az ablakot.

**998 alapteszt, 117 célzott memóriateszt, 34 eredeti adatos és 34 natív memóriavizsgált eset, valamint egy friss teljes RDF-lezárási szerverpróba sikeres; mind az öt bizonyíték 1882 aktuális C++/header/SQL-forrásban pontosan egyezik.** A két új natív eset normal/heroic módon a valós források megfigyelését ellenőrzi; tényleges nyitó küzdelmet még nem.

Az első natív kör mindkét módban két új tesztnél megbukott: a Frostbolt lassító aurájának időtartama tévesen kizárta a normál castidőt. A tényleges hatástípus szerinti javítás és regresszió elkészült; az eredeti hibalisták megmaradtak. A tényleges idézés, csatornázás és hiányzó/eltérő spelladat továbbra is ismeretlen becslést ad. Az első szerverpróba a saját MySQL180s-os indulásán bukott meg, játékmeneti teszt nélkül; az eredeti hibalista megmaradt, az ismétlés azonos forrást és változatlan határidőt használ.

**Ez kezdeti tervezési becslés, valódi harci kalibrálás még hátravan.** A 80%-os sebzés-jóváírás, 75%-os healerhasznosulás, 1,25-szörös érkező terhelés, 3s indulás, 5s megközelítési tartalék és 20%-os erőforrás-/tank-HP-tartalék explicit tervezési feltételezés. Nem garantált jövőbeli DPS/HPS vagy túlélés.

A teljes readiness, a saját kontaktusig vezető megközelítés/húzás, az előzetes jelöltkapacitás, a teljes útvonal és az autonóm clear továbbra is hátravan. A becslés nem emel profilt Ready állapotba, és önmagában nem engedélyez húzást. A friss RDF-lezárási regresszió öt valódi visszatérést, natív feloszlatást és DB-ellenőrzött felszabadítást igazol; a bossállapot és a FinishDungeon itt tesztelőfeltétel.

## Korábbi ellenőrzött lépés — castkezdés és manafoglalás


**A gyógyítási ablak már a tényleges kezdőkésleltetésből és a meglévő manafoglalásból számol.** Az aktuális cast/csatornázás és a spell saját hátralévő GCD-je késlelteti az új heal kezdetét. A még ki nem fizetett előkészített mana költsége külön foglalás: a tartalékon felül ezt is levonjuk az új castok keretéből. A folyamatban lévő heal eredményét nem írjuk jóvá előre. Ismeretlen foglaltságból vagy manaköltségből nem lesz nulla késleltetés/költség.

**991 alapteszt, 110 célzott memóriateszt, 32 eredeti adatos és 32 natív memóriavizsgált eset, valamint egy friss teljes RDF-szerverpróba sikeres; mind az öt bizonyíték 1881 aktuális C++/header/SQL-forrásban pontosan egyezik.** Nyolc eredeti Greater Heal-helyzet és egy eredeti Evocation csatornázás aktuális timerét/költségét/poolját figyeljük meg; esetenként 100 ismétlés nem változtat timeren, manán vagy caston. A későbbi új heal beérkezése és a manakeret határesetei külön ellenőrzöttek.

Az első célzott memóriakör 108 hibátlan állítás után a régi EmergencyCast tesztfixture felszabadítási hiánya miatt megbukott. A fixture a modul meglévő tulajdonolt alapját használja; memóriavizsgálatot nem kapcsoltunk ki. Az előzetes 989/32/32 eredmények és az eredeti leak-hibalista megmaradtak.

Az első RDF-próba a saját MySQL 180 másodperces indítási határidején bukott meg, World-teszt nem futott. Az eredeti hibalista megmaradt; az ismétlés azonos forrással, fixture-rel és változatlan határidővel készült.

**A teljes csapatkapacitás és a saját húzás még nincs kész.** A további tényleges DPS/HPS, rotáció/kalibrálás, jövőbeli overheal/módosító-/célpontváltozás és teljesítményelfogadás hiányzik. A korábban feltárt core nyers SQL-mező igazítási probléma külön nyitott tétel. A friss lezárási regresszió öt valódi visszatérést, natív feloszlatást és DB-ellenőrzött felszabadítást igazol; a bossállapot és a FinishDungeon itt tesztelőfeltétel.

## Korábbi ellenőrzött lépés — összekötött gyógyítási és terhelési ablak


**Összekapcsolódott a friss gyógyítói cast-/manabecslés és a UK-nyitó terhelés.** Ugyanabból a mapoldali megfigyelésből érkezik az aktuális rang, a spellfeltétel/iskolazár, a mana és a cast/GCD. A számítás külön mutatja az időbe beleférő és a 20% manatatartalék mellett kifizethető castokat, a jelenlegi absorb utáni gyógyítási lehetőséget, valamint a tank névleges HP-tartalékát az első heal előtt és az ablak végén. A tank pillanatnyi teljes HP-ja nem jelent nulla gyógyítói kapacitást. A Ringing Slap áldozatot célzó megszakítása nem tiltja le automatikusan a külön gyógyítót.

**984 alapteszt, 103 célzott memóriateszt, 31 eredeti adatos és 31 natív memóriavizsgált eset, valamint egy friss teljes RDF-szerverpróba sikeres; mind az öt bizonyíték 1881 aktuális C++/header/SQL-forrásban pontosan egyezik.** Nyolc eredeti normal/heroic maphelyzet a 48063-as Greater Heal natív manaköltségét/castidejét és az összekötött becslést is ellenőrzi. Az első tesztkör négy hibája javítva; a sikertelen bizonyíték megmaradt. Az eredeti 500 ms-os korhatár és az új publikáció frissességi követelménye nem változott.

A natív memóriavizsgálat egy core-oldali nyers SQL-mező igazítási problémáját is feltárta egy közös sablonhíváson keresztül. A modul időzítési értékei érték szerinti másolást kaptak; ellenőrzést nem kapcsoltunk ki. **A [core nyersmező-olvasásának](https://github.com/mortoize/azerothcore-wotlk/blob/0f6350f552cd8d99d011cc7df4dc2b5d05556c29/src/server/database/Database/Field.cpp#L195) javítása külön nyitott tétel**, a célzott vizsgálat nem teljes core-memóriaelfogadás. A javítás miatt megszakított előzetes World-próba és az eredeti hibalista megmaradt.

**Ez még részbecslés, nem teljes HPS-/DPS-/csapatkapacitás.** Szabad kezdő casthelyzetet feltételez; az aktuális cast/csatornázás és a GCD hátralévő idejének kezdőkésleltetése még bekötendő. A tényleges jövőbeli overheal, script/módosító-/célpontváltozás, teljes rotáció és harci kalibrálás még hiányzik. A saját húzás és küzdelem nincs ettől engedélyezve. A teljes autonóm normal/heroic dungeon és 10/25 fős raid-clear továbbra sincs kész. A friss lezárási regresszió öt valódi visszatérést, natív feloszlatást és DB-ellenőrzött felszabadítást igazol; a bossállapot és a FinishDungeon itt tesztelőfeltétel.

## Korábbi ellenőrzött lépés — aktuális kritikus esély és névleges terhelés


**Elkészült az aktuális natív kritikus esély megfigyelése és a külön névleges számítás.** A fehér ütés és a fizikai közelharci spell saját natív útja külön marad; a rating-/defense-/auradatok ellenőrzése megelőzi a getterhívásokat. Az ülő/alvó célpont, a kritikus találatot tiltó jelző és a crushing lehetősége külön adat. A megfigyelés nem sorsol találatot, nem varázsol, nem sebez és nem fogyaszt módosítót.

A meglévő nagy terhelési becslés mellett külön érték számol a normál aktuális támadásidővel és a megfigyelt kritikus eséllyel. Hiányzó kritikus esélyadatból, nem kezelt crushingból vagy kevert célpontpózból nem készül névleges érték. A számított adatot és eredeti forrását publikáláskor/visszaolvasáskor is ellenőrizzük.

**976 alapteszt, 95 célzott memóriateszt, 31 eredeti adatos és 31 natív memóriavizsgált eset, valamint egy friss teljes RDF-szerverpróba sikeres; mind az öt bizonyíték 1881 aktuális C++/header/SQL-forrásban pontosan egyezik.** Az öt új runtime- és három vezérlőteszt 20 natív szint-/defense-referenciát, 100 állapotváltozás nélküli megfigyelést, póz-/spell-/számhatár-/forráspróbát és külön kritikus kimenet-összegzést tartalmaz. Natív futásonként 48 mapoldali esélyadat és 384 izolált álló/ülő spellreferencia ellenőrzött. Az első fordítás típushelyességi hibái javítva; a sikertelen, tesztet nem futtató bizonyíték megmaradt.

**A névleges érték továbbra is aktuális állapotra épülő részbecslés.** Minden névleges támadás találatát feltételezi, a találati/elkerülési tábla, a tényleges jövőbeli parry/extraütés-gyakoriság és a módosítóváltozás nem teljes. A teljes HP-/gyógyítás-/mana-/csapatkapacitás, majd a saját UK-húzás és küzdelem következik. A teljes autonóm normal/heroic dungeon és 10/25 fős raid-clear továbbra sincs kész.

A friss szerverpróba öt valódi visszatéréssel, eredeti csoportfeloszlatással, DB-ellenőrzéssel és Released59/Clear1 lezárással sikeres. A bossállapot és a FinishDungeon itt továbbra is tesztelőfeltétel. Az új kód teljesítményelfogadása külön marad.

## Korábbi ellenőrzött lépés — feltételes UK-nyitó sebzésablak


**Elkészült az aktuális állapotra épülő UK-nyitó sebzésbecslés első időablakos része.** Alapból öt másodpercet, kifejezett bemenettel legfeljebb 120 másodpercet kezel. A natív támadásidő/parry haste és az eredeti őrspell-ütemezés alapján a Heroic Strike a helyettesített fehér ütés helyére kerül; a Ringing Slap külön tétel. A három célpontadat-útnak ugyanarra a tankra, HP-ra és páncélra kell mutatnia. A számított adatot publikáláskor és visszaolvasáskor is ellenőrizzük; az új publikáció nem frissíti a régi megfigyelés korát.

**968 alapteszt, 87 célzott memóriateszt, 31 eredeti adatos és 31 natív memóriavizsgált eset, valamint egy friss teljes RDF-szerverpróba sikeres; mind az öt bizonyíték 1881 aktuális C++/header/SQL-forrásban pontosan egyezik.** A hat új vezérlőteszt a helyettesítési kimeneteket, időhatárokat, parry haste-et, hibás/kevert forrásokat és a módosított/elavult származtatott adatot ellenőrzi. Nyolc eredeti normal/heroic maphelyzet 16 NPC-időablakot vizsgál. Az eredeti castflag1 pontosítása a végleges natív próbák előtt megtörtént.

**Ez még feltételes stádiumterhelés:** a jelenlegi módosítók változatlanságával számol. Az extratámadások, a jövőbeli módosítóváltozás, a végső HP-hatás, a találati/kritikus valószínűség és a gyógyítás/mana/csapatkapacitás még nem teljes. A korábbi komponensmérés a 10796cf megfigyelőre vonatkozik; az új számító és publikáció költsége külön marad.

A teljes szerverpróba öt valódi kilépéssel, eredeti csoportfeloszlatással, DB-ellenőrzéssel és Released59/Clear1 lezárással sikeres. A friss szereplőadatbázis az eredeti natív módon korábban előállított 12640 soros referenciagyorsítótárat tölti be; szereplő-/csoport-/futásadatot nem vettünk át. A bossállapot és a FinishDungeon továbbra is tesztelőfeltétel.

**A következő feladat a gyógyítás, a mana és a teljes harci alkalmasság összekötése, majd a saját UK-közeledés/húzás/küzdelem.** A teljes autonóm random normal/heroic dungeon és 10/25 fős raid-clear továbbra sincs kész.

## Korábbi ellenőrzött lépés — páncél-/kritikus stádiumgyűjtők komponensmérése


**Elkészült az új páncél-/kritikus stádiumgyűjtők azonos csapatos komponensmérése.** Egy folyamatban, ugyanazzal az öt bottal és két eredeti normal UK-őrrel, 300000 ms alatt 30000 váltakozó sorrendű előtte–utána pár futott. A teljes megfigyelt natív karakter-/NPC-/tárgy-/spell-/aura-/kontrollállapot a mérés két végén pontosan egyezik.

**Mért megfigyelési idő:** előtte átlag 678.258 µs, p95 979.585 µs; utána átlag 709.155 µs, p95 1037.052 µs. A párok átlagos különbsége 30.898 µs. A natív pmon-számlálók és a nyers minták megmaradtak. A külön QA-bináris 962 alaptesztje és ötperces natív esete sikeres; a termék 962/81/31/31/1 funkcionális bizonyítékai változatlanok.

**Ez statikus Debug-komponensmérés, megadott 20000 tankpáncéllal, 1111 spell powerrel és Shield Wallal.** A három meglévő gyűjtő új stádiummegfigyelésének költségét méri. A közös natív forrásgyűjtés mindkét változatban jelenlegi; az új közös nyers metaadatmásolás és a publikáció validálásának költsége külön marad. Nincs World-/AI-tick a mérési ablakban. Teljes map-tick/planner25p95/Release/FPS/raidteljesítmény-elfogadás ebből nem következik.

**A következő játékbeli cél az önálló UK-nyitás:** időablakos valós sebzés-, gyógyítás- és manabecslés, majd saját közeledés/húzás/küzdelem. A teljes automatikus random normal/heroic dungeon és 10/25 fős raid-clear továbbra sincs kész.

## Korábbi ellenőrzött lépés — páncél-/kritikus stádiumok mapoldali bekötése


**Elkészült a páncél- és feltételes kritikus sebzés mapoldali bekötése.** A fehér ütés, a Heroic Strike és a közvetlen SchoolDamage-spell célpontadatai az aktuális saját tank páncélját és a friss Taken→Armor→Critical láncot hordozzák. A spell eredeti armor-bypass adata külön megfigyelés; hiányzó előzményből nem lehet későbbi stádiumot létrehozni, és a régi adat korát új publikáció nem frissíti.

**962 alapteszt, 81 célzott memóriateszt, 31 eredeti adatos és 31 natív memóriavizsgált eset, valamint egy friss teljes RDF-szerverpróba sikeres; mind az öt bizonyíték 1881 aktuális C++/header/SQL-forrásban pontosan egyezik.** Négy új vezérlőteszt mindhárom úton ellenőrzi a hibás adatkapcsolatokat, az ismeretlen állapotot, a valódi páncélmegkerülést és az elavulást/visszavonást. Nyolc eredeti normal/heroic maphelyzet futásonként 48 célpontadatot és 768 natív páncélreferenciát ellenőriz, megadott 20000 tankpáncéllal/Shield Wallal. A tényleges kritikus HP-vesztés korábbi próbái megmaradtak.

A szerverpróba öt valódi kilépéssel, eredeti csoportfeloszlatással, natív DB-ellenőrzéssel és Released59/Clear1 lezárással sikeres. A bossállapot és a FinishDungeon továbbra is tesztelőfeltétel; önálló bossölést ez nem igazol.

**A következő feladat az időablakos sebzés/gyógyítás/mana és a teljes csapatalkalmasság összeépítése, valamint a bővült gyűjtők ismételt komponensmérése.** A pozitív automatikus indulás és az autonóm dungeon-/raid-clear még hátravan.

## Korábbi ellenőrzött lépés — jelenlegi NPC-páncélstádium


**Elkészült a jelenlegi fizikai NPC-páncélstádium.** A meglévő egyszerű NPC-képlet közös, ellenőrzött függvényt használ: natív lebegőpontos sorrend, 75%-os csökkentési plafon és ütésenkénti felfelé kerekítés, majd a feltételes kritikus szorzás. A valódi armor-bypass külön ismert állapot; a nem kezelt armor-ignore módosítók ismeretlenek maradnak.

**958 alapteszt, 70 célzott memóriateszt, 31 eredeti adatos és 31 natív memóriavizsgált eset, valamint egy friss teljes RDF-szerverpróba sikeres; mind az öt bizonyíték 1881 aktuális C++/header/SQL-forrásban pontosan egyezik.** Az öt új runtime-eset 4242 natív egész referenciát és 100 állapotváltozás nélküli megfigyelést tartalmaz. Hat normal/heroic izolált helyzet futásonként 6144 páncélreferenciát ellenőriz; két új esetben megadott 20000 armor mellett a tényleges kritikus HP-vesztés is a számolt tartományban van. A tíz korábbi explicit terhelési teszt is memóriavizsgálattal futott.

A teljes szerverpróba öt valódi kilépést, eredeti csoportfeloszlatást, natív karakter-DB előtti/utáni ellenőrzést és Released59/Clear1 lezárást igazolt. Az első próbánál a privát adatbázis indulása időtúllépett, még a World előtt; változatlan eszközzel és határidővel, külön futtatva sikeres lett. A hibás próba naplója megmaradt.

**A következő fejlesztés az új páncél- és kritikus stádium mapoldali bekötése, majd az időablakos sebzés/gyógyítás/mana és a teljes csapatalkalmasság összeépítése.** A szerverpróba megadott bossállapotból/FinishDungeon-hívásból indul; ez továbbra sem önálló bossölés vagy teljes dungeon-/raid-clear.

## Korábbi ellenőrzött lépés — feltételes NPC-kritikus sebzés


**Elkészült a feltételes fizikai NPC-kritikus sebzésstádium.** Külön kezeli a fehér ütés és a közelharci spell bónuszait, a natív egész/százalékos kerekítési sorrenddel. Az eredeti Warrior-családos Heroic Strike támogatott; az eltérő Explosive Trap-út külön kizárt. A negatív előjeles tartomány legfeljebb 256 értéke teljesen ellenőrzött, az előjel nélküli veszélyes konverzió ismeretlen marad.

**953 alapteszt, 54 célzott memóriateszt, 29 eredeti adatos és 29 natív memóriavizsgált eset sikeres; mind a négy bizonyíték 1881 aktuális C++/header/SQL-forrásban pontosan egyezik.** Az öt új runtime-eset 1092 egész referenciát, tényleges natív kalkulációt és 100 állapotváltozás nélküli megfigyelést tartalmaz. Az eredeti normal/heroic Strike/Slap kritikus HP-vesztés a megadott nulla armor-/Shield Wall-/ülő/triggerfeltételekkel egyezik a számolt tartománnyal. A régebbi manaköltség-teszt javított adatai húsz ismétlésben is sikeresek.

**Ez még számítási API, a mapoldali bekötése hátravan.** Kifejezett, páncél utáni bemenetet kezel; a teljes páncélalkalmasság, időzítés, találati/kritikus esély, gyógyítás, mana és csapatkapacitás még összeépítendő. Új RDF-szerverpróba most nem futott: az új API üzemi hívás nélkül áll, a meglévő életciklusforrás változatlan; a korábbi szervereredményt pontosan körülhatárolt forrásegyezéssel használjuk. Az autonóm dungeon-/raid-clear továbbra is hátravan.

## Korábbi ellenőrzött lépés — azonos csapatos komponensmérés


**Elkészült a két új célpontadat-gyűjtő azonos csapatos, natív komponensmérése.** Egy folyamatban, ugyanazzal az öt bottal és két eredeti normál UK-őrrel, 300000 ms alatt 30000 váltakozó sorrendű előtte–utána pár futott. A teljes megfigyelt natív unit-/item-/spell-/aura-/vezérlési állapot előtte és utána pontosan azonos. A külön mérési binárissal 948 alapteszt és az eredeti natív próba is sikeres.

**Mért komponensidő:** előtte átlag 621.209 µs, p95 918.600 µs; utána átlag 646.583 µs, p95 935.222 µs. A párok átlagos különbsége 25.374 µs. A natív pmon-számlálók és a nyers páronkénti időadatok megmaradtak.

**Ez egy normál UK-s, statikus Debug-komponensmérés.** A közös natív számítás és forrásgyűjtés mindkét változatban jelenlegi; a két célpontadat-gyűjtő együttes különbségét méri. A teszt saját megadott spell power-/Shield Wall-állapotot használ; nincs World-/AI-tick vagy harc a mérési ablakban. Nem teljes map-tick-/planner-p95-, Release-, CPU-/FPS- vagy teljes szerverterhelési elfogadás. A két új adatgyűjtő komponensmérése megvan; a teljesítményelfogadás továbbra is nyitott.

**A következő fejlesztési pont a teljes időablakos terhelés és harci alkalmasság.** Az önálló dungeon-/raid-clear és a teljes bot-only/emberes/restart-mátrix még nincs kész.

## Korábbi ellenőrzött lépés — alapütés célpontadat


**Az NPC-alapütés célpontadata már a saját csapat aktuális mapoldali megfigyelésének része.** A kiosztott tankhoz és aktuális session-/AI-/fázis-/HP-állapotához kötött eredeti minimum–maximum fegyveradat és külön opcionális Done/Taken stádium készül. A hiányzó stádium ismeretlen marad. Pontatlan forrás, szerep, kerekítési bemenet, hibás köztes érték, hiány/dupla adat, túlméret vagy 500 ms-nál régebbi minta elutasított; az egyenértékű frissítés sem fiatalítja meg a mintát.

**948 alapteszt, 48 célzott memóriateszt, 29 eredeti adatos/29 natív memóriavizsgált eset és egy saját teljes RDF-lezárási szerverpróba sikeres; mind az öt bizonyíték 1881 aktuális C++/header/SQL-forrásban pontosan egyezik.** A hat normál/heroic mapjelenetben két-két NPC→tank megfigyelés és natív futásonként 192 alapütés-referencia igazolt. Az öt tényleges kilépés és az adatbázisos lezárás továbbra is működik, Released14/revízió59/Clear1 állapottal.

**A következő hiányzó rész továbbra is a teljes időablakos terhelés és harci alkalmasság.** Az alapütés, az ütéshelyettesítő és a közvetlen spell célpontfüggő részadata megvan; az időzítés, a találati/kritikus/mitigációs út, a gyógyítás és az erőforrások együttes értékelése még hátravan. Az új adat nem Ready- vagy pullengedély. A szerverpróba megadott bossállapotokat/FinishDungeont használ; önálló boss-clear nincs ebből igazolva. Az azonos csapatos komponensprofilozás és a teljes teljesítményelfogadás is nyitott.

## Korábbi ellenőrzött lépés — alapütés bónuszstádium


**A fehér közelharci ütés aktuális bónuszainak külön megfigyelése elkészült.** Az NPC főkézfegyverének eredeti egész dobástartományát használja, majd a célponthoz tartozó Done/Taken módosítókat. A Heroic Strike-féle fegyverszázalékos számítás és a csak spellre érvényes módosítók külön maradnak. Nincs támadás vagy RNG, HP-/mana-/auratöltet-/időzítő-módosítás.

**944 alapteszt, 44 célzott memóriateszt, 29 eredeti adatos/29 natív memóriavizsgált eset és egy saját teljes RDF-lezárási szerverpróba sikeres; mind az öt bizonyíték 1881 aktuális C++/header/SQL-forrásban pontosan egyezik.** Az öt új runtime-eset 80 natív referenciát és 100 állapotváltozás nélküli megfigyelést tartalmaz. Hat normál/heroic mapjelenet natív futásonként 192 további alapütés-referenciát ellenőriz. Az öt tényleges kilépés és az adatbázisos lezárás továbbra is működik, Released14/revízió59/Clear1 állapottal.

**A teljes időablakos terhelés és harci alkalmasság még nincs kész.** Az új alapütés-API mapoldali célpontadatként történő bekötése következik, majd az ütéshelyettesítés, a külön spell-találatok, az időzítés, a gyógyítás és az erőforrások együttes értékelése. Ez a részadat nem végső sebzés, DPS/HPS, Ready- vagy pullengedély. A szerverpróba megadott bossállapotokat/FinishDungeont használ; önálló boss-clear nincs ebből igazolva.

## Korábbi ellenőrzött lépés — közvetlen NPC-spell célpontadat


**A közvetlen NPC-spell bónuszadata már a saját csapat aktuális mapoldali megfigyelésének része.** Az adat az adott NPC-hez, spell/effecthez, kiosztott tankhoz és annak session-/AI-/fázis-/HP-állapotához kötött. A hiányzó bónuszstádium külön ismeretlen marad. Hibás azonosság, szerep, hiány/dupla adat, túlméret, hibás számtartomány vagy 500 ms-nál régebbi forrás nem publikálható. Az egyenértékű forrású frissítés sem fiatalítja meg a korábbi mintát.

**939 alapteszt, 39 célzott memóriateszt, 29 eredeti adatos/29 natív memóriavizsgált eset és egy saját RDF-lezárási szerverpróba sikeres; mind az öt bizonyíték 1881 aktuális C++/header/SQL-forrásban pontosan egyezik.** A hat normál/heroic jelenetben két-két NPC→tank megfigyelés és natív futásonként 192 mapoldali referencia igazolt. Az öt tényleges visszatérés és az eredeti adatbázisos lezárás továbbra is működik, Released14/revízió59/Clear1 állapottal.

**Az időablakos terhelés és a teljes harci alkalmasság még nincs kész.** Az új adat nem Ready- vagy pullengedély. A szerverpróba továbbra is megadott bossállapotokat/FinishDungeont használ; önálló boss-clear nincs ebből igazolva. Az azonos csapatos komponensprofilozás és a teljes teljesítményelfogadás is hátravan. A következő bekötés a támadási időzítés, a tényleges sebzési/gyógyítási ablak és a csapat erőforrásainak közös értékelése.

## Korábbi ellenőrzött lépés — közvetlen NPC-spell bónuszstádium

**Elkészült a közvetlen NPC-spellsebzés aktuális bónuszstádiumának korlátozott megfigyelője.** A Ringing Slap a natív spellbónusz-utat használja, a Heroic Strike külön fegyversebzési úton számolódik. Az új megfigyelő az eredeti rang-/százalék-/célponti számítást követi, és a hiányosan modellezett flat spell-power/AP/Cheat Death ágakat ismeretlenként kezeli.

**935 alapteszt, 35 célzott NPC-memóriateszt és 29 eredeti adatos/29 natív memóriavizsgált eset sikeres.** A normál és heroic spelladatokkal a debug- és a memóriavizsgált natív futásban is 64-64 új referencia igazolt. Az első két bizonyíték 1881 aktuális forrásban pontosan egyezik; a két natív futásnál csak egy náluk nem futtatott teszt-előkészítés tér el. Egy hibás mock-előfeltételt és egy korábbi SmartAI-teszt rejtett mozgás-factory függőségét javítottam; a hibás futások is megmaradtak, esetet/ellenőrzést nem vettem ki.

**Ez adatmegfigyelési rész, még nincs bekötve a teljes időablakos terhelésbe vagy a harci alkalmasság üzemi értékelőjébe.** Nem jelent végső sebzést, DPS/HPS-t, pullengedélyt vagy önálló dungeon/raid-cleart. Következő: a natív támadási lehetőségek és ezek a célponthoz kötött adatok kerülnek közös terhelésértékelésbe; a teljes játékbeli vállalás további részei lent szerepelnek.

## Korábbi ellenőrzött lépés — natív homebind-visszatérés

**A külön natív homebind-visszatérés is igazolt.** Az eredeti normal szerverpróbában egy botnál megadott hiányzó mentett belépési pont mellett a termék a meglévő homebindet választja; a másik négy bot az eredeti mentett pontjára tér vissza. A tesztelő nem teleportál, nem módosít homebindet és nem ad visszatérési műveletet a vezérlőnek. A natív core eredeti fallbackje végzi a visszatérést.

**Öt tényleges megérkezés, öt tartós kilépési ACK, eredeti csoportfeloszlatás és natív DB-ellenőrzés után mind az öt foglalás felszabadul, Released14/revízió59/Clear1 állapottal.** A független, csak olvasó eseménynapló négy mentett és egy homebind-műveletet igazol; mind az öt tényleges cél a 0-s térkép. A hiányzó belépési pont kifejezett tesztbemenet: magát a ponteltűnés keletkezését ez a próba nem bizonyítja.

**930 alapteszt és az új eredeti World sikeres, 1881 egyező C++/header/SQL-forrással.** A termék C++-kódja változatlan. A korábbi 22/123 célzott sanitizer és 16 DB/16 DB-sanitizer változatlan termék-/végrehajtott tesztforrás mellett minősített korábbi bizonyíték. A teljes harci alkalmasság, önálló dungeon/raid-clear, heroic, további hibák/restart és következő futás továbbra is hátravan.

## Korábbi ellenőrzött lépés — natív adatbázisos hibák és 0-s térkép

**Az eredeti szerverpróba már két tényleges adatbázisos lezárási hibát is kezel.** A teszt privát karakteradatbázisában a csoport vezetőjét eltérőre állítja, a memóriabeli csoportot megtartva. Öt valódi kilépés után sem indul feloszlatás a hibás adat alapján: két másodpercig 57-es revízió és öt megtartott foglalás igazolt. Az eredeti vezető helyreállítása után a termék maga feloszlatja a csoportot.

**A tényleges törlés után megadott árva tagsági sor mellett sem szabadulnak fel idő előtt a botok.** Legalább két valódi recovery-próba memóriabeli hiányt, de elégtelen natív DB-igazolást lát; az öt foglalás megmarad. Kizárólag a megadott árva sor javítása után jut el a termék a Released14/revízió59/Clear1 állapotig. A tesztben közben egy eredeti jutalomértesítés is hiányzik. A tesztelő nem oszlat csoportot és nem engedi el a foglalásokat. A független, csak olvasó kilépési napló mind az öt mentett pontnál a 0-s térképet igazolja, és a sikeres World-próba a tényleges térképet/távolságot is ellenőrzi. Ezért a 0-s térképre mentett visszatérés is igazolt; a külön homebind-ág tényleges próbája még hátravan.

**930 alapteszt és az új eredeti World sikeres, 1881 egyező C++/header/SQL-forrással.** A termék C++-kódja változatlan. A korábbi 22/123 célzott sanitizer és 16 DB/16 DB-sanitizer termék- és végrehajtott tesztforrása egyezik; csak a náluk nem futtatott World-teszt bővült. Ezek minősített korábbi bizonyítékok, nem újra lefuttatott tesztek. A teljes restart/hibamátrix, heroic, további kilépési ágak és önálló dungeon/raid-clear hátravan.

## Korábbi ellenőrzött lépés — hiányzó jutalomértesítés

**A hiányzó jutalomértesítés már nem akasztja meg a ténylegesen befejezett dungeon lezárását.** A befejezést továbbra is a saját instance aktuális bossállapota és mind az öt bot pontos natív FINISHED-állapota igazolja. A jutalomértesítések külön történeti adatok; hiányuk ismeretlen jutalomállapotként, botonként kerül a tartós eseménynaplóba. A termék nem ismétli meg a jutalomosztást.

**930 alapteszt, 22 megfigyelő-sanitizer, 123 vezérlő-sanitizer, 16 DB/16 DB-sanitizer és két eredeti normal World-próba sikeres; mind a hét bizonyíték 1881 azonos C++/header/SQL-forráshoz kötött.** A hiányos esetben a core eredeti NO_PLAY_TIME ága egy botnál valóban nem küld értesítést. A négy eredeti értesítés és egy ismeretlen jutalom mellett mind az öt bot ténylegesen kilép, az eredeti csoport feloszlik, a natív DB-ellenőrzés teljesül, a futás Released14/revízió59/Clear1 állapotba jut és az öt foglalás felszabadul. A teljes értesítéses kontroll is sikeres. A 32 hiány/jelenlét-kombináció külön tesztelt; az eseménynaplót független, csak olvasó lekérdezés is igazolja.

**Ez a lezárási részfolyamat kész, a teljes vállalás nem.** A teszt a bossállapotokat és az eredeti FinishDungeont megadja. A tényleges végső pénz/item-jutalom, más elutasítási okok, heroic, hiba/restart, következő futás és a teljes harci alkalmasság még hátravan.

## Korábbi ellenőrzött lépés — natív adatbázisos lezárási ellenőrzés

**A natív karakteradatbázisos ellenőrzés már a rendezett csoportlezárás része.** A vezérlő előbb megfigyeli a pontos, befejezett csoportot, vezetőt és öt tagot a natív adatbázisban. Ezt a konkrét futáshoz és cleanup-művelethez naplózza. Az eredeti Disband után a csoport-, tagsági és RDF-sorok sikeresen megfigyelt hiánya és a natív állapot megszűnése is szükséges a modulfoglalások elengedéséhez. A memóriabeli csoporthiány önmagában nem elég.

**928 alapteszt, 123 célzott sanitizeres teszt, 16 natív DB/16 DB-sanitizer és a friss normal RDF World-próba sikeres, 1881 pontosan egyező C++/header/SQL forrásból.** A World az eredeti teljes karakteradatbázis-sémát használta. Igazolt a törlés előtti pontos natív adat és a törlés utáni adatbázisos hiány; az öt bot a Released állapotig jutott, 59-es revízióval, megőrzött Clear eredménnyel és felszabadult DB-/RAM-foglalásokkal. Ez megfigyelésen és egyeztetésen alapuló ellenőrzés, nem új core COMMIT-hook.

**A teljes vállalás továbbra sem kész.** A dungeon-/bossbefejezés tesztelőfeltétel. Hátravan a hiányzó/elutasított jutalom kezelése; a késleltetett, árva, visszavont és idegen forrású lezárási hibák teljes natív mátrixa; a bizonytalan/részleges visszatérés és restart; a heroic teljes visszatérési/lezárási próba és a következő normal/heroic futás jogosultsága. A teljes autonóm clear, harci kapacitás, dungeon-/raid-mechanikák és emberes/teljesítményelfogadás továbbra is nyitott.

## Korábbi ellenőrzött lépés — natív adatbázisos olvasó

**Elkészült és ellenőrzött a natív csoportadatok korlátos, aszinkron adatbázisos olvasója.** A csoport-, tagsági és RDF-sorokat olvassa. Külön kezeli a tényleges hiányt, az árva vagy hiányos adatot és az ismeretlen eredményt. Legfeljebb 64 kérés és 25 tag; a késői válasz nem frissíti fel a régi lekérdezést. A kötelező poolkapcsolat mellett minden olvasás aszinkron.

**927 alapteszt, 122 célzott sanitizeres teszt és 15 natív DB/15 DB-sanitizer sikeres, 1879 pontosan egyező C++/header/SQL forrásból.** A négy új tényleges adatbázisos eset az adatolvasást, az árva sorokat, a 25/26 fős határt és a callback közbeni leállítást vizsgálja. A megnyitási hibát a pool eredeti minimumkövetelménye alapján javítottam, és a hibás futásokat megőriztem.

**Ez még alapkomponens, a tartós törlés felszabadítás előtti feltétele nincs bekötve.** Következő: a törlés előtti pontos natív csoportadatok és az utána bizonyított hiány összekötése ugyanazzal a futással/lezárási művelettel, majd a teljes eredeti karakteradatbázisos szerverteszt. A négy új DB-eset külön tesztadatbázisban, az olvasott natív oszlopokkal futott. A már igazolt normal visszatérés/csoportfeloszlatás/modulfoglalás-felszabadítás az előző ellenőrzött lépésben szerepel. A teljes autonóm dungeon-/raid-clear továbbra is nyitott.

## Korábbi ellenőrzött lépés — rendezett natív csoportlezárás

**A visszatérés után a saját botcsoport rendezett natív feloszlatása és a modul foglalásainak felszabadítása is működik.** Öt tartós kilépési visszaigazolás után külön csoportlezárási szándék készül, majd a termék az eredeti Disband műveletet hívja. A normál lezárási állapotban a meglévő egyeztető ellenőrzi a csoport és az öt tag RDF-állapotának megszűnését, a futás pontos adatbázisos állapotát és foglalásait. A Clear eredmény megmarad.

**924 alapteszt, 119 célzott sanitizeres teszt, 11 natív DB/11 DB-sanitizer és a friss normal RDF World-próba sikeres.** A szervertesztben a termék öt botot juttat vissza, feloszlatja az eredeti csoportot, és eljut a Released állapotig, 59-es revízióval; mind az öt DB-/RAM-foglalás felszabadul. A tesztelő nem oszlatja fel helyette az eredeti csoportot. Egy korábbi, a lezárás után még csoportot váró szerepkör-fixture hibáját javítottam, a hibás futást megőriztem. A fordítás/alapteszt és a végső World mind az 1877 aktuális forrással egyezik; a másik három bizonyíték csak ebben az általuk nem futtatott World-tesztágban tér el.

**A teljes vállalás továbbra sem kész.** A bossállapot és a natív dungeonbefejezés tesztelőfeltétel. Hátravan a natív karakteradatbázis csoporttörlésének külön visszaigazolása és restart-ellenőrzése; a hiányzó/elutasított jutalom kezelése; a bizonytalan vagy részleges visszatérés folytatása; a tényleges heroic visszatérési/lezárási próba és a következő normal/heroic futás jogosultsága. A teljes autonóm clear, harci kapacitás, dungeon-/raid-mechanikák és emberes/teljesítményelfogadás továbbra is nyitott.

## Korábbi ellenőrzött lépés — botonkénti natív visszatérés

**Az öt bot tényleges natív visszatérése is működik, botonként naplózott szándékkal és külön adatbázisos visszaigazolással.** Minden bot a saját eredeti belépési pontjára tér vissza; ha eredetileg nem volt ilyen pont, a natív homebind-visszatérés külön forrásként szerepel. A 0-s térképazonosító érvényes. A core kilépéskor elhasználja a mentett pontot, ezért a natív hívás nem ismétlődik vakon. A DPS-ek, majd a tank, végül a healer távozik.

**923 alapteszt, 118 célzott sanitizeres vezérlő-/tulajdonteszt, 8 natív DB/8 DB-sanitizer és egy friss World-próba sikeres, 1877 egyező C++/header/SQL forrásból.** A szervertesztben öt valódi megérkezés és öt tartós kilépési ACK igazolt, a futás revíziója 47-ről 57-re nőtt. A tesztelő nem teleportálja ki a botokat. Mind az öt World-botnak mentett pontja volt; a homebind- és 0-s map ág külön értéktesztet kapott, tényleges World-esetük még hátravan.

**A teljes életciklus továbbra sem kész.** A bossállapot és a natív dungeonlezárás tesztelőfeltétel; nincs ebből autonóm boss-clear. A termék még megtartja a csoportot és foglalásokat. Következő: a saját natív csoport rendezett feloszlatása és a foglalások felszabadítása. Nyitott marad a hiányzó/elutasított jutalom, a bizonytalan/részleges kilépés és lezárási ACK utáni folytatás, a loot/végső jutalomdelta és a következő normal/heroic futás jogosultsága.

## Korábbi ellenőrzött lépés — natív lezárás és tartós Returning

**A natív lezárási megfigyelő már össze van kötve a vezérlővel: pontos boss-/instance-adat, öt befejezett RDF-játékos és öt eredeti jutalomértesítés alapján, valódi DB-visszaigazolással rögzíti a Completed→Returning folyamatot.** A harci kontextus leáll, a visszatéréshez szükséges logikai tulajdon és foglalások megmaradnak. Elavult aktuális adat frissítést igényel; a régi jutalomértesítés időpontja nem frissül fel.

**918 alapteszt,20 célzott megfigyelő-sanitizer,8 natív DB/8 DB-sanitizer és egy friss World-próba sikeres,1875 egyező C++/header/SQL forrásból.** A World-próba két másodpercig igazolja, hogy a jutalom és RDF-finish bossállapot nélkül nem elég. Ezután három eredeti natív bossállapotot tesztelőfeltételként megad; a vezérlő maga jut el a tartós Returning állapotig,47-es revízióval.

**Ez továbbra sem önálló boss-clear vagy működő teljes kilépési életciklus.** A bossállapotok és az eredeti lezárás a tesztben megadottak. Tényleges visszatérés, loot/végső jutalomdelta, saját natív csoport rendezése és elengedése még hátravan. A hiányzó/elutasított jutalmak és a bizonytalan lezárási ACK utáni folytatás külön nyitott feladat. A későbbi tesztelői quarantine/disband-takarítás nem a termék visszatérési folyamata.

## Korábbi ellenőrzött lépés — lezárt harci kontextus és tartós API

**Elkészült a lezárt RDF-futás harci/útvonalkövetési kontextusának leállítása, a visszatéréshez szükséges tulajdon megtartásával.** A friss natív World-próba öt megtartott bot-/jutalomadatot és nulla publikált harci kontextust igazol az eredeti lezárás után.

**A tartós Completed-rögzítés külön művelete is elkészült és ellenőrzött, de a natív lezárási megfigyelőhöz még nincs bekötve.** A művelet a saját ötfős futást, instance-t, revíziót és lease-generációkat ellenőrzi. A Clear eredmény Returning és Released után is megmarad. Elveszett commit-visszaigazolásnál nincs második írás; a bizonytalan eset egyeztetést igényel.

**912 alapteszt, 8 valódi MySQL-teszt, ugyanez a 8 célzott ASan/UBSan teszt és egy friss RDF World-próba sikeres, 1873 egyező C++/header/SQL forrásból.** A DB-tesztek a natív lezárási előfeltételt megadják; a World-próba eredeti lezárást hív, és az UK bossállapot még nem kész. Nincs ebből teljes autonóm clear vagy automatikus kilépés/elengedés. Következő: a natív bossállapotok és öt befejezett bot megfigyelésének bekötése, majd tényleges visszatérés és rendezett elengedés.

## Korábbi ellenőrzött lépés — RDF-jutalom és lezárt tulajdon

**Elkészült a natív RDF-jutalomértesítés futáshoz és bothoz kötött megfigyelése, valamint a befejezett RDF-futás tulajdonellenőrzésének javítása.** Az eredeti core a lezáráskor törli a backend szerepet, dungeonválasztást és backend LFG-csoportjelzőt; a tényleges csoport LFG-jellege és szerepei megmaradnak. A javítás ezt a natív állapotot a változatlan csoportbeli szereppel ellenőrzi; nem állítja vissza a törölt adatokat és nem ad új pull-/jelentkezési jogot.

**912 alapteszt, 14 célzott ASan/UBSan teszt és egy friss RDF World-próba sikeres, 1873 egyező C++/header/SQL forrásból.** A szerverteszt öt eredeti jutalomértesítést és öt idegen cél/kategória elutasítását igazolja. A 14 teszt a csomagformátumot, csonkolást, forrásazonosságot, ismétlést, tárolási korlátot és a három szerep 24 és a csoportjelzők 12 futó/befejezett szerződését vizsgálja.

A World-próbában az eredeti lezárási előfeltétel megadott; az UK bossállapot ettől még nem kész. **Ez nem teljes autonóm clear, végső pénz-/tárgydelta vagy működő kilépési életciklus.** A kezdeti RDF-próba tulajdonhibáját megőriztük és kijavítottuk. A korábbi normal regresszió külön, történeti forrásállapotként szerepel. Következő: a natív terminal eredmény, Completed/Returning, tényleges visszatérés és rendezett elengedés bekötése.

## Korábbi ellenőrzött lépés — natív statisztikai adatok

**Elkészült a meglévő alkalmasságfelmérés natív AP-, iskolánkénti spell-power- és pajzsblokkolási adatainak egységesített ellenőrzése.** A köztes signed összeadások és a float→egész konverziók előtt ellenőriz. Megőrzi a natív sorrendet, iskola-/stat-szűréseket és a negatív AP korai nullázását; a kliens kijelzett blokkolási értéke helyett a tényleges natív értéket figyeli.

Hibás szükséges bemenetnél a teljes harci statisztika Unknown. A külön opcionális fegyversebzésrészek saját szerződése megmarad. A gyűjtés nem változtat statot, flaget, időzítőt, erőforrást, felszerelést vagy vezérlési jogosultságot.

**898 alapteszt, 175 célzott modell-sanitizer, 29 natív/29 natív sanitizer és két World-próba sikeres azonos termékkóddal és végrehajtott tesztforrással.** Hat új teszt és három meglévő statisztikai regresszió lefedése: 12 natív AP-, 14 iskolánkénti és két blokkolási referencia; köztes túlcsordulás, hibás statindex, nem véges/túl nagy blokkolás és helyreállítás. A sanitizeres fordító miatt két tesztbeli mezőindex típusa lett egyértelmű: az új alap- és modellpróba ezt futtatja, a korábbi natív/World-pillanatképekben csak ez az ott nem futtatott teszt tér el.

Ez biztonságos aktuális adatgyűjtés, nem teljes felszerelésminőség-, rotáció-, tartós DPS/HPS- vagy kapacitásmodell. A következő vizsgált végrehajtási pont a valós dungeon-befejezés és az azt követő jutalom-/visszatérés-/foglalásfeloldás összekötése.

A korábbi harci felállási javítás két ötbotós, egyenként 300 s Debug pmon-mintája 140,788 µs és 143,655 µs teljes UpdateAI-átlagot adott. Az induló profession/spellkészlet, egy tanktrinket és a HP-adatok eltértek; ez nem kontrollált regresszió-összehasonlítás. A teljesítményelfogadás és a p95 map-tick mérés nyitott.

Mind a 25 profil továbbra is Declared; teljes autonóm indulás és dungeon-/raid-clear még nincs.

## Meglévő raid-AI és a hiányzó integráció

A modulban már regisztrált stratégia van **Naxxramas, Ulduar, Obsidian Sanctum, Eye of Eternity, Onyxia, Vault of Archavon, ICC és Ruby Sanctum** tartalomhoz. Ezek meglévő kódok; az önálló futásvezérléshez való összekötésük, a tényleges szerep-/alcsoport-/cooldown-feladatok és a teljes 10/25 fős natív elfogadás még hátravan. A stratégia puszta jelenléte nem igazol teljes bossműködést vagy cleart.

A **Trial of the Crusader raidhez nincs külön regisztrált raidstratégia** a jelenlegi RaidStrategyContextben. A meglévő **wotlk-toc** a külön ötfős Trial of the Champion dungeon stratégiája. Ez a raidoldali hiány is a teljes fejlesztés része marad.

## Mi van hátra a teljes vállalásból?

1. **Teljes automatikus indulás:** tartalomválasztás, valós alkalmasság, kész jelöltkészlet, csapatalakítás és futásindítás összekötése termékkódban.
2. **Tényleges harci kapacitás:** gear/build, tank/heal/DPS-teljesítmény, szükséges képességek és mechanikai munkakörök tartalomhoz/nehezséghez kötött, mért értékelése. A szerepcímke vagy nyers stat önmagában nem elég. Az első UK-őrpár speciális Heroic Strike/Ringing Slap képességeinek kontrollált, elkülönített HP-vesztesége már megfigyelt, de általános végső sebzése és teljes időablakos terhelése még hátravan; az eredeti AI kontrollált castja, a megszakítás/iskolazár pozitív részfolyamata és a natív bemeneti forrás már igazolt, a baseline-damage fogyasztó továbbra is csak alapütést kezel.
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

## Korábbi ellenőrzött állapot és Git — natív statisztikai adatok

Mind a hat sikeres próba termékkódja és végrehajtott tesztforrása egyezik. Az alap- és modellpróbában mind az 1870 C++/header/SQL-forrás azonos; a natív/World-próbákban csak két enum-index az ott nem futtatott runtime-tesztben tér el:

- **898/898 alapteszt**, 0 hiba, 27.698s (source-engine-foundation-20261229T080646317689).
- **175/175 célzott modell ASan/UBSan**, 0 hiba, 0.916s (source-runtime-checked-native-power-sanitized-20261229T080847461880).
- **29/29 eredeti spelladatos natív próba**, 0 hiba, 66.891s (source-native-encounter-debug-20261229T075504682897).
- **29/29 eredeti spelladatos natív ASan/UBSan**, 0 hiba, 68.4s (source-native-checked-power-sanitized-20261229T075704305898).
- **1/1 kontrollált Keleseth normal és party-feltámasztás**, 0 hiba, 223.77s (native-full-world-integration-20261229T075449664872).
- **1/1 saját RDF-megközelítés**, 0 hiba, 267.567s (native-full-world-integration-20261229T075956020031).

Mindkét World-próba saját szolgáltatásai leálltak; nincs éles SQL/telepítés. A célzott modell 34, a natív sanitizer 31 saját egységet és külön a takarítást instrumentálja, nem a teljes core-t. A világpróbák kontrollált részfolyamatok, nem teljes autonóm futások. Korábbi bizonyítékok a saját forrásállapotukra érvényesek.

Korábbi külön ellenőrzési pontok: passzív harci működés 3 előzetes hibareprodukció/27 célzott sanitizer; mana-/stratégiaadatok 608 alapteszt, 1 natív próba az eredeti tíz kaszttal, 1+2 célzott sanitizer; vegyes 5/10/25 fős célpontválasztás 3 natív/3 sanitizer; szerepkörös felszerelés 1 natív/22 sanitizer; jelöltgyűjtés 85 célzott sanitizer. Mindegyik a saját dokumentált forrásállapotára vonatkozik. Teljes core-/világ-sanitizert nem állítunk.

A korábbi normal UK-bosssorozat 208,011 s, a healer-pihenési javítás utáni heroic 426,886 s alatt sikerült. Ezekben is megadott kezdőpozíciók/pullok voltak. Az erőforrás-felkészülés korábbi kudarcai és a javítás nélküli diagnosztikai ismétlés is megmaradtak; a konkrét ivási és evési döntési hiányt külön natív hibareprodukciók igazolták.

Saját GitHub-ág: [feature/playerbots-cooperative-pve](https://github.com/mortoize/mod-playerbots/tree/feature/playerbots-cooperative-pve). **Nincs PR, alapági merge, Release vagy éles telepítés.** A kiadás továbbra is az egész elfogadott fejlesztéshez tartozik.

A részletes bizonyítékok a munkaterület evidence könyvtárában, valamint a modul docs/cooperative-pve-validation.json, docs/cooperative-pve-provenance.json és docs/cooperative-pve-continuation.md fájljaiban vannak. A WSL és a T:-n lévő munkaterület használatban van; nincs infrastruktúra miatti leállás.
