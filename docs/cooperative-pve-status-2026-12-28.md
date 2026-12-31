# Playerbots fejlesztési állapot — 2026-12-31 05:11 UTC

## Legutóbbi ellenőrzött változat

Azonos fordítással 1583 motorteszt, 20 natív LFG-teszt, 100 elkülönített MySQL-teszt, 103 célzott harci teszt, három külön útvonal- és képességpróba, tizennégy Onyxia-próba (két eset külön engedélyezett lövéssel is), két HoR-próba, négy Icehowl-próba, tizennégy Heroism/Bloodlust-próba, négy Mimiron-próba és hat Nexus-próba sikerült. A 39 Python-teszt külön futott. A tesztfuttató az elvárt csoportok hiányát is jelzi.

- Az Onyxia-csoportok szerepei 10 főnél 2 tank, 3 gyógyító és 5 sebző, 25 főnél 2 tank, 6 gyógyító és 17 sebző. Az eredeti csoportműveletek, az ötfős alcsoportok, a belépési feltételek, az elutasítás és a vezérlés visszavonása is szerepel a próbában. Külön tesztkarakter vizsgálta a külső útvonalat és a 112 szakaszos belső útvonalat üres pályán. A portálpróbában 10/10 és 25/25 bot jutott be.
- A normál és heroic Keleseth, Dalronn idézései, a harapás kiosztása, a Soul Reaper célpontja, az MD és a Tricks, a Divine Guardian, a Mana Tide, a Guardian Spirit, a Pain Suppression és a Hand of Sacrifice konkrét esetei átmentek. A spórák, a tankváltások, a kinetikus bombák, a jégtömbök és a portálok döntési tesztjei további harci próbát igényelnek.
- Mindhárom Forge Master elesett, mind az öt bot túlélte a műhelyeket. A normál és heroic automatikus sorba állítás, a teljes dungeon- és raidútvonalak, a vegyes csapatok, a helyreállítás és a tartós terhelés végső elfogadása nyitott.

A további szakaszok az egymást követő korábbi próbák eredményeit is megőrzik.

**A teljes vállalt fejlesztés még nincs kész. Az első saját UK-őrpárharc és az utána következő rendezett továbbhaladás már igazolt; a munka folytatódik.** Egyetlen összetartozó fejlesztés készül a Playerbots modulban. Nincs új kötelező modul vagy addon; a RaidCoolDowns és a vizsgált külső megoldások tanulási és hivatkozási források.

## Az első műhelyharc

Az elkülönített szerverpróbán az előkészített harcos, pap és három mágus legyőzte a bejárati őröket, majd önállóan eljutott az első fegyverkovácsig. A naplóban a tank Heroic Throw képessége szerepel az elsőként harcba lépő 125906-os ellenfélre. A szerver 23 sebzési eseményt rögzített a csapattól. A harc az első kapcsolattól a halálig 9,927 másodpercig tartott. Mind az öten túlélték, a megfigyelő nem adott harci parancsot.

A változathoz tartozó 1065 alapteszt sikerült. A kilenc külön natív esetből nyolc ment át. A Forge Master közvetlen AI-támadással sebzett, de az eseményjelző nem váltott. A következő ellenőrzésben a core harcba lépési eseményét is vizsgáljuk. A próba egy előkészített normal UK-csapatra vonatkozik. A teljes kategóriára történő önálló jelentkezés és a teljes útvonal még nincs igazolva.

## Raidbejutás, közös képességek és Utgarde Keep

Azonos fordítással 1105 alapteszt, 98 elkülönített MySQL-teszt és 35 natív szerverteszt sikerült. A forrás és a tesztek azonosítói a cooperative-pve-validation.json fájlban szerepelnek.

- A raid útvonala a közeli bejárattól indul. A vezérlő tagonként naplózza a portálhasználatot, ellenőrzi az érkezést és a mentést, majd a teljesítéshez közös, korábban befejezetlen célt kér számon. Hazatéréskor minden tagnak használható Hearthstone kell. A csoport feloszlatását mentés- és adatbázis-ellenőrzés védi. A teljes 10/25 fős szerveres út még nincs igazolva.
- Kelesethnél a Frost Tomb mentése és az újraéledő csontvázak tankolása, a sárkányoknál a frontális támadás és a dühítés kezelése, Skarvald és Dalronn esetében az emberi sebzők figyelembevétele, Ingvarnál a fejsze, a frontális támadás és a látszólagos halál kapott tesztet. Több esetben a teszt biztosítja a fenyegetést, az aurát vagy a sebzést.
- Festergut és a Lich King négy nehézségi változatán a jelzés, továbbá natív Divine Guardian-végrehajtás is működött. A Guardian Spirit és a Pain Suppression kritikus tankra osztható. Ezen a korábbi ellenőrzési ponton a Hand of Sacrifice még hiányzott. A későbbi próbák igazolták az automatikus használatát is. A Mana Tide tesztje a tényleges pulzusokat és a nettó manaváltozást méri.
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

## Az első öt külön harc és a következő ellenőrzés

Az elkülönített Worldben a normál RDF-belépés 68-as szinten történt. A belépés után előkészített 80-as warrior, priest és három frost mage a két bejárati őr után öt külön harcot fejezett be. A halálok sorrendje 125894, 125906, 125908, 125900, 125907 volt. Mind az öten életben maradtak. A 600,05 másodperces próba sikertelen, mert a 125904-es Forge Master nem halt meg, és az első ellenfél sem a várt Weaponsmith volt. A 125894-es fémmunkásnál az első pozitív fenyegetés egy vízelemhez tartozott. A pontos kiváltó ok nyitott. A csapat a végén a 125895-ös fémmunkásnál várt.

Az új kód a saját botok elsődleges segítőinél ismét ellenőrzi a harci jogosultságot és az eredeti célpontot. Az útvonalon csak igazoltan nyugalomban álló eredeti ellenfélnél hagyja el a futásra számolt távolságot. Külön naplózza a tank látóvonalát és a segítő parancsát. Keleseth normal és heroic Shadow Boltját a szerver saját nehézségi táblája választja ki. A heroic Dalronn-harcban a tank és egy szabad sebző a valódi idézőt és az éppen veszélyeztetett csapattársat vizsgálja.

Az ICC-módosítások érintik a Soul Reaper célpontját tankcsere után, a Blood Queen harapását, Valithria portáljait, Sindragosa fedezékeit, Festergut spóráit, Saurfang tankváltását és a hercegek bombáit. A közös taunt útvonal valódi képességet kér. A játékosok részvétele nem igényel addont. A döntési tesztek mellett a tényleges találat, gyógyulás, átadás és mozgás harci igazolása még szükséges.

Az Onyxia 10/25 kiválasztása a közös bejáratot, a mentést, a gyógyítást és a levegőben elérhető célpont elleni képességeket vizsgálja. A megközelítés legfeljebb hatyardos lépésekre oszlik. A belső útvonal a csapattagok aktuális jogosultságához és az eredeti őrökhöz kötött. A hiányos kapacitásmérés és a csak leírt tartalomprofil továbbra sem indíthat éles csapatot. Teljes önálló végigjátszásból 0/16 dungeon és 0/9 raid igazolt.

## Önálló sorfigyelés, portálátlépés és a kovácsműhely lejtője

A bot a szerepválasztást közvetlenül a sorba lépés előtt ismét ellenőrzi. Az emberi jelentkező munkamenetének, csoportjának és kategóriájának egyeznie kell. A választható szerepek összes megengedett kiosztását figyelembe veszi. Az időközben távozó játékos helyett a bot nem indít új jelentkezést.

Onyxia bejáratánál a teszt biztosította a kezdőpozíciót és az éjféli reset időpontját. A szerver elutasítását követően az engedélyezett portálkéréseket a teszt küldte be, a botok munkamenete hajtotta végre az átlépést. A próba minden belépőnél ellenőrizte a közös példányt és a mentést. Az önálló indítás és az adatbázisból folytatható érkezés igazolása még hátravan.

A Lich King elleni döntéseknél a tényleges utast szállító Val'kyr és a játékosok által már támadott célpont számít. A csapdaelkerülés egyenes szakaszokat vizsgál. A teljes bejárt út és az éles harc eredménye még nincs igazolva.

Az előző World-futásban öt ellenfél halt meg három harcban. A tank Heroic Throw-val kezdett, majd előremozdult. A négy követő a lejtőn 8,6–9 yardra maradt le. Mind az öt karakter életben volt az időkorlát végén. Az első Forge Master életben maradt. Az új változat legfeljebb öt másodpercig visszatartja a tank rohamát a felé tartó célpontnál, és rövidebb lejtős felzárkózást enged ellenőrzött talajon. A két mért helyről a térképes próba sikerült.

## Az első kovácsmester és a vegyes csoport

A 2026. december 30-i teljes World-próbában az a8c0ed0 változat öt botja az első Forge Mastert is legyőzte. Az eredeti 125904-es ellenfél 296,172 másodpercnél halt meg, 297,174 másodpercnél mind az öt résztvevő életben volt, harcon kívül. A kovácsműhelyben hét ellenfél halt meg öt harcban, a csapat a kovácsmesteren 24 sebzési eseményt okozott. A megfigyelő nulla játékparancsot adott. A natív alacsonyabb szintű sor után előkészített 80-as karakterekkel zajlott a próba. Ez még nem igazolja az önálló 80-as sorindítást vagy a dungeon végét.

A második harcban a 42917-es Frost Nova egy addig érintetlen 125900-as ellenfélen 752 sebzést okozott. Az új ellenőrzés figyelembe veszi a célpont tényleges méretét és a varázslat hatósugarát. Az első külön próbából hiányoztak a mágus varázslatadatai. A betöltési lista javítása után normál és heroic nehézségen a tiltó és engedélyező esetek is átmentek. A lejtő két kiindulópontját külön teszt igazolta. A korábbi 44-es szűrő ezeket az eseteket kihagyta.

A játékos által vezetett páros meglévő gyógyítója mellett a második gyógyító nem lépett sorba. A tank jelentkezett, az eredeti csoportlétszám és a vezető személye változatlan maradt. Onyxia 10 és 25 fős belépése az egyéni mentések és a függőben lévő átlépések ellenőrzésével is sikerült. A célpontváltásnál a bot már külön látja, melyik őrt és melyik fiókát tartja tank.

Putricide esetén a bot saját mozgásával készíti elő a fertőzés átadását és a változók alapján választ támadható kísérletet. A döntések teszteltek, teljes bosspróba még szükséges. A három kovácsmester ellenőrzése külön vizsgálja a halálok sorrendjét, a harcok közti szünetet és a tűzobjektumokat.

## A botok saját képességei és a csoportvezérlés

Az ICC ágyúhajóin a botnak használható rakétacsomag és elérhető fedélzet kell. Deathwhispernél a Touch, a fenyegetés és a már folyó kontrollvarázslat, Rotface-nél az ooze helye, az áradás és a kijelölt gyógyító határozza meg a következő lépést. A raidjelölők automatikus átírását a modul elutasítja, ha ember, ember által vezérelt bot vagy hiányzó tag van a csapatban. Ezt a jogosultságot a két Onyxia-létszámmal is vizsgáltuk.

A Vaultban Emalon és Toravon célpontválasztása, a Ruby Sanctumban a portálok és a tisztítások, Ulduarban a gőzök, a szemnyaláb, a hideg, a tankváltások, Yogg-Saron és Mimiron kezelése változott. A botok saját varázslatait, mozgását és a szerver eredeti eseményeit használjuk. Mimiron lézerének rövid előrejelzése közelítés. A mágneses mag megszerzése és alkalmazása, valamint a teljes harci próbák még hiányoznak.

A korábbi háromkohós próba négy harc után öt élő bottal elakadt. A szerver az ötödik bot kezdőpontját 0,446 yarddal távolabb találta. Az új ellenőrzés kizárólag álló, harcon kívüli, élő karakter esetén enged legfeljebb fél yard eltérést Utgarde Keepben, ellenőrzött talajjal, emelkedéssel és látóvonallal. Az ismétlődő változatlan terephiba a háromkohós próbát egy perc után sikertelenül lezárja.

## Harci kiosztás, járőrök és felzárkózás

Ha a szerver igazolja, hogy a kijelölt tankvédelem el sem indult, ugyanarra a helyzetre a következő jogosult bot kerülhet sorra. A feladat, a célpont és a munkamenet azonosítása kötelező. Hiányzó visszajelzés vagy már elkezdett varázslat esetén a modul nem indít vakon második védelmet. Az emberi tank próbájában a Guardian Spirit visszavonása után a második pap Pain Suppressionnel védte a tankot. Az MD és a Tricks esetén ugyanarra a tankra azonos képességet használó játékos tényleges találatát és aktív hatását is figyeljük. A megfigyelés indulása előtti célpontot nem találgatjuk.

Hodirnál két hidegellenőrzéshez méretezzük az utat. Kologarn tízfős változatában a hatás egyszeres, a huszonöt fős változatban a második rétegnél tiszta tankot keresünk. A döntések teszteltek, teljes Ulduar-harc még nem futott.

Utgarde Keepben az előző önálló szerverpróba négy műhelyharc és hat ellenfél után öt élő bottal megállt. A 125899-es munkásra a tank nem látott rá. A lemaradt mágus helyét külön tereptesztté alakítottuk. A javítás a tényleges támadási sugáron kívül csak távolodó felzárkózást enged álló munkás mellett. A harcos négy területi képességét nyugodt ellenfél közelében és tiszta környezetben is vizsgáltuk. A szabadtéri célkeresést a foglalt csapat harcba lépésekor is tiltjuk.

Az idomár és sárkánya együttes sebzését, a gyorsítást, a lépcső előtti őröket és Keleseth járőrútját is figyeli a modul. Kettőnél több várható kilökésnél a mozgástér igazolása még hiányzik. Az Onyxia előtti őrök felmérése tankot javasol, a harc indítása és a királynő legyőzése még nincs igazolva. A bejárattól a négy őr kijelölt helyén keresztül Onyxia helyéig az üres pályán mindkét nehézségnél 112 natív részútvonalat ellenőrzött újra a teszt. A rövid belső útvonalakon a szerver simított kanyarja túl hosszú lehetett, ezért ezeken a navigációs háló töréspontjait használjuk a teljes ütközés- és talajellenőrzéssel.

## A második kovácsmester, közös védelem és csapatválasztás

A 3236646 változattal az ellenőrzött ötös hat műhelyharcot élt túl. Nyolc ellenfél esett el, köztük az első Forge Master. A negyedik harcban a 125909-es járőr először a papot érte el. A második kovácsmester előtt mind az öt tag 150 másodpercig ugyanott állt harcon kívül. A tank 278 alkalommal utasította el a kezdést rálátás hiányában. A tesztpéldányt ekkor leállítottuk.

- Az új kód a járőr nyolc útpontját és a visszatérő szakaszt is ellenőrzi. Az elakadt csapattag külön felzárkózási próbát kaphat. A második és harmadik kovácsmesternél a csapat a tank mindkét oldalán keresi a rálátást, és minden útvonalat újból ellenőriz. Ez még nem igazolt átjutás.
- A sárkányteremben a tank az éppen veszélyben lévő tag alapján választhat Taunt-célpontot. A többszöri kilökéshez külön ütközésvizsgálat szükséges. A megfelelő fal és a harc teljesítése nyitott.
- Onyxia őreinél a mérés 12 másodpercre számolja a két tank sérüléseit és a gyógyításokat. A sebzés megelőzi az azonos időben érkező gyógyítást, a túlgyógyítás elvész. A fenyegetés és a cooldownok ellenőrzése még hátravan.
- A Divine Guardian és a Mana Tide az ember által már védett vagy ellátott tagokat külön ellenőrzi. A totem tényleges helyét és az átfedést a bot a varázslás előtt is vizsgálja. A manával nem rendelkező harcos az életerő feltöltése után befejezheti a pihenést a kettős hatású ételnél.
- A normál és heroic RDF-jelöltek közül a rendszer kereshet másik mágust, ha egy korán befejezett Frostbolt után a következőre már nem jutna mana a tartalékon felül. A csere megtartja a szint-, frakció-, felszerelés- és hozzáférési feltételeket. Önmagában nem igazol teljes harci kapacitást.

## Fenyegetés, tankmentés és a műhely kanyarja

A 15555bd teljes szerverpróbáján mind az öt bot túlélte a nyitóharcot és az első három műhelyharcot. A következő kanyarban 150 másodpercig ugyanott álltak. A 512 megfigyelésből egyikben sem volt aktív mozgási feladat. A szerverpróbát ott leállítottuk, így az új járőrkezelés és a második kovácsmester előtti helyezkedés ellenőrzése nyitott.

- A kanyar rögzített kezdőpontjából az egyyardos útvonal tényleges hossza csak 0,989 yard volt. A köztes lépéshosszak és a navigációs háló sarkai külön próbálhatók a helyi terepen. A három kezdőpontból összesen kilenc szakaszt ellenőriztünk. A lejtés, magasság, ütközés és ellenséges közelség ellenőrzése megmarad. A geometriai próba nem ad mozgási vagy harci engedélyt.
- A Taunt első próbáján hiába került fel az aura, a tank fenyegetése csak 110 volt a vadász 1000 pontjával szemben. A kiosztás most megvárja az aktuális áldozat és a fenyegetési lista egyezését. A normál és heroic próba a harcos Taunt és a Death Knight Dark Command képességét ténylegesen végrehajtja. A találati bónusz, a harcos állása, az eredeti fenyegetés és a helyezkedés a teszt bemenete.
- A játékos által átvett bot helyett új MD-felelős választható. Másik emberi tankra átváltva a korábbi, el sem indult Tricks lejárta után ugyanaz a rogue ismét kijelölhető. Kézi rendelést és megkezdett varázslást ezek a szabályok nem szabadítanak fel.
- Az Onyxia-őrök támadása előtt a modell külön számol az egyes tankok fenyegetési igényével, az aktív átirányításokkal és a foglalt képességekkel. A támadás indításához és a sebzők belépéséhez még szükséges a valódi tanktalálat és a célpont ellenőrzése.

## A kohó, az őrök és a két új harci stratégia

- Utgarde Keepben az ötös öt ellenfelet legyőzött, majd a 125895-ös munkás takarásban maradt. Az utolsó 150 másodpercben 365 sikertelen rálátási vizsgálat után leállítottuk a próbát. A normál fokozatú kerülő szakaszonként távolodik az álló munkástól, közben a tank közelebb jut a kohómesterhez. A pályateszt ellenőrizte a megfigyelt elakadási pontot. A három kohó teljesítése külön bizonyítást igényel.
- Onyxia termében négy eredeti őrt vizsgáltunk mindkét létszámmal. Három járőrözik, egy helyben áll. A teszt adott fenyegetésértékekkel igazolta a célpontváltást. Az őrök tényleges legyőzése még nyitott.
- A Halls of Reflection 1–4. és 6–9. hullámához megszakítás, gyógyítás, célpontválasztás és a kontrollált ellenfelek védelme készült. A Trial of the Crusader alatt a sebző botok a Snoboldot a hordozó, az ülés és a hozzá tartozó aura alapján azonosítják. A két új stratégia harci működését még szerveren is igazolni kell.

## Falric, Marwyn, a menekülés és a Northrend Beasts

- Az automatikus stratégiaváltás próbája mindkét AI-állapotban ellenőrzi a 649-es raid, a 650-es dungeon és a 668-as HoR szétválasztását. Külön vizsgáljuk a kikapcsolt beállítást és a kilépést. A próba térképazonosítókat vált egy külső helyszínen, ahol a harci reakcióknak inaktívnak kell maradniuk.
- Falricnál a botok az Impending Despair eltávolítására és pajzsolásra készülnek. Marwynnál kerülik a Well területét, az átkot eltávolítják, a Shared Suffering idő előtti levételét a támogatott osztályakciókban gátolják. Az elindított menekülésnél a kísérőhöz igazodnak, figyelik a vezetőt és a stay utasítást. Az esemény önálló indítása és teljes útvonalpróbája még hiányzik.
- Gormoknál két saját Impale után tiszta váltótankot keresnek, Icehowlnál a roham rögzített irányából térnek ki. Acidmaw és Dreadscale esetében a botok külön tankot keresnek, a mérgezett játékoshoz epét hordozó társat párosítanak, és ellenőrzik az útvonalat a növekvő tócsák mellett. Az eredeti raidben még harci ellenőrzés kell.
- A késői emberi védelem esetén az el sem indult Divine Guardian és Mana Tide kiosztása lejáratkor felszabadul. A ténylegesen megkezdett varázslásra ez nem vonatkozik. A teszt a lejárati időt előrelépteti, az aurákat és totemeket a szerver kezeli.
- Az ötödik műhelyharc után hat eredeti ellenfél halott, mind az öt bot életben maradt. A 150 másodperces megfigyelésben 508 csapatellenőrzés akadályozta a továbbhaladást. A próbát leállítottuk, a visszarendeződés javítása folyamatban van.

## Látótávolság, Jaraxxus és a Shared Suffering

- Az ötödik műhelyharc végén rögzített öt pozícióból a szerver terepén egy rövid lépés helyreállította a kölcsönös rálátást. Normál Utgarde Keepben csak az álló tankhoz visszatérő, saját irányítású csapattag indulhat el ilyen esetben, legfeljebb hat yardra. A harc indításához továbbra is szükséges a teljes csapat rálátása. A lépés alatt a bot újra ellenőrzi az útvonal veszélyeit.
- A sorba állás előtti UK-mérés három mágus manájából, varázslási idejéből, közös újratöltéséből és egy-egy további lövedék költségéből számít közös időtartamot. Mutatja a gyógyító közvetlen varázslásainak számát is. A mérés 20% manát meghagy, és önmagában nem engedélyez jelentkezést.
- Jaraxxusnál a Fel Fireball megszakítása, a Nether Power eltávolítása, az Incinerate Flesh gyógyítása, az idézett ellenfelek kiválasztása és a Legion Flame kerülése kapott döntési szabályokat. A teljes harci próba még hiányzik.
- Falric és Marwyn ellen normál és heroic módban eredeti bossokkal és a tesztben felhelyezett aurákkal ellenőriztük a reakciókat. A Shared Suffering idő előtti levételekor a core a hátralévő sebzést Marwynra célzott 72373-as kéréssel kezeli. Leoszlatáskor a boss-szkript külön kérést indít a játékosra is. A teszt a két indítást és célpontot figyeli, a tényleges találatokat nem méri.

## A Trial of the Crusader utolsó három harca

- A Faction Champions elleni célpontválasztás figyeli a gyógyítókat, a kontrollált ellenfeleket és a megszakításokat. Az Unstable Affliction levételének kockázatát célzott leoszlatásnál vizsgáljuk.
- Az Ikreknél az eredeti spellclick adatok és a megjelent aura igazolja a színt. A döntések figyelik a Vortexet, a Touchot, a pajzsot és a Pact megszakíthatóságát. Külön gömbvadászat még nincs.
- Az utolsó bossnál bekerült a tüske és jégfolt helyzete, a gömb lövése, az addok tankolása, a Shadow Strike megszakítása és a Penetrating Cold, illetve a Swarm együttes gyógyítási igénye.
- A helyben lévő aktív emberi vezetőt a bot az aktuális csapatnévsorban ellenőrzi. A kézi célpontok elsőbbséget élveznek. A stay utasítás mindkét AI-állapotból tiltja a külön helyezkedést. Ezek döntési tesztek, a raid teljes lejátszása nyitott.

## Műhely és Icehowl

Az első műhely utáni járőrnél és a második kanyarnál a megszakadt felzárkózást újra ellenőrizzük. A helyi próbák mind az öt karakter eredeti magasságát használják. A teljes szerverpróba külön fut. A három műhely után opcionálisan Kelesethig is követhető az ötös.

Az Icehowl-próbákban az eredeti boss és a roham célpontját jelző lény szerepel. Két szereplővel, előkészített harcállapotból ellenőriztük a döntést normál és heroic 10 és 25 fős módban. A helyben maradás, a mozgásképtelenség, a vezérlésváltás és a többértelmű jelölés is számít. A tényleges kitérés és a teljes harc ellenőrzése hátravan.

## Az instance állapotának felismerése

Mind a 16 dungeon és mind a kilenc raid kötelező céljaihoz van sorrend és eredeti állapotforrás. A 24 támogatott raidmód próbája egyenként ellenőrzi a kötelező célokat. A kilenc raidben összesen 59 kötelező cél van. Algalon és Sartharion három drake-je választható. A Sartharionnal együtt megölt vagy eltűnő drake-ekhez a szerver nem garantál külön sikerjelzést. Egy aktív kötelező harc elsőbbséget kap a szárnyak ajánlott sorrendjével szemben. Az eltérő csapattag-adatok és a párhuzamos aktív jelzések megakadályozzák a közös állapot elfogadását.

A dungeonökben az eredeti állapotokat és ahol elérhető, az eredeti lényazonosítókat használjuk. Az Oculus végbossához a szerver GetData értéke tartozik. A dinamikusan induló eseményeknél az állapot felismerése önmagában nem indít párbeszédet vagy mozgást. A teljes automatikus végigjátszást továbbra is pályánként kell igazolni.

Onyxiánál mindkét méretben egy tank az eredeti őrök mellett haladt, majd normál Heroic Throw-t indított. Mindkét dobás 40 lépés után 181 sebzést és 271,5 fenyegetést okozott. A próba ellenőrizte a képesség újratöltését és a szerver reakcióját. Az utgarde-i szerverpróbán az ötös hét csoportot győzött le, benne az első Forge Masterrel. A második kanyarnál 150 másodpercig egyik bot sem mozdult. A 457 azonos útvonalhiba után leállított próbát sikertelennek számoljuk.

## Csapatválasztás, képességütközés és valódi tárgyhasználat

A random normal és heroic keresés tovább vizsgálja a többi közös célhelyet és az engedélyezett frakciókat, ha a nyitó Frostbolt idejére bizonyíthatóan kevés lenne a mana. Az öt jelöltes esetben is folytatódik a keresés, amíg nincs közös helyszín. A később kiválasztott tank nem rejti el a korábbi tartalék sebzőt. A teljes kategória alkalmassága ettől még nem igazolt.

A Heroism és a Bloodlust egy csoportfoglalást használ. Az automatikus használat és a kiosztás az élő haste hatást, a Sated és Exhaustion állapotot, a hatótávot és a játékos irányítását is ellenőrzi. Az alapértelmezett döntéshez a sámánon kívül legalább egy társ és a közelben lévők többsége szükséges. Név szerinti kiosztásnál minden címzettnek jogosultnak kell lennie. Az ember saját varázslata változatlan.

A Nexusban a tank csak a teljes, nyugodt, a futáshoz tartozó botcsapattal használhatja az eredeti gömböket. A játékosok tárgyhasználati útján küldi a kérést. Közvetlenül előtte ellenőrzi a csapatot, a vezérlést, a hatótávot és a gömböt. A sikerhez az eredeti instance script megfelelő állapota szükséges. A gömbök zár nélküli tárgyak, ezért az Opening varázslat itt hibás lenne.

Keleseth normál módjában számolunk ugyanannak a célpontnak az ismételt bebörtönzésével. A tank jégsírsebzését és a gyógyító kiesését külön forgatókönyvként vizsgáljuk.

A második utgarde-i kanyarnál a szerver simított útjának túl hosszú kerülője esetén a rövid szakaszt a navigációs háló töréspontjaival is megvizsgáljuk. A hatyardos határ megmaradt. Három mért kezdőhely szerepel a próbában.

Az eredeti sámánscriptek négy próbáján a két alcsoportban ténylegesen ellenőriztük a gyorsítást, a tízperces kizárást és az ember által megelőzött botfeladatot. A teljes Onyxia-csapatoknál 40 és 100 játékos–őr párost vizsgáltunk meg. A dobás helyén mindhárom, illetve mind a hat gyógyító elérte a tankot. A két lépéssel hátrébb maradt mágusok közül egyik sem érte el az őrt. Ez az elhelyezkedés további felzárkózást igényel.

Külön normál szerverpróbán az előkészített ötös végigment a három műhelyen. A három eredeti Forge Master sorrendben 125904, 125905 és 125903 volt. Tizenegy harc után mind az öt tag életben maradt. A Keleseth felé tartó szakaszon két mágus a tank mögött maradt.

## A harmadik műhely és a Nexus gömbjei

A teljes szerverpróbán a bejárati harc után 412,939, 551,605 és 752,634 másodpercnél esett el a három eredeti Forge Master. Mind az öt bot életben maradt. A harmadik műhely után a tank és két mágus között közel 21 yard maradt. A csapat 150 másodpercig nem mozdult, ezért az elkülönített tesztet leállítottuk. A 137-es kilépés sikertelen futásnak számít.

A javítás a három műhely tényleges befejezése után, a kijárat környékén egyenként engedi felzárkózni a lemaradókat. A mért öt pozícióból a natív térképen két rövid lépés állította helyre a kölcsönös rálátást. Keleseth eléréséhez még teljes szerverpróba kell.

A Nexus normál és heroic próbáján a szerver mindhárom eredeti gömb használatát visszaigazolta, az ismételt használat nem léptette előre a célt. Keristrasza a harmadik után olvadt ki. A 3365-ös zárnyitást a szerver elutasította. A próba előkészített előfeltételekkel és tesztjátékossal futott.

## Az első varázslások, a járőr és Onyxia első őre

A kiválasztás megvizsgálja, jut-e mana a három mágus és a gyógyító első közös varázslási időszakára. A sebzés három másodperc késéssel indul. Az összegzés a tartalékon felül számol még egy folyamatban lévő Frostbolttal. Egyetlen alulfedezett mágus helyére azonos varázslatszintű, időzítésű és alapértékű alkalmas társ kerülhet. A teljes dungeonra az első ciklus nem ad harci alkalmassági igazolást.

A műhely kijáratánál négy eredeti Metalworkerhez kötjük a helyhez kötött mozgás ellenőrzését. A hibás koordinátát a távolságszámítás előtt kizárjuk. Ismeretlen mozgású Weaponsmith mellett a modul nem feltételez szabad utat.

Az első lehetséges tankdobásnál a 10 és a 25 fős Onyxia-próbán egyetlen mágus sem tudott volna lőni. Két felzárkózó lépés és a járőrt követő három további tanklépés után mind az 5, illetve 17 mágus elérte a célpontot és felé nézett, a 3, illetve 6 gyógyító elérte a tankot. A legtávolabbi mágus távolsága 27,13 yard volt. A mozgást itt a teszt vezérelte.

A Mimiron-stratégia a kizárólag botokból álló raidben ellenőrzi a mágneses mag zsákmányjogát, a szabad táskahelyet, az eredeti zsákmányablakot és a már aktív magot. A hordozó a légi egység alatt kezdeményezheti a tárgy használatát. Az eredeti tárgyból kiváltott hatás és a teljes harc ellenőrzése külön feladat.

## Gyógyítók, tankváltás és a Nexus

Az automatikus kiosztó elérhető botgyógyítót választ, a sérülteket egyenként követi, és indítás előtt újraértékeli a helyzetet. A Tranquility a druida alcsoportját fedi 30 yardon belül, a Divine Hymn a raidből legfeljebb három sérültet tervez 40 yardon belül. A tényleges célpontokat a szerver választja. Két külön célponton kell eredményes gyógyítást észlelni az automatikus feladat igazolásához. Kritikus sérülésnél a gyógyító szabad marad. Az aktív emberi varázslat elsőbbséget kap az átfedő, még el nem kezdett kiosztással szemben. A Hymn of Hope külön manafoglalást használ. Az MD és a Tricks tankváltáskor ellenőrzi a tényleges áldozatot és a játékos kapcsolatát.

A Nexus zárótermében a tank tárgyhasználatát és az odavezető rövid útvonalakat külön ellenőriztük. A második gömbig 9 szakasz és 48,13 yard, a harmadikig 5 szakasz és 27,00 yard adódott mindkét nehézségen. A teszt ellenőrzött végpontokra helyezte a karaktert. Az öt bot együtt haladása és a teljes út a bejárattól továbbra is nyitott. Anomalus pajzsa alatt az eredeti boss aktív idézése azonosítja a célpontot.

Az Onyxia-őr első megközelítése és az UK galéria egyetlen elkülönült ghoulja új tanknyitást kapott. A 80-as normál UK-tervben a Taunt vagy Heroic Throw bizonyított hiánya kizárja a jelöltet. A pozitív képességismeret önmagában nem igazolja a teljes csapat alkalmasságát. A naplóelemző csak lezárt, hiánytalan csomagforrásból társítja a tank dobását a célponttal és a megfigyelt halállal. Sikertelen világtesztből is készülhet részleges mérés.

Keristrasza eredeti 48094 területi hatása két 48095 réteget rakott a botra. A szerver mozgásfeldolgozása mindkét módban törölte a rétegeket az ugráskor. A normál pap 527-tel, a heroic paladin 4987-tel oldotta az emberi vezető mozgáskorlátozását. A játékos helyzete és kijelölt célpontja nem változott. A kezdőhelyet, a harcindítást és a gyökérvarázslat időpontját a próba adta meg.

A Mimiron-próba a harmadik fázisból indul két résztvevővel. Mindkét létszámbeállításban működött a közvetlenül biztosított és a legyőzött Assault Botból megszerzett 46029 tárgy. A 64444 becsapódását a szerver feldolgozási ciklusában vártuk meg. A létrejött 34068 eredeti SmartAI-ja alkalmazta a 64436 hatást. Az eltávolítási eseményt a teszt váltotta ki. Teljes raid és önálló fázisváltás továbbra sem igazolt.

## A harmadik műhely és az első raidvarázslat

A teljes szerveres próbában két Forge Master és kilenc további műhelyellenfél halála után mind az öt bot életben volt, de a tank 0,85 yarddal a lejtő mért felszíne fölött állt. Az útvonaltervező 520 alkalommal utasította el a kezdőpontot. A folyamatot 150 másodperc változatlan helyzet után leállítottuk, az eredmény sikertelen. Az új kód ezen a rövid szakaszon megtartja a valós kiindulópontot és külön ellenőrzi a közvetlenül alatta mért talajt. A pályateszt 3,55 yardos járható utat talált és elutasította a zuhanó, illetve túl magasan lévő karaktert. A Keleseth felé tartó kanyart a járőr mindkét megállójához külön ellenőriztük. A pályapróba nem járt harccal.

Onyxia első őrénél mindkét raidméretben 271,5 fenyegetést adott a tank első találata. Az automatikus Frostbolt indítását a tényleges döntési kód letiltotta. Az ellenpéldaként szándékosan elindított varázslat a 10 fős próbában 895, a 25 fősben 934 fenyegetést eredményezett, és az őr a mágusra váltott. A bot a saját aktuális fenyegetésén felül két normál, magas sebzésű találat becsült költségével számol. A kritikus találatok és további hatások kockázata megmarad.

A világteszt a lezárt harcok után a ténylegesen kiírt csomag- és útvonalnapló hosszát is rögzíti. Megszakításkor csak a legutóbbi teljes határig olvas, ellenőrzi a csomagok számát, bájtméretét és a címzettet, és külön jelzi a részleges értékelést. Az eredeti teszt státusza ettől nem változik.

## Raidösszeállítás és a példányok szerepstatisztikája

A már alkalmas jelöltekből a szabad sebzőhelyekre előnyt kap a Misdirection és a Tricks of the Trade egy-egy használója, 25 főnél lehetőség szerint tartalékkal. A kötelező szerepek és az egyéb képességek lefedése megmarad. A periódikus statisztika külön jelzi a tankot, gyógyítót, sebzőt, egyéb szerepet és az ismeretlen kiosztást. A besoroláshoz egyező aktuális karakter, munkamenet, csapat, térkép, példány és nehézség kell.

Az első 25 fős Onyxia-összehasonlításban 271,5 tankfenyegetés után az őr EVADE állapotba került, a cél és a fenyegetés eltűnt. Az ismétlés sikeres volt, az eredeti hibát külön megőriztük. Az ötfős UK-futásban a 125895-ös munkásnál 150 másodpercig mindenki állt, 389 rálátási elutasítással. Az izolált próbát leállítottuk, mind az öt karakter élt. Ez a futás sikertelen.

## Az első műhely kanyarja és a felszerelt raidtank

A 125895-ös munkás mellett feljegyzett ötfős helyzetben az első 4,24 yardos kerülőpont járhatatlan volt. A hat rövid jelölt közül a módosított első 3,16 yardos útvonal tartotta a munkástól mért távolodást. Öt felzárkózó lépés után a gyógyító és a három mágus is elérte a kanyart legfeljebb 12 yardos natív úton. Ez a pálya geometriáját ellenőrzi. Az aktív ellenségek és a járőrök vizsgálata minden lépés előtt külön fut.

Az Onyxia előtti őrnél a tank hat eredeti tárggyal 9531 helyett 16 361 maximális életerőt és 226 helyett 16 225 páncélt kapott. Mindkét létszámnál túlélte a mérést. Tíz főnél a dobás célt tévesztett, 25 főnél 349-et sebzett. A szándékosan korai összehasonlító Frostbolt 901 és 941 fenyegetéssel mindkétszer átvette az őrt. A varázslatrangok hiányos tesztadata miatt ebből még nem állapítható meg, hogy a tiltást önmagában a fenyegetési határ okozta-e.

A műhelyharcok naplója mostantól mágusonként tartalmazza a célzott lövések, a mana és az időzítés tervét. A kiértékelés a tank találatától a célpont haláláig vagy a tervezett időhatárig számol, a célpont fennmaradó életerejét meghaladó sebzést levonja.

## A Shield Slam és a támadási engedély

A 10 és 25 fős külön próbában betöltöttük a Frostbolt és a Shield Slam eredeti rangjait. A Heroic Throw után 523,5, a közelharc kezdetére 643,5 volt a tank fenyegetése. Mindkét értéknél tiltott a mágus lövése. A sikeres Shield Slam 869, illetve 885 sebzést és további 770 fenyegetést adott. A tank 2282,5 és 2298,5 értéke átlépte a két találatra számolt 1888-as küszöböt. Ekkor a képesség használata engedélyt kapott. Ebben a próbában a mágus még nem lőtt.

A műhelyeknél mostantól a tank és a pap külön csomagnaplója ugyanazt az időalapot használja. Az elemzés csak azonos nyitás esetén rendeli össze a két nézőpontot. A teljes időszak gyógyításait külön mutatja a harcok alattiaktól, a két napló értékeit nem adja össze. A régebbi futásokból hiányzó papi nézőpont ismeretlen marad.

## A második boltív és a fenyegetés alapján engedélyezett lövés

Az előző ötfős futásban az első két kohómester elesett. A 125905-ös halála után az öt bot 150 másodpercen át mozdulatlan maradt, harc nélkül. A hét lezárt harc mindegyikében mindhárom mágus találata látszott a becslési ablakban. A futást 517 azonos elutasítás után leállítottuk. A lemaradt mágus 22,7 yardra, a tanknál 1,92 yarddal lejjebb állt. A második boltív adott szakaszán, az előző mester halála után a láthatóság helyreállításához legfeljebb 25 yardos kezdőtávolságot engedünk. Az öt mért helyről a natív pályateszt két rövid lépés után minden páros rálátását helyreállította. A mozgás előtti ellenség- és útvonalvizsgálat változatlan.

A külön Onyxia-próbán a Shield Slam utáni első engedélyezett Frostbolt 3000 ms után indult, 200 ms múlva talált. Tíz főnél 943 mágusfenyegetés mellett 2310,5 volt a tanké, 25 főnél 919 mellett 2320,5. Az őr mindkét esetben a tankon maradt. Azonnali újabb lövésre egyik mágus sem kapott engedélyt. A 25 fős mérésben a pap Pain Suppressiont használt, a tank legkisebb megfigyelt életereje még így is 1640 volt. A két lövés egyike sem volt kritikus. A mérésekben előre összeállított csapat vett részt.

## Több mágus együttes cseréje és a mérési adatok ellenőrzése

A normál és heroic UK előzetes csapatválasztásában az első közös varázslatsorozathoz elégtelen manájú mágusok helyére egyszerre több jelölt is bekerülhet. A csere csak akkor történik meg, ha minden érintett helyre külön, hozzáféréssel rendelkező és azonos rangú, sebzésű és időzítésű varázslatot használó jelölt jut. Hiányos csere esetén az eredeti összeállítás marad meg az értékeléshez. Ez önmagában nem jelent belépési engedélyt.

A két nézőpontból lezárt résznaplók ellenőrzőösszege az elemzett bájtokat fedi le. Az újabb harcok hozzáfűzött sorai már nem változtatják meg egy korábban lezárt szakasz mérését.

## Segítséghívás üldözés közben és a kijelölt pap első gyógyítása

A szerverpróbán a 125907-es kovács után 5,1 másodperccel lépett be a 125900-as munkás. Az üldözés közben a két ellenfél a három másodpercenként ismételt segítséghívás tíz yardos körén belülre került. Az időzítés a két másodperces késleltetéssel is egyezik. A javítás a dobás előtt az üldöző teljes pillanatnyi útvonalát ellenőrzi. Az időközben változó pályát ez sem garantálja.

Az Onyxia előtti egyetlen őrnél a Playerbots közös támogatási stratégiája az aktuális beosztású papok közül választ. A kijelölt tankra már érkező gyógyítás, kézi feladat, elégtelen mana vagy fenyegetési előny kizárja az új indítást. A két natív próbában a regisztrált AI-akció 1500 ms alatt egy-egy Flash Healt fejezett be, 695 manáért. A ténylegesen visszatöltött életerő 2040 és 2887 volt. A tartalék pap nem duplázott. A tank minimuma 7532 és 6858 volt. A csoportot a teszt állította össze, a teljes raid még nincs igazolva.

## Az első sárkánypár és a megállás oka

Az ötfős próba a három kohó után a sárkányterem előtt állt meg. A natív adatbázisos mérésben a 125953 és 1971381 azonosítójú ellenfelek egymástól 9,294835 yardra állnak. Mindkét irányban pontosan egy segítő felelt meg a szerver feltételeinek. A két ellenfélre együtt 40,08 másodperc alatt 536 288 a felszerelés nélküli próbatankra számított terhelés. Ez a modell felső becslése. A csapat még nem kezdte meg ezt a harcot.

Az útvonalnapló külön mutatja a túl rövid aurát, az elavult mérést, az első gyógyítás előtti veszélyt és a teljes harcra elégtelen tartalékot. A legrövidebb véges aurához a karakter és a varázslat azonosítóját is tároljuk.

## Sárkányterem, ismételt hátralökés és sebzés

A falhoz érkezés vizsgálata minden további lökést az előző ütközés helyéről indít. Hat lökésnél öt sávon összesen harminc vetítés kell a teljes út elfogadásához. Az első két érkezés önmagában kevés.

A 40,08 másodperces próbában ugyanazon a felszerelés nélküli harcoson a nyers 536 288 helyett 440 125 a korrigált terhelés. A szerver találati táblája, a képességek kritikus esélye és a fizikai dobás páncélcsökkentése külön számít. Az érték továbbra is mindkét ellenfelet a teljes időszakra számolja. A próba nem bizonyítja, hogy egy felszerelt csapat megnyeri a harcot.

## Emberi Divine Sacrifice és a kohó déli sarka

A tehetség nélküli emberi Divine Sacrifice aktív hatása mellett az érintett paladinbot visszatartotta saját képességét. A másik alcsoportban a szerver engedélyezte a használatot. Az emberi aura megmaradt, az érintett bot manája és képességének újratöltése változatlan volt.

A legutóbbi lezárt ötfős futásban a bejárat után három harcban négy ellenfél esett el. Az első pár mindkét tagja szerepelt az utolsó előrejelzésben. A tank legalacsonyabb mintavett életereje 91,22% volt. A következő munkásra nem volt rálátás. A 150 másodpercig mozdulatlan csapat próbáját megszakítottuk. A javítás a déli sarokban 5 yardra hozza fel a lemaradókat. A két különböző kiindulópontról a szerver útvonala távolodik a munkástól. A pap képességkezdését, elindulását és a tankra érkező tényleges gyógyulást most már külön lehet vizsgálni.

A sárkánypárnál a felszerelt próbatank páncélja 20 586, védekezése 524 volt. A 40,08 másodperces korrigált becslés 100 504 sebzés, ezen belül a normál közelharci ütések 58 362-t tesznek ki. A mintavett iránnyal és védekezéssel súlyozva az összeg 86 113. A súlyozás csak mérés. A három mágus célpontválasztása a tankon lévő első ellenfelet részesítheti előnyben. A tényleges páros harcot még igazolni kell.

Az RDF nyitóharcának külön erőforrás-mérése a tank képességeit, a közös dühköltséget, a három mágus és az első közvetlen gyógyítás fedezetét figyeli. Ez nem igazol teljes példányt.

## Papi pajzs, Fear Ward és a sárkánypár sorrendje

A szerveres próbában a Power Word: Shield kezdetben 2230 pontnyi sebzést tudott elnyelni. Az első százpontos találat után 2130 maradt. A lejáratot és a felhasználást a napló külön kezeli, jövőbeli újrapajzsozást nem számít. A normál műhelyben kizárólag a fegyverkovácsok és fémmunkások ellen hagyható figyelmen kívül a tisztán félelem elleni védelem lejárata. A Commanding Shout és a többi hatás továbbra is korlátozza az előrejelzést.

A felszerelt próbatanknál azonos, előre megadott mágussorozattal 84 782 a becsült terhelés, ha a sárkány esik ki elsőnek, és 72 549, ha az idomár. A második ellenfél végig aktív, az időben már felkerült vérzés a halál után is számít. Az idomár elsőként történő legyőzésekor hat hátralökéssel kell számolni. A mérés egyik sorrendet sem engedélyezi önmagában.

## A Hymn of Hope, Telestra és a helyreállítás

A papok közös ütemezője a natív manaarány szerinti első három helyből legalább két rászoruló játékost keres, köztük gyógyítót. Harmadik helyen kialakult holtversenyt nem dönt el a szerver helyett. Figyelembe veszi a kritikus életerőt, az elérhető másik gyógyítót, az alakváltást, az emberi varázslást és a már meglévő manaforrásokat. Az automatikus megbízás legalább két címzett visszaigazolását várja. A külön kért egycélú feladat megmarad. A gyógyító elérhetősége önmagában nem igazolja a teljes csapat gyógyítási kapacitását.

A Nexusban a boss eredeti példánya, a 47710-es aura és a kijelölhetőség együtt jelzi a klónfázist. A célpontválasztás ellenőrzi az idézőt, a harci kapcsolatot, az emberi utasítást és a tömegkontrollt. A teljes normál és heroic klónfázis világpróbája még hiányzik.

Az újraindítási ellenőrzés az első két naplóbejegyzést ugyanabban az adatbázis-olvasásban nézi. A későbbi létrehozási szándék kizárja a téves korai feloldást. A visszaigazolatlan csoportalakítást külön számolja. A natív csoportazonosító tartós bizonyítéka nélkül nem szabadítja fel a bizonytalan foglalást.

## Váltakozó RDF-keresés, Onyxia és az emberi irányítás visszaadása

A háttérben végzett 10 másodperces megfigyelés ugyanazon botok ismételt lekérdezésekor is véget ér. Az öt azonos botot használó teszt 40 lépésen át vált a normál és heroic keresés között. A futam saját igénye megtartja az azonosítóját és a 30 másodperces élettartamot. A szabad keretből kimarad a teleportáló és a világból kilépő bot. A futam által már lefoglalt bot pályaváltás közben is foglalja a helyét. Ez a jelöltkeresést igazolja. A teljes kategóriára érvényes alkalmasság és az önálló sorba állás még nyitott.

Az Onyxia 10/25 felmérése külön jelzi a kijelölt főtank Heroic Throw képességét, az 5/17 Frost mágust, a 3/6 gyógyítót és a csak egyéni módban megfigyelt gyógyítási költséget. Azonos alkalmasságnál a kezdő őrharcra használható szereplő kap elsőbbséget. A teljes raid alkalmassága ebből még nem következik.

Emberi átvételkor a bot sorban álló és már előkészített vészgyógyítása elveszti a jogosultságát változatlan munkamenet-azonosító mellett is. A játékos saját varázslata végrehajtható. A Halls of Reflection üldözésénél ugyanezt a váltást a pet is követi. A Hymn of Hope ellenőrzi a jelenlegi manahasználatot, a csoporttagságot és spontán használatkor a fennálló manaigényt.

## Utgarde Keep, a sárkányterem első párosa

A 63. világpróbában a két bejárati őr után mind az öt bot túlélte a 11 műhelyharcot, köztük a három kovácsmestert. A 125953 és 1971381 páros előtt több mint 150 másodpercig ugyanott álltak. A 145 útvonalmintában nem indult dobás. A modell 40,08 másodpercre 85 552 bejövő sebzést és a tartalékon felül 31 902 életerőnyi hiányt jelzett. A futtató izolált konténerét leállítottuk, a 137-es kilépés megszakított mérés. A hercegig és a teljes végigjátszásig nem jutottunk el.

Az új teszt a hátulról érkező ütések lehetséges értékeit kitérés, hárítás és blokkolás nélkül összesíti. A 99. percentilis azonos statok és független dobások mellett, a többi hatás maximumával együtt a két feltételes fókuszsorrendre 83 468 és 70 797. Ez csak diagnosztika. A világpróba új naplója támadónként és petenként követi a fenyegetést.

Az eredeti idomáron végrehajtott két külön Polymorph-próbában az előkészítés 1500 ms volt, a természetes időtartam 50 s, a másik alkalommal 100 sebzés megszakította az átváltozást. A teszt adott holdjelölést és támadólistát használ. A közvetlen támadás és a pet védelme az aktív hatás alatt működött. A 113 pozíciós helyi rács, az 1822 pontú gyűrű és az 1568 pontos finomítás sem adott megfelelő falhelyet hat ellökéshez. A három vizsgálat részben átfed. A támadás indítását a mérés nem engedélyezi.

## A hercegek tankjai, védelem és az idomár

A Blood Prince Councilnál három tank esetén Valanar és Taldaram külön tankot kap. Keleseth tankja a Dark Nucleusokat gyűjti. Két tanknál a főtank mindkét közelharci herceget fogja. Az öt új döntési próba a szerepkiosztást ellenőrzi. Teljes raidharc még szükséges.

A modul a tank aktív személyes védelmét és a külső védelmet mindkét irányban figyeli. A három új szerverpróba ellenőrizte a párhuzamos védelem elhalasztását, a sürgős beavatkozás lehetőségét és a Soul Reaper sebzéséig szükséges hátralévő időt.

A normál Utgarde Keepben az idomárra előkészített Polymorph alatt a bot leállítja a célpontot veszélyeztető közelharcot és az előkészítés alatt álló Frostboltot is. A szerverpróbán a Polymorph 1,5 másodperc alatt elkészült, 50 másodpercig tarthatott, 100 sebzés megtörte. Az 500 ms után megszakított varázslat feloldotta a célpont védelmét. A már úton lévő lövedékek megmaradnak. Ha a tank a sárkányt fogja és az idomár a gyógyítót támadja, a modul egy mágust jelölhet ki mentésre. A tényleges önálló mentés még nincs igazolva.

Az 1568 finoman mintavételezett pozícióból 139 a fal geometriája, 974 az ismételt útvonalvizsgálat miatt esett ki az egyébként megfelelő helyek közül. Egyik sem teljesítette az összes feltételt. A sárkány és az idomár együttes megtámadása továbbra is nyitott.

## Gyógyítók, célváltások és a tank visszaútja

Valithriánál a botok portálhasználat előtt ellenőrzik, hogy tízfős raidben egy, huszonöt fősben két kint maradó botgyógyító együtt eléri-e az összes megfigyelt tankot. A következő közvetlen gyógyításhoz szükséges manát a már megkezdett varázslás költsége után számítják. A Blistering Zombie elől menekülő gyógyító kiesik a számításból. Ez egy következő gyógyítás ellenőrzése, a folyamatos ellátást még külön mérni kell.

A Power Infusion kiosztása a gyógyítóknak ad elsőbbséget, ha legalább két csapattag közepesen sérült. A támadó célpont kiválasztásához a pap aktív varázserő-bónuszt, megkezdett közvetlen varázslást, további fedezetet a manából és a tank fenyegetésének 70 százaléka alatti saját fenyegetést keres. A 14 natív esetben ember és bot is kapott támogatást. A teszt adott varázserő-bónusszal és mért következő varázslási idővel dolgozik. A már folyamatban lévő varázslás nem rövidül.

Jaraxxusnál a segédtankok a használható tauntok alapján választanak a démonok közül. A Halls of Reflection üldözésénél a tank távolról is visszahívhatja a csapattagra támadó ghoult vagy abominationt. A döntési tesztek mellett itt is szükséges a teljes harci próba.

A sárkányteremben 33 vizsgált kiinduló helyből 18 felelt meg egyetlen kilökés és visszaút időpróbáján. A legközelebbi megfelelő helyen a leghosszabb számított ciklus 5017 ms volt az egy másodperces tartalékkal. A bot csak a saját harcában megfigyelt 49722 után próbálhat visszafutni a kiinduló helyre. A tényleges ismételt visszatérést és a csapat elhelyezkedését még igazolni kell. Az idomár feltételes, 25,72 másodperces kontrolljával is 62 005 egység becsült nyomás maradt. Ez meghaladja a korábbi csapat 60 030 egységes keretét.

A Fear Ward és a tiszta Shadow Protection lejárata az első igazolt idomár és sárkány együttes vizsgálatánál már nem rövidíti a felhasználható időt. A támadás indításának többi feltétele megmaradt. A külön választható felszereléspróbában a 290 a modul készletazonosítója, a tárgyak szintje 264–284. Az eredeti 200-as tesztkészlet változatlan.

## Razuvious, árnyékellenállás és a sárkányterem

Razuviousnál tízfős csapatban két tank külön kristályt, huszonöt főnél két alkalmas sebző pap külön tanítványt kap. A döntés figyeli a játékosok kontrollját, a Bone Barrier és a Taunt sorrendjét. A hat döntési teszt sikerült. A teljes harc és a tényleges irányítás még ellenőrizendő.

Az ICC Infest és Pungent Blight előtt a Divine Guardian után az Aura Mastery is választható saját Shadow Resistance Aurával. A hat natív eset az érintett karaktereket és az ellenállás növekedését is vizsgálja. A tényleges elnyelt sebzés ebből nem állapítható meg.

Két korábban mért indulóhelyen a kibővített felálláskeresés 144 és 88 lehetőséget vizsgált. A járhatóság, az észlelési távolság és a gyógyítói vagy sebzői elérés együtt egyiknél sem teljesült. A felszerelés-összehasonlító próba a harcosnál üresen hagyja a hiányzó fegyverismeretet igénylő helyet. A külön szerverfutás eredménye nem része a fenti tesztszámnak.

## Fegyverismeret, sárkányterem és csatornázás

Az első összehasonlító szerverpróbán a nyolc műhelyharc mindegyikében a pap kliensének küldött szervercsomag jelezte a Heroic Throw melléütését. A harcos kardismerete mellett a 50738-as egykezes buzogány használatát a próba nem állította azonos szintre. A felszerelés hatásának összehasonlítására ez a mérés alkalmatlan. Öt élő karakterrel a 125953-as sárkánynál több mint 150 másodpercig változatlan helyzetben maradtak. A 148 elutasítást követő kézi leállítás kilépési kódja 137. A külön tesztszolgáltatások leálltak.

A javított próbában a két fegyverismeret azonos, a teszt felszerelés után a tényleges fegyvert is ellenőrzi. Az önálló szervező és a Heroic Throw előtti ellenőrzés a harcos tank aktuális fegyverét vizsgálja. A megengedett tíz pont lemaradás saját szinthez viszonyított tervezési döntés a szerver találati képletének töréspontja alapján. A modul a játékosok és a botok fegyverismeretét nem állítja át.

A mágus saját Ice Barrier pajzsa a két vizsgált normál helyzetben kimarad a támadás időkorlátjából. A gyógyító a tank útját ellenőrzi. A sárkányteremben a botok a hosszabb helyezkedést két lépésre bonthatják, érkezéskor újramérve az útvonalat. A 288 és 176 felállásból még egy sem felelt meg. Az ellenfelek mozgásának vizsgálata három konkrét eredeti NPC-re vonatkozik. A közvetlen észlelési távolságot végig ellenőrizzük.

Razuviousnál a pap a tanítvány és a boss közös hatótávolságába helyezkedik. Az irányítás saját, aktív csatornázáshoz és aurához kötött. Az ICC Aura Mastery öt új natív próbája Sindragosa Blistering Cold varázslatát, a Blazing Skeleton célzott Fireball lövedékét, valamint a téves iskolát és az emberi elsőbbséget is vizsgálja. A tűzvédelemhez a célpont legfeljebb 40 százalék életerőn lehet. A mérés az ellenállás tényleges változását igazolja.

## A műhely kijárata, a visszalökés és a Négy Lovas

A 88. világpróbában a felszerelt buzogány gyakorlása után hét Heroic Throw talált. A korábbi nyolc dobás mind elhibázta a célját. Egyszer a fegyverkovács a lövedék útja közben került segítőtávolságba. A becslés most a repülés idejét és a megfigyelés késését is figyelembe veszi. A kijáratnál az eredetileg 11,06 yardra álló második fémmunkás az üldözés során 10 yardon belülre kerülhet. A csapat több mint 154 másodpercig itt állt, ezért ezt a próbát megszakítottuk. A két ellenfél lehetséges együttes sebzése már része a döntésnek. A második ellenfelet csak tényleges harci kapcsolat után támadhatják.

A 93. változat három mért kezdőhelyén sikerült a tank felállási útvonalát ellenőrizni. A visszatéréshez helyszínenként 30 irány- és sebességmintát vizsgáltunk a szerver saját útvonaltervezőjével. A mágusok lőtávjánál mindkét fél harci elérésével számolunk. A nagy sebzésű tűzvarázslatokhoz a tanknak kell tartania az ellenfelet, és a mágus fenyegetése nem érheti el a tankénak a 70 százalékát. Ez a pillanatnyi érték, egy következő kritikus találat továbbra is okozhat célváltást.

A Négy Lovasnál a hátsó páros a tényleges harmadik jelre indul, a kiválasztás figyelembe veszi a gyógyítók elosztását és a veszélyes zónákat. Az első tankpárnál a második taunt feltétele az első igazolt hatása. A Meteorhoz a tényleges varázslás alatt gyűlnek össze a kijelölt társak. Ezek döntési tesztek, a teljes 10 és 25 fős harc még hátravan.

## Fenyegetés, átirányítás és visszatérés a csapathoz

A harcos raidtank legalább 70 százalékos fenyegetésnél a leginkább veszélyeztetett alkalmas sebzőre teheti a Vigilance-t. Leadás előtt újra ellenőrzi a tankot, a célpontot és az ütköző átirányításokat. A tesztben az új fenyegetés 10 százaléka, glyph használatával 15 százaléka került a tankhoz. A felrakáskor keletkező fenyegetést külön mértük. A Négy Lovasnál az első igazolt taunt után a másodikat egyszer megismételheti a bot, ha a két célpont, a tankok és a jelölések folytonossága igazolható.

Infest és Pungent Blight előtt a Divine Guardian és az Aura Mastery után a saját alcsoportját védő Divine Sacrifice is kiosztható. Ehhez legalább két érintett társ és a teljes átirányítást további egy másodperccel lefedő saját Divine Shield kell. A főtank kimarad. A próba során az 1000 pontos találatból 700 érte a társat. A pajzs elvesztése megszüntette az automatikus átirányítást, a kézzel megújítottat megőrizte.

A 93. világpróbában a két bejárati őr után kilenc műhelyharcban tizenegy ellenfél esett el. Nyolc harcnál egyezett az előzetes és a tényleges ellenfélcsoport. A kilencedikben a 3. mágus Frost Novája a 15,74 yardra álló második fémmunkást is eltalálta. A területvizsgálat most a szerver mozgás alapján adott hatótávját is beszámítja. A csapat a rámpán akadt el. Mind az öten életben voltak, amikor 533 azonos elutasítás után megszakítottuk a próbát. A napló szerinti pontról a szerver saját útvonalkeresője az új ellenőrzéssel 12,57 yardos járható utat talált. A teljes útvonal és az önálló belépés ellenőrzése még hátravan.

## Folytatási pont a szünet után

A 100. változat ellenőrzött tesztsora 1853 C++- és 39 Python-tesztet tartalmaz. A külön indított 100. teljes világpróbát a kért szünet miatt a bejárati harc közben megszakítottuk. A futtató 137-es kilépést rögzített, az elkülönített szolgáltatások leálltak. Ez a próba nem számít teljesített futásnak.

A folytatás első feladata a normál UK világpróba újraindítása azonos összehasonlító felszereléssel. A 125907-es járőr negyedik megállójánál ellenőrizni kell a 125900-as fémmunkás külön célzását, majd a 125902 és 125901 melletti Frost Novát, a harmadik mágus visszatérését a rámpán és a sárkánytermi felállást. A tesztcsapat 68-as szinten lép be, és bent kapja meg a 80-as összeállítást. Az önálló, 80-as szintű normál és heroic RDF, illetve a teljes 10 és 25 fős raid még igazolásra vár. A 16 dungeon és 9 raid profilja továbbra is Declared.

## Saurfang, Onyxia és a Nexus parancsnoka

A Heroism és a Bloodlust automatikus kiosztásához Saurfangnak ténylegesen harcolnia kell, 31 százalék alatti életerővel és saját Frenzy aurával. A sámánnak a teljes raid több mint felét el kell érnie. Az AI az érintetteket leadás előtt újra ellenőrzi, és figyelembe veszi a kézi kiosztást, az emberi leadást, a Power Infusiont, a Sated és az Exhaustion hatását. Az elkülönített próbák a Frenzy állapotát bemenetként kapták. A 10 és 25 fős tesztek az időzítés, a helyettesítés és a tényleges varázshatás ellenőrzésére szolgálnak.

Onyxiánál a kijelölt melléktank átveheti az elszabadult Lair Guardot, ha az egy nem tank játékost támad. A Nexus parancsnokánál a botok az adott példányban ténylegesen megjelent ellenfelet és annak aktív Whirlwind varázslását követik. A kitéréshez elég idő és járható út kell. A három Nexus- és négy Onyxia-döntési próba után a teljes harc és a mozgás világpróbája még hátravan.

A 98. világpróbában a két bejárati őr után két műhelyharc zajlott le az előre jelzett ellenfelekkel. A következő járőr üldözési útja egy álló fémmunkás mellett haladt el. Mind az öt bot életben volt, de több mint 154 másodpercen át egy helyben álltak, ezért a próbát megszakítottuk. A javítás a járőr távoli megállásakor külön megvizsgálja az álló fémmunkás önálló elérését. Csak az eredeti ellenőrzéseken átment, hat másodpercen keresztül folyamatosan megfigyelt helyzetben indíthat dobást.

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

Azonos forrásverzión 1014 alapteszt, 83 natív regresszió, két célzott sanitizeres vizsgálat (6 és 151 eset), valamint egy World-próba sikerült. A hat guardian-eset a 83 között is szerepel.

## Következő játékmeneti cél

A csapatnak meg kell ítélnie, mely ellenfelek csatlakozhatnak a műhelyharcba, kibírja-e a tank a várható sebzést, és elegendő-e a gyógyítás és a kontroll. A 16 eredeti NPC közelségi aggróját, a segítséghívást és négy járőr útvonalát külön már vizsgáltuk. A futásvezérlő még nem használja együtt ezeket az adatokat.

## Korábbi eredmények

**Egy előkészített ötfős botcsapat saját AI-val legyőzte a normal UK eredeti két belépőőrét, majd mind az öt tag saját mozgással feljött a lépcsőn és együtt megállt a következő ellenfelek előtt.** Az egyik forrásazonosan ellenőrzött nyitóharc 13,934 másodpercig tartott; az eredeti spawnok 126047 és 126048, mind az öt bot túlélte. A három Frost mage tényleges natív sebzési eseményekkel vett részt.

A következő megállást az eredeti Weaponsmith 125906 / 24080 natív aggrótávolsága indokolta. A próba öt másodpercnyi közös, harcon kívüli megállást követelt, a tanktól legfeljebb 6 yardra és natív rálátással. A végső legnagyobb távolság 0,997 yard volt. A friss útvonalállapot létrehozását és a mozgási feladatokat külön nyom rögzíti.

A megfigyelő nem adott mozgást, támadást, castot, sebzést, gyógyítást, harci/threat-engedélyt vagy harc közbeni erőforrás-visszatöltést. Új forgócsoport-kihúzás nem történt.

**Új ellenőrzött komponens:** az eredeti Metalworker Fiery Weapon procja normal és heroic módban ténylegesen működik: három natív proc-találat külön mérve 600 életerőt vett le. Az aura eltávolítása megállítja a procot, az NPC rendes sebzése közben folytatódik. Ez külön, kezdeti aggróval és előkészített célponttal végzett NPC-vizsgálat; az önálló forgócsoport-harc még hátravan.

**A bizonyíték határa:** a próba 68-as natív RDF-belépés után kifejezett harc előtti tesztbemenetként készít elő egy 80-as warrior/priest/három-Frost-mage csapatot. Megtartja az eredeti vezérlési jogosultságot és azonos buildnél az aktív stratégiákat. Ez még nem igazolt 80-as random dungeonválasztás, termékkódos karakterfejlesztés, általános csapatkapacitás, önálló heroic clear vagy teljes dungeon-/raid-clear.

## Friss élő bemenet: a gazda és a guardian külön aggrója

Az élő közelségi bemenet a játékos mellett a közvetlenül játékoshoz tartozó, nem charmolt egységet is kezeli; a tulajdonos GUID-ját és a játékos/egység típust külön másolja. A natív Water Elemental (510, eredeti 70907-idézési tulajdonságok) kontrolljában a gazda a valódi UK-belépési metaadat pozícióján nulla eredeti műhelyjelöltet kapott. A guardian külön megadott, Metalworker melletti tesztpozícióján 2 normal és 3 heroic jelöltet kapott, a natív feltétellel egyezően. Ez valódi fő guardian, miközben a GetPet mutató üres.

Azonos 1892 forrással 1014 alapteszt, tizenkét natív és tizenkét célzott natív sanitizeres eset sikeres. A két új eset explicit natív idézési és elhelyezési bemenet; nem bot-cast, követési megérkezés vagy teljes idézés-/erőforrásfolyamat. A teljes kontrollált-egység-roster és a további idézések még hátravannak. A korábbi egyszeri váratlan World-harc oka továbbra sincs bizonyítva, és ez a felmérés még nincs a futásvezérlőbe kötve.

## Friss élő bemenet: az eredeti műhely-NPC-k közelségi aggrója

Elkészült az eredeti 16 műhely-NPC korlátos, élő közelségiaggró-felmérése is. Értékadatként másolja a térkép-, instance-, fázis-, címzett- és forrásazonosságot, pozíciót, aktuális szintet és életerőt, az aggrósugarat, a külön harci távolságot, a reakcióállapotot és az agresszív natív támadáskezdési jelöltséget. A segítséghívási konfigurációtól független; hibás szorzó, fázis, kettős vagy hiányzó eredeti forrás és aktív harc esetén ismeretlen. Az aktuális jelöltek egyeznek a natív kontroll kezdeti jelöltjeivel.

Azonos 1892 forrással 1014 alapteszt, tíz natív és tíz célzott natív sanitizeres eset sikeres. A korábbi minimális rácstesztből hiányzó játékosmodell okozta leállás diagnózisa külön megmaradt; a tesztben a natív geometriai bemenetet javítottuk. A felmérés teljes, élő és nyugodt eredeti műhelyállományt igényel, legfeljebb 100 méteres effektív aggrótávolságot támogat. Idegen NPC-ket, jövőbeli mozgást, teljes térképet vagy csapatkapacitást nem igazol, és továbbra sincs a futásvezérlőbe kötve. Saját új kihúzás még nincs.

## Friss natív kontroll: közelségi aggró, szintek és segítséghívás

A közvetlen közelségi aggró és a járőrözés új kontrolljai is elkészültek. 80-as, nagy életerejű tesztcélpont mellett, eredeti 16 műhely-NPC-vel, 60 másodperc szimulált frissítés és natív látótér-értesítések során kikapcsolt segítséghívás mellett is 3 NPC lépett harcba normal, 5 heroic módban. A négy új esetben kezdeti támadási parancs nincs; a natív AI kezeli az aggrót. Az aktuálisan sorsolt NPC-szint, az aggrósugár, a szorzó és a belépési idő rögzített bemenet/eredmény. A szintsorsolás miatt a bekapcsolt/kikapcsolt esetek nem azonos szintű párosított kísérletek.

A termékkód ebben az ellenőrzőpontban változatlan. Azonos 1892 forrással 1014 alapteszt, tíz natív és tíz célzott natív sanitizeres eset sikeres; ebben a hat korábbi rács-/segítséghívási kontroll is benne van. Ez 16 NPC és előkészített célpont vizsgálata, nem teljes World-látótérütemezés, csapatkapacitás vagy saját új kihúzás. A teljes időbeli ellenfélcsoport és a futásvezérlőbe kötés továbbra is hátravan.

## Friss javítás: segítséghívás és betöltött objektumrácsok

A segítséghívási felmérés már nem tekinti ismert eredménynek a be nem töltött objektumrácsok kihagyását. A legfeljebb 100 méteres keresés legfeljebb négy rácsának natív betöltöttségét olvasással ellenőrzi; a terepadat önmagában nem elég. Nem tölt be rácsot, és nem módosít NPC-t vagy konfigurációt. A kikapcsolt sugár továbbra is ismert üres eredményt ad. Normal/heroic módban két korábban elbukó rácskontroll, a négy meglévő segítséghívási kontroll, valamint 1014 alapteszt és hat célzott natív sanitizeres eset sikeres, azonos 1892 forrással.

Ez a felmérés továbbra sincs a futásvezérlőbe kötve. Ehhez a változáshoz nem futott új World-próba; az előző, 16,734 másodperces saját őrpárharc és rendezett megállás bizonyítéka az előző ellenőrzőpont forrásához tartozik. A teljes időbeli ellenfélcsoport és a következő saját műhelyharc még hátravan.

## Friss közös AI-javítás: koordinátás varázslás várakozás közben

A koordinátás varázslás közös ellenőrzése is megkapta a futás várakozási szabályát. Korábban mind a hat 5/10/25 fős normal/heroic kontroll engedélyezte a Blizzard, a Rain of Fire és a Hurricane koordinátás útját, miközben az egységre célzó ellenőrzés már tiltotta őket. A javítás után mindhárom engedély elutasított; a foglalás nélküli és már harcoló állapot, a támogató előkészület és az érvényes kézi felhatalmazás kontrolljai sikeresek. A hat új natív kontrollban nem castoltunk: ezek az engedélyezési kódutat igazolják.

Azonos 1892 forrással 1014 alapteszt, 29 natív, 29 célzott natív sanitizeres, 134 célzott közös AI-/modell-sanitizeres eset és egy friss World-próba sikeres. A 29 natív eset a meglévő 23 területi/csatornázási regressziót is tartalmazza. A World saját UK-őrpárharca 16.734 másodperc; öt túlélő és rendezett megállás a műhely előtt, új forge-kihúzás nélkül. A harc közbeni teljes AoE-/láncolási lefedés és a teljes dungeon-/raidfejlesztés továbbra is hátravan.

## Friss közös AI-javítás: új NPC közvetlen kihúzása harc közben

A korábbi általános harci engedő ág miatt a birtokolt bot egy már folyó instance-harcban új, még harcon kívüli NPC ellen is kapott melee-/közvetlen varázslati engedélyt. Mind a hat 5/10/25 fős normal/heroic kontroll kimutatta; a tesztben az új NPC-t nem támadtuk és nem castoltunk rá. A meglévő, engedélyezett harci célpont működött. Az első külön sikertelen próba még a melee-parancs és a tényleges natív harci kontaktus közti különbséget hibázta ki; ez és a tényleges hat hibás eset külön megmaradt.

A javítás birtokolt instance-harcban tényleges natív önvédelmi vagy a birtokolt csapathoz tartozó harci/threat-forrást kér a támadó műveletekhez és az élő NPC elleni közvetlen, nem területi/nem láncoló ellenséges varázslatokhoz. Az önvédekezési ág az érkezési/vezérlési átmeneteket is kezeli. A kézi/vészhelyzeti, saját/támogató, területi/láncoló, játékos/pet/holttest és kültéri esetek meglévő határa megmarad. A teljes AoE-/guardian-/célpontválasztási/mozgási lefedés további munka.

**1014 alapteszt, 75 natív, hat célzott natív sanitizeres, 133 célzott közös AI-/modell-sanitizeres eset és egy friss World-próba sikeres**, azonos 1892 forrással. A World-próba saját csapata 16.403 másodperc alatt legyőzte a két eredeti UK-belépőőrt, öt túlélővel közösen megállt az eredeti Weaponsmith előtt. Új forge-kihúzás nem történt. A 68-as natív RDF-belépés utáni kifejezett 80-as warrior/priest/három-Frost tesztbemenet határa megmarad; ez továbbra sem általános kapacitás, teljes clear vagy automatikus random indulás.

A javítás a meglévő közös művelet-/varázslatellenőrzési kódútban működik; a forge-becslés futásvezérlőbe kötése ettől még hátravan. A korábbi egyszeri váratlan műhely előtti harc oka nincs bizonyítva, ezt nem nevezzük annak igazolt megoldásának.

## Friss komponens: korlátos élő segítséghívási bemenet

Elkészült az eredeti UK forge-spawnokra szűkített, csak olvasó szerveroldali bemenet. A hívó és célpont nyugalmi állapotában a natív fázis-/jogosultság-/középponti távolság-/rálátás-ellenőrzéssel másolja a jelenlegi segítőjelölteket és a tényleges konfigurációt. Legfeljebb 256 objektumot és 16 jelöltet kezel; hibás, hiányos vagy kétértelmű forrásnál nem ad becslést. A nulla sugár ismert üres eredmény.

A négy normal/heroic, bekapcsolt/kikapcsolt kontrollban a másolt lista egyezett a natív listával: bekapcsolva nyolc vizsgált objektumból egy jelölt, kikapcsolva nulla. A hibás fázis/sugár/késleltetés/ismétlés elutasítása és visszaállítása, a valódi ismétlődő spawn-azonosság elutasítása/takarítás utáni helyreállása és az aktív harc elutasítása is sikeres. A megfigyelés HP-t, manát, páncélt vagy a 16 NPC támadási időzítőjét nem módosít.

**1014 alapteszt, négy natív és négy célzott natív sanitizeres eset sikeres**, azonos 1892 forrással; az új C++ observer is instrumentált. Két új belső fájl és a natív teszt változott; a korábbi termékkód változatlan. A komponens még nincs a futásvezérlőbe kötve. A privát már-hívott/függő eseményállapotot, a jövőbeli járőr-/üldözési/közvetlen aggrót, a teljes ellenfélcsoportot és csapatkapacitást továbbra is ki kell dolgozni. Saját következő forge-harc még nem történt.

## Friss kontroll: natív késleltetett és ismétlődő segítséghívás

Egyetlen eredeti Metalworker (125894) kapott kezdeti aggrót. A natív jogosultság/távolság/rálátás alapján kezdetben az eredeti 125908-as Weaponsmith volt segítőjelölt; a natív késleltetett esemény 2000 ms-nál harcba hozta. A későbbi ismételt keresés a kezdeti listán nem szereplő 125906-ot 11 000 ms-nál csatlakoztatta. Normal/heroic módban is három eredeti NPC került harcba.

A kikapcsolt sugárral végzett két kontrollban csak a kezdeti NPC maradt harcban, későbbi csatlakozó nélkül. Az eredeti négy járőrút és a célpont közös; a sugár 10-ről 0 yardra változik. A 2000 ms-os késleltetés és 3000 ms-os ismétlés a core alapértékeivel egyező tesztbemenet. További NPC-támadási/mozgási/cast-/időzítőparancs nincs.

A célpont előkészített HumanWarrior, a szintje a casteré legfeljebb 80-ig, HP-ja 10 millió, páncélja 20 000, helye a kezdeti NPC mellett. A próba 16 forge-NPC és a célpont 60 másodpercnyi szimulált frissítését végzi, a többi regisztrált NPC váratlan harcát is ellenőrizve. Ez nem teljes térképi NPC-/World-frissítés, általános közvetlen aggró, jövőbeli ellenfélcsoport vagy csapatkapacitás.

**1014 alapteszt, négy natív és négy célzott natív sanitizeres eset sikeres**, azonos 1890 forrással. A termékkód a beab27f változathoz képest változatlan. Következik a korlátos élő segítséghívási bemenet, a mozgással és közvetlen aggróval összekapcsolt teljes lefedés, majd a csapatkapacitás és a saját forge-harc. Új World-/teljesítménypróba és saját kihúzás még nincs.

## Friss kontroll: mind a négy eredeti Weaponsmith járőrköre

Az eredeti műhelyrészben négy Weaponsmith van, nem csak az elöl vizsgált három. A negyedik (125909) útvonala a következő szakaszból x=299,061-ig visszanyúlik; ezt is bevontam a lefedésbe. A privát próba négy eredeti addon-/24 waypoint-sort használ. Mindkét nehézségen mind a négy NPC a saját natív mozgásával teljes kört tett meg; a home-pozíciók is natívan változtak.

A 24 natív útkeresős szakasz NORMAL eredményt adott, 100 referencia-ponttal; a tényleges pozíciók a mért határokon belül maradtak. A próba 56 350 ms-nyi szimulált mozgási frissítést és 5109 lineáris spline-mintát fed le. Nem adunk NPC-mozgásparancsot, helyezést, aggrót, castot vagy időzítőt. Ez nem teljes World-futás vagy későbbi változó térképre szóló mozgási garancia.

Az első próba hibásan nulla megállást várt. Az eredeti első három útvonalon két-két 15 másodperces megállás van; a javított kontroll 14 975 ms-os tényleges várakozásokat mért 25 ms-os ütem mellett. A negyedik járőr nem várakozott. A sikertelen bizonyíték megmaradt; ez tesztfeltevés-javítás volt.

**1014 alapteszt, két natív és két célzott natív sanitizeres eset sikeres**, azonos 1890 forrással. A három első járőr korábbi hat natív/hat sanitizeres sorozata az utána futó Sunder-/Cleave-eseteket is ellenőrizte. A termékkód a 8a8e4fc változathoz képest változatlan; csak a natív tesztfájl módosult. A tényleges késleltetett/ismételt segítséghívás, a teljes ellenfélcsoport, a kapacitás és a saját forge-harc következik.

## Friss javítás: minden közös Sunder-forrás nyugalmi állapota

Az eltolt kezdeti aggróval végzett normal/heroic kontroll kimutatta, hogy a nyugalomban lévő NPC-re még kaptunk közös becslést, miközben a társa Sunder-castot zárt le. A közös API most minden megadott forrás mind a négy natív spell-slotját ellenőrzi. Az eredeti egycasteres út változatlan; NPC-castot, statot vagy időzítőt nem módosítunk.

A korábban elbukó két eset sikeres, a nyugalmi újramérések több stackállapoton és az ötös stacken is működnek. **1014 alapteszt, két érintett natív és két érintett natív sanitizeres eset sikeres**, azonos 1890 forrással. A régi 63-as natív és 133-as AI-/modell-sorozat a c22b3de történeti ellenőrzőpontjához tartozik; az érintetlen részek forrásazonosságát külön ellenőriztem. Új World-/teljesítménypróba és saját forge-kihúzás nem történt.

A sikertelen próba megmaradt. Ez a hiányzó közös forrásellenőrzést igazolja; tényleges sebzés-alulbecslést vagy a korábbi váratlan World-harc megoldását nem bizonyítja. Következik a három eredeti Weaponsmith natív járőrköre és a teljes segítséghívási csoport.

## Friss eredmény: összekapcsolt forge-becslések és CC-időtartam

Elkészült a Weaponsmith egy megadott célpontra, aktuális más módosítókra feltételes fizikai időablaka. A Cleave és Concussion Blow ugyanazt a fehérütés-helyet használja, ezért a becslés nem adja össze őket három külön támadásként. A korlátos elosztás 15 000 teljesen felsorolt referenciaesettel egyezik. A Cleave további célpontjainak lehetősége külön szám; a teljes célpontgeometria még nincs megoldva.

Két eredeti időtartamcsökkentő aurával a natív NPC-AI ténylegesen 4000 ms-os stunt és 2500 ms-os disarmot okozott. A jelenlegi módosítókat külön megfigyelő kezeli; az új, ütemezett kontrollveszteség becslése konzervatívan az eredeti öt másodpercet tartja. A már aktív kontrollok és a teljes csapat DPS-/HPS-vesztesége további feladat.

A Metalworker időablak az összes megadott Sunder-forrás lehetőségeiből egy közös stack-/páncélhatást számol. A két kezdeti sikertelen esetben a próba még a natív Sunder generic spell lezárása közben kérte a becslést. A csak olvasó diagnózis ezt normal/heroic módban is kimérte. A termékkód elutasítása megmaradt; a javított próba ellenőrzi azt, majd a natív takarítás után újramér, több stackállapotban az ötös stackig. NPC-castot vagy időzítőt nem módosítunk. A sikertelen bizonyítékok is megmaradtak.

**1014 alapteszt, 63 natív, négy célzott natív sanitizeres és 133 célzott közös AI-/modell-sanitizeres eset sikeres**, azonos 1890 C++-, header- és SQL-forrással. A pontos mozgó segítséghívási ellenfélcsoport, a további módosítók/aktív kontrollok minősítése, a csapatkapacitás és a futásvezérlőbe kötés következik. A saját következő forge-harc még nem történt meg; új World-/teljesítménypróba sem készült.

Az alábbi részletes komponensszakaszok korábbi ellenőrzőpontokat dokumentálnak; az ott még hiányzó részek közül több az újabb szakaszokban már elkészült. A lentebbi összesített hátralévő feladatok továbbra is nyitottak.

## Sunder: feltételes csoportos bemenet is elkészült

Az új megfigyelő legfeljebb 16 egyedi eredeti caster GUID-/spawn-/értékadatait kezeli. Aura hiányában az aktuális lehetséges új források közül a legerősebb páncélcsökkentést választja. Meglévő auránál az eredeti tulajdonost és a kért, legfeljebb 120 másodperces időablakot lefedő hátralévő időt követeli meg; egyébként nem ad becslést. A korábbi egycasteres páncélalternatívákat használja, rögzített aktuális többi célpontstatisztika mellett.

A két eredeti NPC normal/heroic próbájában a kezdeti forrásválasztás és az aktív auratulajdonos alternatívái egyeztek a natív stack-/páncélváltozásokkal. Üres, ismétlődő, túl nagy, hibás fázisú, idegen tulajdonosú és az aura idején túlnyúló kérések elutasítása is ellenőrzött. A kezdeti megfigyelés HP-t, manát, páncélt vagy NPC-támadási időzítőt nem módosít. A régi egycasteres függvénytörzs és annak szigorú szerződése változatlan.

Az 1013 alap-, 61 natív és két célzott natív sanitizeres eset sikeres, azonos 1888 forrással. Ez feltételes bemenet a megadott forrásokra; a többi módosító jövőbeli stabilitását, a teljes becsatlakozó ellenfélcsoportot és a csapatkapacitást még nem igazolja. A Weaponsmith teljes sebzési/CC-időablaka és a saját forge-harc következik.

## Sunder: két eredeti NPC közös aurája ellenőrzött

Két eredeti Metalworker saját normal/heroic SmartAI-ja támadott egy közös natív warrior célpontot. Az eredeti adatbázis közös aura-beállításával egyetlen Sunder-aura épült legfeljebb öt stackre; az eredeti caster azonossága megmaradt. Az ahhoz tartozó natív stackenkénti érték és a tényleges páncél egyezett minden megfigyelt stackváltozásnál. Mindkét NPC legalább kétszer ténylegesen végrehajtotta a Sundert.

A célpont kezdeti helye/szintje/HP-ja/20 000-es páncélja és a két kezdeti aggró tesztbemenet. NPC-castot, találati vagy stackeredményt nem adunk. A jelenlegi auratulajdonos egycasteres bemenete működik; a másik NPC-re kérdezett szigorú egycasteres megfigyelő helyesen elutasít. A termékkód ebben a lépésben változatlan.

Az izolált tesztadatbázisba bekerült a két eredeti spell_custom_attr sor; a korábbi egycasteres kontrollok nem igazoltak többcasteres viselkedést. Egy kezdeti oszlopnévhiba még a harci próba előtt megállította az adatbetöltést; ezt javítottam, a sikertelen előkészítés megmaradt.

Az 1013 alap-, 61 natív és két célzott natív sanitizeres eset sikeres, azonos 1888 forrással. A korábbi World-/AI-/teljesítménybizonyítékok az egy ismert, általuk nem futtatott natív tesztfájl eltérésével maradnak meg. A feltételes csoportos Sunder-bemenet, a teljes harci becslés és a következő saját forge-harc még hátravan.

## Weaponsmith: a Cleave másodlagos célpontja és AoE-szakasza ellenőrzött

Külön aktuális szakasz őrzi az általános és NPC-k elleni AoE-szorzót, majd a láncolás egyszeres faktorát, mindhárom natív egészre alakítással. Az eredeti kétcélpontos 42724-es Cleave szűk forrás-/alakellenőrzést és friss done/taken-visszaellenőrzést kap; hibás auraérték vagy konverzió nem ad becslést.

Az új normal/heroic, négy játékosos kontrollban az eredeti AI választotta ki a közeli elülső másodlagos célpontot; a hátul és távol álló kontroll érintetlen maradt. A kiválasztott célpontot sikertelen találatnál is ellenőrizzük. Az elsődleges célponton két eredeti, megadott AoE-csökkentő aura szerepel; az aktuális sebzési szakaszok a tényleges HP-veszteséggel is egyeznek. A hibás módosító elutasítása/visszaállítása és a HP-/mana-/időzítő-mellékhatás-mentesség is ellenőrzött.

Két tesztkörnyezet-hiba közben megszakadt próbákat okozott: az új kontrollok kasztja nem volt beállítva, majd a térkép takarítási listájából is kimaradtak. A szimbolizált natív/sanitizeres hibák megmaradtak; a kontrollok előkészítését és közös takarítását javítottam. Az AoE-termékkód e két javítás alatt változatlan volt.

Az 1013 alap-, 59 natív, két célzott natív sanitizeres és 132 célzott közös AI-/modell-sanitizeres eset sikeres, azonos 1888 forrással. A három eredeti Weaponsmith-járőr, a közös többcasteres Sunder, a teljes segítséghívási csoport, a CC csapatkapacitás-hatása és a saját forge-harc még hátravan. Új World-/teljesítménypróba és új kihúzás nem történt.

## Weaponsmith: a fegyversebzési szakaszok is ellenőrzöttek

A Concussion Blow nulla lapos bónuszú fegyversebzését külön kezeli az új bemenet, a natív float-/egészre alakítási sorrenddel. Nem százalékos sebzésnek tekinti. A korábbi százalékos út megmarad; az általános egész fegyverszakasz új neve mellett a régi név forráskompatibilis alias.

Az eredeti NPC saját normal/heroic AI-harcában most már a sikeres Cleave-/Concussion-találatok kritikus előtti értékét és külön HP-veszteségét is az aktuális done/taken/páncél/kritikus szakaszokhoz hasonlítjuk. A megfigyelés HP-t, manát és támadási időzítőt nem módosít. Az új aritmetikai próba 44 kis- és float-határértékű natív számítást, negatív/fordított tartományt és hibás konverziókat fed le.

Az 1012 alap-, 57 natív, két célzott natív sanitizeres és 131 célzott közös AI-/modell-sanitizeres eset sikeres, azonos 1888 forrással. A mostani célpontokon nincs külön AoE-elkerülés. A Cleave másodlagos célpontja és AoE-szakasza, a CC csapatkapacitás-hatása, a három eredeti Weaponsmith-járőrrel együtt számolt segítséghívási csoport és a saját forge-harc még hátravan. Új World-/teljesítménypróba és új kihúzás nem történt.

## Weaponsmith: az eredeti AI, a stun és a disarm ellenőrzött

Az eredeti Weaponsmith három ismétlődő képességének és az aggróhoz tartozó szövegének aktuális SmartAI-forrását külön, korlátos megfigyelő kezeli. Két 35 másodperces, normal és heroic kontrollban az NPC maga használta a Cleave-et, a Concussion Blow-t és a Disarmot. Külön HP-veszteség, tényleges stun-/disarm-állapot, legfeljebb 5000 ms-os időtartam, natív megszűnés és a fegyver újbóli használhatósága is ellenőrzött.

A kezdeti aggró és az előkészített warrior célpont helye, szintje, HP-ja, kardismerete és eredeti 25-ös kardja tesztbemenet. A teszt nem ad NPC-castot, találati/sebzési vagy bénítási eredményt. Ez eredeti NPC-AI-kontroll, a saját ötfős csapat következő harca még hátravan.

Az 1011 alap-, 57 natív és két célzott natív sanitizeres eset sikeres, azonos 1888 forrással. A Weaponsmith sebzési modellje és a stun/disarm csapatkapacitásra gyakorolt hatása, a pontos segítséghívási ellenfélcsoport és a futásvezérlőbe kötés következik. A saját privát próbák szolgáltatásai leálltak; új World-/teljesítménypróba és új forge-kihúzás nem történt.

## Metalworker: a tűz kritikus szakasza is ellenőrzött

A kapcsolt időablak már a natív done/taken kritikus esélyt és a tűz kritikus bónuszát is kezeli, korlátos forrás-/értékellenőrzéssel. Az NPC natív −100-as spell-kiindulóértéke nem jelenti automatikusan a kritikus lehetetlenségét: célpontoldali módosító növelheti azt. A két új, megadott kritikus sérülékenységgel végzett kontrollban az eredeti NPC ténylegesen kritikus procokat okozott: normal módban 300, heroic Shield Wall mellett 118 HP/találat. A teszt nem ad NPC-castot, kritikus eredményt vagy sebzést.

A régi hookmező kritikus előtti200/79-es értékét korábban végső sebzésként kezelő assertet pontosítottam; a sikertelen futás megmaradt. Az új modell és a tényleges300/118 HP már abban a futásban is egyezett. A hibás kritikus módosító visszautasítása/visszaállítása és a megfigyelés HP-/mana-/időzítő-mellékhatás-mentessége is ellenőrzött.

Az 1011 alap-, 55 natív és két célzott natív sanitizeres eset sikeres, azonos 1888 forrással. A többi módosító jövőbeli élettartama, a Weaponsmith, a teljes becsatlakozó ellenfélcsoport és a futásvezérlőbe kötés még hátravan; a következő saját forge-húzás nem történt meg.

## Metalworker: kapcsolt feltételes fizikai-/tűzsebzési időablak

Az Enrage, Sunder és Fiery Weapon eddigi bemenetei már egy közös, legfeljebb 120 másodperces, aktuális más módosítókra feltételes időablakba kapcsolódnak. Külön kezeli az ütés-/Sunder-/proc-lehetőségeket, a feltételes páncélt, a fizikai kritikus/crushing szakaszt, valamint az aktuális nem kritikus tűzsebzési bónuszszakaszt. A támadási visszaállásokból számolt ütem és a parry haste felső korlátja külön marad.

Tíz eredeti normal/heroic kontrollban a külön mért fizikai HP-vesztés és Fiery-veszteség is a feltételes szakaszkorlátokon belül maradt, beleértve a Sunder-/szorzós-/Enrage-/Shield Wall-eseteket. A teszt nem ad NPC-castot. Az 1011 alap-, 53 natív és négy célzott natív sanitizeres eset sikeres, azonos 1888 forrással.

Ez még nem teljes bejövő HP-modell vagy csoportkapacitás: a tűz kritikus szakasza, a többi módosító jövőbeli élettartama, a Weaponsmith, a teljes becsatlakozó ellenfélcsoport és a futásvezérlőbe kötés hátravan. A következő saját forge-húzás továbbra sem történt meg.

## Sunder: ellenőrzött feltételes páncélértékek nulla–öt stackre

Elkészült az eredeti Metalworker Sunderjének külön páncélmodellje: az aktuális többi játékosstatisztikát rögzítve csak az adott NPC saját Sunder-hozzájárulását cseréli nulla–öt stackre. A natív lebegőpontos sorrendet, a régi auraérték eltávolítását és az új hozzáadását, valamint a negatív páncél nullára vágását követi. A megfigyelő nem ír át statot vagy aurát.

Négy eredeti SmartAI-kontrollban egyezett az előre számolt teljes hatos alternatívasor a ténylegesen felépülő stackek utáni páncéllal: a két korábbi egyszerű és két új, agilityt/lapos bónuszt/nem egységnyi szorzókat használó normal/heroic esetben. A nulla alatti páncél natív levágását külön, visszaállított tesztbemenet ellenőrzi.

Az 1011 alap-, 53 natív és két célzott natív sanitizeres eset sikeres, azonos 1886 forrással. Ez feltételes, aktuális más statokra épülő értéksor; a jövőbeli cast-/stacklehetőségek, a többi módosító élettartama és a teljes harci időablak összerakása még hátravan. A futásvezérlő még nem használja.

## Metalworker: kezelt natív haste/cache-eltérés

Az előző ellenőrzőpontban azonosított haste/cache-eltérést a szűken minősített Metalworker-bemenet és Enrage-alternatíva már kezeli. Külön megfigyelés őrzi a fehér ütéshez ténylegesen használt tárolt sebzést és a natívan újraszámolt értékeket; a korábbi szigorú API szerződése megmarad. A termékkód nem állítja át az NPC időzítését vagy statjait.

A natív kontrollokban az 1999 ms-ra rekonstruált állapotból előre számolt következő Enrage mindkét sebzéshatára és az 1537 ms-os visszaállási idő is egyezett a natív eredménnyel. Külön fehérütés-kontroll igazolja a cache használatát. Egy kifejezetten rövidített, 1 ms-os tesztaurát a natív Unit-frissítés járat le; az utána maradó állapotban is működik az új bemenet. Ez a lejárati út ellenőrzése, nem a teljes eredeti auraidőtartam kivárása.

Az 1011 alap-, 51 natív és négy célzott natív sanitizeres eset sikeres, azonos 1884 forrással. A régi sikertelen próbák és a pontos natív diagnózis megmaradtak. A teljes időablakos, célpontmódosítós Sunder/Fiery-becslés és a futásvezérlőbe kötés továbbra is hátravan.

## Metalworker: ellenőrzött Enrage-alternatíva, nyitott haste-lejárati korláttal (korábbi ellenőrzőpont)

Elkészült az eredeti Metalworker saját Enrage-jének külön, aktuális állapotból képzett fegyversebzés-/támadásiütem-alternatívája. Normal és heroic módban az Enrage előtt számolt mindkét sebzéshatár és a támadási idő pontosan egyezett a későbbi tényleges SmartAI-Enrage állapotával, az aktív hatás ismételt felszorzása nélkül. Öt külön forráskontroll utasítja el a hiányzó, idegen vagy véges Fiery aurát, a nem várt saját aurát és az idegen Enrage-et.

Az 1011 alap-, 51 natív és 51 fókuszáltan instrumentált natív sanitizeres eset sikeres, azonos 1884 forrással. A régi termékkód változatlan, két új belső fájl és natív kontrollok kerültek mellé. A komponens még nincs a futásvezérlőbe kötve; nem teljes NPC-sebzésmodell vagy kihúzási engedély.

**Új, méréssel azonosított nyitott korlát:** haste felrakás/levétel után a natív 2000 ms-os mező 1999,9998779 lehet, amit a core 1999-re alakít, miközben a sebzéscache még a korábbi alaphoz tartozik. Ezt a termékkód továbbra is elutasítja. A mesterséges negatív teszt végén natív API-val állítjuk vissza a tesztbemenetet; a természetes haste-lejárat/cache-eltérés támogatása külön megoldandó feladat, nem kész javítás. A sikertelen négyelemű próba és a pontos natív diagnózis megmaradt.

## Ellenőrzött aktuális fegyversebzés és Enrage-referencia

Elkészült az aktuális natív mainhand sebzés külön megfigyelése a teljes százalékos módosítóval és anélkül, a tényleges támadási idővel együtt. Az eredménynek egyeznie kell a natív sebzésmezőkkel; hibás számértéknél vagy elavult mezőnél nincs minősített bemenet. A megfigyelés nem változtat HP-t, manát, támadási időzítőt vagy sebzésmezőt.

Az eredeti normal/heroic SmartAI tényleges Enrage-je igazolta a szintfüggő fizikai szorzót és a 2000-ről 1538 ms-ra rövidülő visszaállási időt; a külön tűzsebzési rész 200 maradt. Mind az 1011 alap-, 51 natív és 51 kiválasztott natív sanitizeres teszt sikeres, azonos 1882 forrással. A régi termékkód az új API eltávolítása után bájtra változatlan. Az első fordítás hiányzó hatodik natív paraméterét javítottam, a sikertelen bizonyíték megmaradt.

Ez még aktuális állapotadat: a jövőbeli Enrage/Sunder/proc hatások becslési összerakása és a futásvezérlőbe kötés hátravan. A korábbi dungeon-/modellbizonyítékok történeti határa megmarad; ez a külön adatkiolvasó új húzást nem engedélyez.

## Ellenőrzött Metalworker-eseménybemenet

Elkészült a külön aktuális eseményleírás a Sunder ismétlődő castjához, az egyszeri, health-triggerelt Enrage-hez és a kapcsolt Talk sorhoz. A meglévő általános cast-megfigyelő szigorú marad; a közös soronkénti ellenőrzés forrását külön összevetettük. A négy célzott normal/heroic kontroll és az 1011 alapteszt sikeres: 2 másodperces első Sunder, 7 másodperces ismétlés, 30 másodpercre öt lehetőség felső korlátja, 30%-os egészre alakított HP-küszöb, valamint a tényleges Enrage után jelzett egyszeri állapot.

Az első próbában két heroic eset elbukott, mert az új megfigyelő a heroic stattemplate üres AIName mezőjét kérte számon. A javítás a core AI-választójával azonos GetAIName lekérést használja; a template-adatok változatlanok, a sikertelen bizonyíték megmarad. A teljes 51-es natív, 51-es natív sanitizeres és a friss dungeonregresszió is sikeres. A négy bizonyíték azonos 1882 C++-, header- és SQL-forráshoz tartozik; a friss dungeonpróba a közös cast-segédfüggvény mellett is saját őrharcot és rendezett továbbhaladást igazol.

Ez base-eseményadat, nem teljes NPC-workload, eseményjogosultság, jövőbeli Enrage-sebzés/haste vagy támadási engedély. A futásvezérlő még nem használja.

## Ellenőrzött aktuális procforrás-bemenet

Elkészült egy külön, csak olvasó bemenet az NPC saját, egyszerű proc-aurájához és a futó szerver összesített proc-szabályához. Korlátos aktuális forrásellenőrzéssel másolja az esemény-/spell-/fázis-/hitmaszkokat, chance/PPM- és konfigurált cooldown-adatokat. A hiányzó, idegen casterű, véges élettartamú vagy más típusú aura nem kap minősített bemenetet. A natív kontrollok az adatmásolást és a megfigyelés mellékhatás-mentességét is ellenőrzik.

Az 1011 alapteszt, a teljes 51-es natív és az 51-es natív sanitizeres ellenőrzés is sikeres, azonos 1882 C++-, header- és SQL-forrással. A meglévő termékkód a külön új típus és függvény eltávolítása után bájtra azonos az a54cb46 változattal. A korábbi gameplay-/modellbizonyítékok megtartják történeti forráskörüket; ebben a lépésben a natív adatkiolvasó minősítése folyik. Ez konfigurált aktuális szabályadat, nem tényleges eseményjogosultság, élő cooldown-állapot, jövőbeli proc-szám, teljes forráslefedettség, kapacitás vagy támadási engedély. A futásvezérlő még nem használja.

## Ellenőrzött natív Sunder Armor referencia

Az eredeti Metalworker normal/heroic SmartAI-ja önállóan felrakta a Sunder mind az öt stackjét az előkészített játékosra. A két célzott próba sikeres: a nulla–öt stack minden állapotában a tényleges játékospáncél és esetenként 24 aktuális sebzéscsökkentési összehasonlítás egyezik a natív core-ral. A teszt nem ad NPC-castot, stackeket, támadási időzítést vagy sebzést; a kezdeti aggró, a célpont helye/szintje/életereje és a 20 000-es natív alappáncél kifejezett tesztbemenet.

A 1011 alapteszt és a két célzott, összesen 71,440 másodperces próba sikeres. A teljes 51-es natív sorozat és az 51-es natív sanitizeres ellenőrzés is sikeres. A három új bizonyíték azonos 1882 C++-, header- és SQL-forráshoz tartozik. A termékkód ebben a lépésben változatlan; a korábbi 5f67c5c gameplay-/AI-bizonyítékok az egy ismert, általuk nem futtatott natív tesztfájl eltérésével maradnak meg. Jövőbeli kapacitást vagy új forge-kihúzást ez még nem engedélyez.

## Ellenőrzött fő-Guardian követési javítás

A közös PetFollow a GetPet lekérés miatt nem csinált semmit az eredeti vízelementállal. Ezt az eredeti 70907→510 Guardianen végrehajtott kontroll kilenc tényleges parancs-/mozgásállapot-eltéréssel kimutatta. A javítás a fő GetGuardianPet lekérést használja, és a tényleges Pet sorba tett varázslatának törlését a Pet típusra tartja meg.

**A korábban elbukó natív kontroll most sikeres, az 1011 alapteszt is sikeres.** A régi maradj/támadj/forced-spell állapot törlődik, natív FOLLOW mozgási generátor és visszatérési parancs jön létre, a védekező állás és a bot vezérlési jogosultsága megmarad. Tényleges megérkezést ez a kontroll nem mér. A teljes 49-es natív regresszió, az új sanitizeres 130-as AI-sorozat, a 49-es natív sanitizeres ellenőrzés és az új World-próba is sikeres. Mind az öt bizonyíték ugyanahhoz az aktuális 1882 C++-, header- és SQL-forráshoz tartozik. Ez a fő Guardian parancsát igazolja; a további megidézett lények és a tényleges megérkezés külön lefedést igényel. A korábbi egyszeri műhely előtti harc oka továbbra sincs bizonyítva.

## Ellenőrzött új pet-AI javítás

A saját futás harcon kívüli parancsszűrője korábban a meglévő petállás-beállítást is blokkolta. A célzott teszt ezt kimutatta; a javítás csak a tényleges SetPetStanceAction passzív/defenzív (0/1) beállítását engedi. A pet-támadás, az agresszív/hibás konfiguráció, a névvel utánzott művelet és a halott bot esete továbbra is tiltott.

**1011 alapteszt, 48 natív teszt és 130 célzott sanitizeres modell-/AI-teszt sikeres.** Az eredeti 70907→510 Guardian kezdetben valóban agresszív, a meglévő botparancs védekezőre és passzívra is átállítja, a vezérlési jogosultság megőrzésével. Ez kifejezett izolált idézési tesztbemenet; botcastot, cooldown-/élettartam-/petkapacitást nem igazol. A natív sanitizeres 48-as sorozat és az új teljes World-próba is sikeres (213,423 másodperc): a saját őrharc 15,810 másodperc, majd öt túlélő együtt, harcon kívül megáll az eredeti Weaponsmith 125907 előtt. Új forge-kihúzás nem történt. A 130-as bizonyíték az azóta kizárólag módosított, általa nem futtatott natív tesztfájl ismert eltérésével érvényes.

A korábbi egyszeri műhely előtti harc oka nincs bizonyítva. Ezt a javítást ezért nem nevezzük a korábbi harc igazolt megoldásának. A Guardian követési parancsának külön vizsgálata és a teljes petvezérlés még hátravan.

## Legfrissebb ellenőrzés és nyitott hiba

A tűzsebzési változat 1010 alap-, 47 natív, 129 célzott sanitizeres modell-/AI- és 47 célzott natív sanitizeres tesztet teljesített. Külön típus jelöli az aktuális tűzsebzési bónuszszakaszt; ez még nem procgyakoriság, jövőbeli kapacitás vagy kihúzási engedély. Az eredeti Enrage mellett a proc 200-as bónuszszakasza megmarad; az eredeti Shield Wall mellett a natív százalékos lebegőpontos számítás és egészre alakítás találatonként 79-et eredményez, tényleges életerővesztéssel ellenőrizve.

**Az új World-ismétlés sikertelen:** az első őrpárharc sikerült, de a következő közös megállás előtt váratlan harc jelent meg. Először egy 510-es entryjű megidézett lény lett harcban, majd az ötödik játékos és az eredeti Metalworker 125894. Az összes bot életben maradt. A korábbi sikeres továbbhaladási bizonyíték megmarad, de nem állítjuk, hogy ez a legújabb ismétlés sikeres. A tűzsebzési új megfigyelő még nincs bekötve a futásvezérlőbe; az ok nincs megállapítva. A kibővített, csak olvasó nyomkövetéssel két további World-ismétlés sikeres lett (300,281 és 210,441 másodperc), a petek védekező állásban maradtak, új harc nélkül. A korábbi ok ettől még nincs megoldva; a sikertelen bizonyíték nyitott hibaként megmarad. Az aktuális 1010 alapteszt és mindkét World-próba forrásazonos; a 47/129/47 kiválasztott adapterpróbánál kizárólag az általuk nem futtatott World-teszt naplózó fájlja tér el.

## Mi van készen, és mi részleges?

| Terület | Elkészült és ellenőrzött | Még szükséges |
|---|---|---|
| Statisztika | Dungeon-/raid-/mapállapot bekötése a periodikus Playerbots-statisztikába | Teljes futási és teljesítményelfogadás |
| Szerepek, közös AI | 5/10/25 fős szerepkiosztás; több közös MT/OT-, célpont-, heal-, mozgás-, pihenés- és AoE-javítás | Minden régi választó és mechanika teljes bot-only/emberes lefedettsége |
| Support | Natív MD/Tricks tankra; Infest→Divine Guardian; DSac/DG-átirányítási kontrollok; Mana Tide és Innervate részfolyamatok | Teljes képességlefedettség, több szereplős beosztás, rotációk, helyettesítés és minden raidmechanika |
| Szervezés, tulajdon | Tartós futás/foglalás, natív ötfős group/LFG, proposal, érkezés, visszavonható vezérlés | Pozitív automatikus jelöltkapacitás/csapatlefedettség, teljes restart-/bind-/útvonalfolyamat |
| Saját dungeonharc és továbbhaladás | Normal UK eredeti őrpár: saját kontaktus, rendes AI-harc, két őrhalál, öt túlélő; utána saját, rendezett első emeleti továbbhaladás és megállás | A következő trash-csoport tényleges harca, forge-események, bossok, teljes normal és heroic pilot |
| Ellátás és helyreállás | Natív evés/ivás, készlet/trade; korábban ellenőrzött halál-visszatérési részfolyamatok | A friss közös talajút-változás halál–temető–visszafutás regressziója is sikeres; teljes wipe/restart elfogadás még kell |
| Lezárás | Korábban öt natív visszatérés, csoportbontás, DB előtti/utáni ellenőrzés és claim release; hibainjektálási kontrollok | Az aktuális változat lezárási regressziója is sikeres; teljes önálló clearhez kapcsolás és minden támogatott tartalom elfogadása |
| Random normal/heroic | Random kérésépítés és discovery→planner→beadás kódút részletei | Tényleges automatikus indulás és teljes RDF-pool lefedettség |
| 10/25 raid | Szerepkiosztási alapok, meglévő raid-AI-k feltérképezése és közös részfolyamatok | Saját szervezés, belépés, végrehajtható profilok, stratégiák, mechanikák és teljes clear |

## A mostani javítás lényege

- A hosszú natív lépcsős szakasz hamis elutasítása rövid, legfeljebb egyyardos natív talaj-/mászhatósági részellenőrzéssel javul. A teljes útvonal, rálátás, ütközés és hosszkorlát megmarad; legfeljebb 128 részellenőrzés történhet.
- A saját futás parancsszűrője engedi a meglévő, típusosan azonosított DropTarget takarítást élő, harcon kívüli boton. A bot visszatér a harcon kívüli AI-ba, miközben megőrzi a foglalását és vezérlési jogosultságát.
- Ha nincs megőrzött útvonalrekord, az aktuálisan birtokolt csapat a nyitóőrök igazolt legyőzése után, a natív 4–6. forgócél valamelyikéhez vezető friss, teljes és jelenleg szabad első emeleti útvonalból új mozgási folytatást kap.
- A készenléti generáció és minden csoport-/vezérlési forrás ellenőrzése megmarad. A régi feladat lejár; az új terv új jogosultságot kap. Ez nem tartós szerver-újraindítási helyreállítás.
- Másolt diagnosztika mutatja a megőrzött célt, a friss folytatás létrehozását, a feladat jelenlétét, határidejét és végrehajthatóságát.

A korábbi nyitóharc-javítások és a Second Wind lehetséges gyógyulását is tartalmazó 38,020 másodperces kezdeti becslés megmaradnak. A mostani mért harc 13,934 másodperc; ez egyetlen ellenőrzött normal összeállítás, általános DPS/HPS-kalibráció vagy jövőbeli túlélési garancia nélkül.

## Friss ellenőrzések

Az a71f6ca korábbi, kizárólag natív tesztfájlt módosító procvizsgálata: **1010 alapteszt, 43 natív és 43 kiválasztott natív sanitizeres teszt sikeres**, azonos 1882 C++-, header- és SQL-forrással. Az a71f6ca termékkódja a 803f3ff-hez képest változatlan. Az alábbi hét gameplay-/modellbizonyíték a 803f3ff ellenőrzőponthoz tartozik; az egy ismert, nem végrehajtott natív tesztfájl-különbséget külön rögzítettük.

| Ellenőrzés | A 803f3ff eredménye |
|---|---|
| Alaptesztek | 1010 sikeres a 803f3ff változaton |
| Saját normal UK-nyitóharc és rendezett forgó-előtérig továbbhaladás | 1 sikeres, 206,694 másodperces teljes natív folyamat |
| Eredeti adatos natív regresszió | 41 sikeres a 803f3ff változaton |
| Célzott natív sanitizeres regresszió | 41 sikeres a 803f3ff változaton |
| Célzott sanitizeres modell-/AI-regresszió | 129 sikeres a 803f3ff változaton |
| RDF-lezárási regresszió | 1 sikeres; öt natív kilépés, DB-ellenőrzött csoportbontás, öt felszabadított foglalás |
| Külön halál–temető–visszafutás regresszió | 1 sikeres; automatikus spirit release, saját visszafutás és eredeti instance |

A 803f3ff mind a hét bizonyítéka ugyanahhoz az akkori 1882 C++-, header- és SQL-fájlhoz tartozik. A lezárás tartós állapota 14, revíziója 59; öt foglalás felszabadult. A külön holttest-visszatérés 122,464 másodperces natív várakozás után, megfigyelői spirit release, portálhoz helyezés és kiadói engedély nélkül teljesült. A boss/Finish állapot a lezárási próbában, a halál a visszatérési próbában tesztbemenet.

Az eredeti adatos Sunder/Enrage, Cleave/stun/disarm spell- és aurareferenciák is ellenőrzöttek. Tényleges forge-NPC-harcot ezek még nem igazolnak. A Fiery Weapon proc natív kiváltása és alaphelyzeti sebzése most már ellenőrzött; a módosítókkal való lefedettsége és a becslési integráció még hátravan.

**Korábbi komponensmérés:** öt perc, 30 000 páros hívás, azonos statikus csapat. Az adatgyűjtő Debug-átlaga 1,047→1,247 ms, a p95 1,437→1,653 ms; az átlagos páros többlet 0,200 ms. Ez közös helperkódot használó collector-összehasonlítás, World-/AI-tick nélkül, a b5946da ellenőrzőponthoz tartozik. A mostani folytatási változás és az egész fejlesztés teljesítményelfogadása nyitott.

A sanitizeres bizonyítékok célzott modul-/tesztfordításokra vonatkoznak; a teljes core nincs sanitizerrel ellenőrizve. A sikeres forgó-előtéri próba saját privát szolgáltatásai leálltak. A három World- és a két natív adatbázisos próba saját privát szolgáltatásai is leálltak; nincs éles SQL-módosítás vagy telepítés. A részletes előzmények a cooperative-pve-validation.json, cooperative-pve-provenance.json, cooperative-pve.md és a helyi bizonyítékok részei.

## Mi van még hátra?

1. **Teljes UK-pilot:** következő trash-csoportok, mozgó patrolok és natív segítséghívás; Sunder Armor/Enrage és Fiery Weapon becslési integráció, Cleave/stun/disarm; forge-események; valamennyi boss; normal és heroic teljes útvonal, wipe és újrapróbálás.
2. **Általános harci kapacitás:** további tank/healer/DPS kasztok és összeállítások, teljes rotáció és valódi harci kalibrálás, erőforrások és mechanikai munkakörök. A mostani három-Frost-mage kezdeti becslés részhalmaz.
3. **Teljes automatikus random szervezés:** jelöltkapacitás és pontos csapat-/tartalomlefedettség; aktuális gear/build, nehézség, bind/lockout; tényleges pozitív natív beadási ág.
4. **A teljes 16 dungeon és 9 raid végrehajtása:** route-ok, mechanikák, események, readiness és completion, 10/25 fős helyes szerepek és beosztások.
5. **Teljes közös AI- és supportlefedettség:** minden vállalt képesség és mechanika bot-only és emberes csapatban, saját futáson kívül is; több szereplős cooldown-rotáció, helyettesítés, megszakítás és helyreállás.
6. **Tartósság és elfogadás:** teljes restart-/crash-/wipe-/bind-helyzetek, vegyes emberes csapatok, nagyobb botlétszám és teljesítményelfogadás. A korábbi komponensmérések nem a teljes fejlesztés teljesítményelfogadásai.
7. **Integráció és kiadás:** az egész összetartozó fejlesztés elkészülte és ellenőrzése után, a felhasználói elfogadás és a közös kiadási szabályok szerint. Jelenleg feature ág; nincs PR, merge, Release vagy éles telepítés.

**Mind a 25 tartalomprofil továbbra is Declared.** A végrehajtható route-/mechanika-listák, readiness policy-k és completion definíciók még nincsenek teljes profilokba integrálva. Az autonóm funkció alapértelmezésben ki van kapcsolva. A párosított core nyers SQL-mező igazítási problémája külön nyitott tétel; a célzott sanitizeres siker nem core-javítás.

Az eredeti feladatból nem hagytunk el vállalt területet. A jelenlegi készültség részleges; a következő konkrét fejlesztési pont az eredeti UK forge-trash csoport natív minősítése és saját harci végrehajtása.
