# Playerbots — aktuális fejlesztési riport

Frissítve 2027-01-01 13:46 UTC

## A 157. változat és a folytatás helye

Normál és heroic jégsírnál az AI maga választotta ki a mentést, majd a Frostboltot. A fogoly mindkét próbában kiszabadult. A szerver általános frissítési ciklusa helyett a teszt hívta az AI döntéseit.

A részleges felszereléssel és talentekkel futtatott onyxiai próbában mindkét raidméretnél két mágus halt meg. A tankkal azonos helyen, az őr előtt álltak. Mind a négyen nulla tényleges gyógyítást kaptak. A végzetes sebzés 10 főnél a 20203, 25 főnél a 15284 képességből jött. A próba csak a tank gyógyítását kérte. A következő vizsgálat a távolsági szerepek helyezkedése és a tartalék gyógyítás.

A 125948 sárkány eredeti támadási idejét és az egy, illetve két átfedő Rage lejárata utáni állapotot ellenőriztük. Az első külön futásból hiányoztak a járőrútvonalak. Az eredeti UK94 adatkészlettel mind a négy célzott eset átment. A szervernaplóban látott két átfedő, majd egy újabb gyorsítás együttes visszajátszása még hátravan. A mért ponton a hátralökés végpontjának magassága hibás volt. A 77 vizsgált helyzetből egyik sem teljesítette a teljes egyenes útvonal feltételeit. Új teljes szerverfutás még nem történt.

A 157. változaton 1627 alapteszt és 58 Python-teszt teljesült. A raidteszt a tagok halálát is rögzíti, az őr legyőzése továbbra is nyitott feladat.

## Új szervereredmény és a hosszabb raidpróba

Normál Utgarde Keepben 10 harc során 12 ellenfél esett el a műhelyben, köztük mindhárom Forge Master. Mind az öt bot áthaladt a lépcsőn. Az újratervezés tényleges aktiválódására nem volt külön bizonyíték. A teremben a 125953 és 125949 sárkány, valamint az 1971381, 1971384 és 1971385 kísérő halálát is rögzítette a szerver. Az utolsónál a tank és a három mágus három yarddal arrébb állt, majd a csapat 6270 ms alatt legyőzte az ellenfelet. A 125948 sárkánynál 151 egymást követő, azonos helyzetű mintát kaptunk. A sebzésbecslés hiánya miatt a próba itt véget ért. Keleseth még hátravan.

A jégsírra indított AI-akció normál fokozaton 3, heroicon 5 találattal törte össze az eredeti idézett célpontot. A fogoly mindkét esetben életben maradt, a 48400 aura megszűnt. A teszt közvetlenül indította az akciót, 20 000 kezdő manával.

Onyxiánál a második sortűz utáni folytatásban a 10 fős csapat 14,8 másodperc, a 25 fős 6,8 másodperc után veszített el egy tagot. A tank életben volt, az őr mindkét esetben életben maradt. A teszt a halált is rögzített eredményként fogadja el. A résztvevők felszerelése és talentjei hiányosak, a tesztben a papok csak a tankot gyógyították. A teljes karakterfrissítés hiánya a manaregenerációt és az automatikus ütéseket is érinti.

A 156. fordításon 34 tesztcsoportban 1945 futás, 1904 különböző C++-teszteset teljesült. A korábbi 1898 eset mind szerepelt. A játékmeneti célokat az egyes harcok eredménye alapján értékeljük.

## Tankcsere, jégsír és a műhely első harcai

A 154. próbában 10 és 25 fős csapatban is a mágus saját AI-ja választotta ki a tank ellenfelét. Üres célponttal, harcon kívül indult, a szokásos DPS assist váltotta harci módba, majd ugyanarra az őrre kétszer lőtt Frostboltot. A teszt adta a csapatot, a felszerelést és a futás jogosultságait. A tank és a pap döntéseit külön harci üzemmódban mértük. Az 1627 alapteszt, hat célzott tesztcsoport és 58 Python-teszt sikeres volt.

Tankcsere közben változhat az új tank munkamenete. Ha emiatt bizonytalan a csoporton belüli áldozat szerepe, a vadász és a rogue kivár, mielőtt visszairányítaná az ellenfelet a korábbi tankra. A Misdirection és a Tricks of the Trade próbája is átment. Az igazoltan sebző vagy gyógyító társ megmentése továbbra is lehetséges.

Keleseth jégsírjánál a saját futásban részt vevő mágus a célváltás után a vízelementál idézése előtt folytathatja a mentést Frostbolttal. A két döntési próba átment. A jégsír tényleges sebzésére ez még nem bizonyíték.

A 152. szerverpróbán egy lejárt dobási kísérlet után továbbment a csapat a 241,991 / −58,8893 pontra. Innen a 125906 és 125894 páros 15,523 másodperc, a 125907 és 125900 páros 8,856 másodperc, a 125908 pedig 6,265 másodperc alatt esett el az első találattól számítva. A 153. változattól a rögzített úticélt is újra ellenőrizzük. A fenti mérés a korábbi változathoz tartozik.

## A műhely első járőre és az onyxiai őr

A 150. szerverpróbán a csapat túllépett a két korábbi sikeres dobás helyén. A tank a 244,489 / −58,3622 ponton maradt. Több mint négy perc és 451 helyben maradó minta után leállítottuk a próbát. A módosított útvonal a negyedik célnál megállítja a következő lépést, ha az első járőr még él. A tanknak álló helyzetből kell dobnia. A haladáshoz ellenőrizzük az ellenfél újraéledési idejét is.

A korábbi lépcsőházi elakadás öt mért helyzetéből négyhez találtunk rövid járható utat mindkét Keleseth-megállónál. Az ötödik karakter már a célnál volt. Ez útvonalpróba, a teljes csapat áthaladása még igazolásra vár.

Onyxiánál a 151. változatban a tank mindkét méretben kétszer választotta a Shield Slamet. A 152. próbában a saját futáshoz rendelt mágus üres célponttal indult. A tank egyetlen harcoló ellenfelét találta meg, a pap a tankot gyógyította, és mindkét méret eljutott a második sortűzig. A teszt állította be a harci üzemmódot. Előre kiválasztott célponttal mindkét méretben a helyezkedés nyert az azonos prioritású lövéssel szemben.

## Hat jelentkezőből öt és a harci döntések

A normál RDF-próba hat botból választott ötöt. Tank nélkül az első ötöt elutasította. Egy kiválasztott mágus kihagyásakor a tartalék bekerülhetett a csapatba. Az eredeti öt Drak'Tharon Keepbe lépett, a hatodik Dalaranban maradt. A jelentkezéshez továbbra is a teszt engedélyezte a tartalmat és az ismeretlen kapacitást. A korábbi vegyes heroic próba Ahn'kahetben is sikerült AI nélküli pap és négy bot részvételével.

A támogató AI már közvetlenül az Innervate előtt ellenőrzi a gyógyító manáját és a Mana Tide lefedettségét. Az eredeti és a közben letett totemet vizsgáló eset is átment. Az Onyxia előtti őrnél a főtank mindkét raidméretben kétszer indította el a Shield Slamet a regisztrált AI-akcióval. Tíz főnél az elsőhöz 31,3 rage állt rendelkezésre. A próbában közvetlenül hívtuk az akciót.

Utgarde Keepben a nyitáshoz a tervező már együtt is cserélhet gyógyítót és mágust. Az útvonalpróba eljutott a műhely utáni lépcsőig. Ott 148 mintában, 154 másodpercen át egyetlen karakter sem mozdult. A szerverpróbát leállítottuk, ezért a 1971385-ös ellenfélig való eljutást ebben a futásban nem sikerült ellenőrizni.

27 jegyzőkönyvben 1898 különböző C++-teszt 1925 futása és 56 Python-teszt sikerült. Az automatikus teljes dungeon- és raidfutások még nem engedélyezettek.

## A második sortűz és a raid szerepei

Normál Utgarde Keepben az ötbotos keresőcsoport tényleges belépése után a teszt meghívta a botkezelő teljes statisztikáját. A naplóban mindkét szerepszámláló 1/1/3 lett. Az időzítés feltételeit külön egységteszt ellenőrzi.

A 10 és 25 fős Onyxia-próbán eredeti felszerelésben a főtank 28 241 életponttal indult. A második Shield Slam után két Frostbolt is célba ért. A 25 fős mérésben a második Shield Slam hozta vissza az első mágus támadási lehetőségét. A 10 fős mérésben már előtte is támadhatott. A harcot a teszt indította és a tank képességeit is az kérte.

A tervező azonos szerepkörben figyelembe veszi a Guardian Spirit és a Divine Guardian talenttel elérhető Divine Sacrifice eloszlását is. A fenyegetés átadásakor egy ideiglenesen megtámadott sebző már nem lép a tank helyére. Az ICC-próba vegyes módban kilenc botot és egy szimulált emberi tagot, a nagyobbik raidben 25 botot látott.

Utgarde Keepben a gyógyító első varázslatának ideje is számít a nyitáshoz szükséges manánál. A tervező gyorsabb tartalék gyógyítót választhat. A 1971385-ös ellenfél megközelítéséhez a natív térképpróbán 16 lehetséges pozíció maradt. Ez önmagában még nem igazolja az útvonal teljesítését.

25 jegyzőkönyvben 1894 különböző C++-teszt 1919 futása és 55 Python-teszt sikerült. A teljes automatikus indulás és végigjátszás továbbra is nyitott feladat.

## A szerver által kiosztott RDF-szerepek

A statisztika külön jelzi a szerver végleges RDF-szerepeit és a vezérlő saját feladatait. Egyik adat sem ad jogosultságot másik karakter irányítására. A belépés után a bot a rendes időközön kívül is közzéteszi a helyét. A naplózáshoz ugyanannak a friss munkamenetnek és példánynak kell szerepelnie a két mintában.

A heroic Nexusban a négy bot egy tankként és három sebzőként jelent meg, saját vezérlői kiosztás nélkül. A gyógyító szerepét az emberi kapcsolatot szimuláló, AI nélküli pap kapta. A heroic Gundrakban öt botnál mindkét számláló 1/1/3 lett. A próbában közvetlenül hívtuk a statisztikát.

Az Onyxia előtti őrnél a második Shield Slam mindkét méretben sikerült, a második sortűz előtt viszont érvénytelenné vált egy állapotellenőrzés. A pontos okot a korábbi napló nem rögzítette.

Az utgarde-i futásban az első két sárkány és az első kísérő halálos találata szerepel a tank naplójában. A második sárkánynál 8862 ms telt el az első érintkezéstől. A 1971384-es idomárral is megkezdődött a harc, az utolsó találat hiányzik a fájlból. Ezután a csapat a 1971385-ös ellenfélnél rálátásra várt. 148 változatlan minta és 154 másodperc után leállítottuk a próbát. A 137-es kilépés sikertelen útvonalpróba.

## Belépés, mozgás és tartalék gyógyító

Normál Azjol-Nerubban, a The Culling of Stratholme normál változatában és heroic Utgarde Keepben öt friss botminta alapján egy tank, egy gyógyító és három sebző jelent meg a naplóban. A teszt a modul saját statisztikai kiírását hívta meg. Az időzítőt külön kell igazolni. Az utgarde-i nyitó páros életerejét és a varázslatok erőforrásigényét már a modul saját megfigyelője méri a tesztben is. A belépés továbbra is előkészített engedélyt kapott.

A visszazárás során a mozgó botot már a jóváhagyott útján ellenőrizzük. A natív próbán 30 mozgás közbeni ellenőrzés után a mágus célba ért. Idegen mozgásra ez az engedély nem vonatkozik.

Az Onyxia előtti őrnél a kiosztás már a némítást és a célpont segíthetőségét is ellenőrzi. Az eredeti újratöltési ellenőrzés megmaradt. Az első 10 fős futásban nem kellett gyógyítani. Az ismétlésben a második pap 10 fős módban 1905, 25 fősben 2174 életpontot gyógyított egyetlen Flash Heallel. A teszt állította be az első pap akadályoztatását.

26 jegyzőkönyvben 1888 különböző C++-teszt 1915 futása és 53 Python-teszt sikerült.

## Ötbotos csapatválasztás és vegyes jelentkezés

Az elkülönített szerver öt felszerelt 80-as botját a modul saját keresője találta meg. A tervező választotta ki a vezetőt és osztotta ki a tank, a gyógyító és a három sebző szerepét. A normál kereső 14 közös célból a 202-es, a heroic 12 közös célból a 242-es dungeont sorsolta. Mindkét csapat a megfelelő nehézségű Utgarde Keepbe érkezett. A bejutás 12 610 és 13 796 ms volt.

A teszt adta a karaktereket, a kért módot, a még csak deklarált tartalmak jóváhagyását és az ismeretlen kapacitás vagy mechanika értékelését. E nélkül a tervező mindkét esetben megtagadta az indulást. A mérés az öt megfelelő jelöltből történő kiválasztást és a bejutást igazolja. A nagyobb jelöltkészlet, az automatikus időzítés és a teljes út külön feladat.

A vegyes heroic próbában a botkezelő már a saját nyilvántartásából vette észre az AI nélküli pap jelentkezését. Az ajánlat elkészültekor törölte az igényt. Négy bot válaszolt, az ötödik választ a teszt küldte. Mind az öten beléptek Drak'Tharon Keepbe, majd visszatértek. A próba a pap regisztrációjára átmenetileg kivette a közös tesztfiókot a botfiókok listájából, még a jelentkezés előtt visszaállította. Külső kliens nem csatlakozott.

## Mozgás és sebzés

Onyxia 10 és 25 fős módjában a bot a regisztrált kitérési művelettel 725 ms alatt 9 yardra jutott a kliensnek jelölt célponttól. A Fireballból 2275 ms maradt. A teszt ellenőrizte a célpont helyzetét, mozgását és életerejét is. Két karakterrel, előkészített varázslattal és közvetlenül indított művelettel mértünk. Az őr elleni Heroic Throw becsapódását és sebzésüzenetét külön figyeljük. A korábbi egyszeri nulla sebzés oka továbbra is nyitott.

A műhely második elakadásánál a legközelebbi mágus 11,95 yardra állt a 125899-es munkástól. Kizárólag ennél az igazoltan álló ellenfélnél, a natív sugáron legalább 1,5 yarddal kívül, folyamatos távolodással és legalább két yard nyereséggel engedhető a szűk visszaút. A két elakadás nyolc szereplőpozíciójából találtunk útvonalat. A teljes mozgás végrehajtását még ellenőrizni kell.

23 sikeres jegyzőkönyvben 1887 különböző C++-teszt 1910 futása és 49 Python-teszt sikerült.

## Ötbotos normal és heroic belépés, vegyes heroic csapat

Öt felszerelt 80-as bot a modul saját vezérlőjén keresztül jelentkezett. A szerver 12 közösen elérhető célból Utgarde Keepet választotta. Mind az öt bot a 574-es térkép 1-es heroic példányába érkezett. Az összeállítást és a tartalomra vonatkozó alkalmassági döntést a teszt adta meg. A próba a belépés után leállította a vezérlőt, majd lebontotta a csapatot.

A vegyes próbában a szerver külön jelentkezésekből állította össze a csapatot. Négy bot a saját műveleteivel válaszolt. Az AI nélküli pap kliensüzeneteit és a jelentkezés alapján a keresleti lista feltöltését a teszt végezte. Mind az öten beléptek a heroic Gundrakba, majd külön visszatértek az eredeti helyükre. Nem csatlakozott külső kliens.

Az első heroic kérésnél a naplózás ideje alatt elévült a felmérés. A vezérlő első elküldés előtt újra egyezteti a szerepet, a vezetőt és a szerepegyeztetés azonosítóját. Az összes tag állapotát és jogosultságát továbbra is ellenőrzi. Az előzetes bejáratvizsgálat kihagyja azokat a célokat, amelyeket a natív kereső szint, tárgy, felszereltség vagy küldetés miatt kizár. Az első módosított normal próba négy válasz után elérte a teszt 30 másodperces határát. Azonos programmal és időkorláttal az ismétlés 10 622 ms alatt sikerült. A szerver 14 közös célból a Violet Holdot választotta, mind az öt bot ugyanabba a normál példányba érkezett.

## Utgarde Keep és Onyxia

A műhelyben 227 másodperces várakozásnál állítottuk le a futást. A tank nem látta a 125899-es munkást, a társai a következő mesterhez mérve előtte álltak. Mind a négy rögzített pozícióból sikerült a tankhoz közeledő, a munkástól távolodó útvonalat ellenőrizni a natív térképen.

Onyxia 10 és 25 fős módjában a bot a kliensnek jelölt célpont körüli 8 yardos határon is érzékelte a Fireballt. A 18392 és 68926 változatot az eredeti szervervarázslat adta. Két tesztkarakterrel, előkészített harccal és célponttal mértünk. A teljes raid és a kitérés végrehajtása további ellenőrzést igényel.

23 sikeres jegyzőkönyvben 1885 különböző C++-teszt 1908 futása és 49 Python-teszt sikerült. Az Onyxia előtti őr tízfős próbájának első futása nulla sebzést és fenyegetést mért sikeres induló dobás után. A változatlan ismétlés átment. Az első eltérés oka nyitott.

## Heroic RDF felszerelt jelentkezővel

Az elkülönített szerver egy 80-as pap gyógyítói jelentkezése mellé elfogadta a 80-as mágusbot sebző jelentkezését. Mindketten a 262-es random heroic kategóriában maradtak. A napló egészre vágott átlagos tárgyszintje 199 és 200, a közös 574-es térkép követelménye 180. A próba a pap munkamenetét ideiglenesen emberinek jelölte, a kérés listáját a ténylegesen kiválasztott kategóriából töltötte fel. A bot a saját LFG műveletét használta. Kilépéskor a kérés megszűnését is ellenőriztük. Teljes ötfős párosítás, belépés és harc külön szükséges.

Az első futásnál a tesztadatbázis 180 másodperc alatt nem indult el. Az ismétlésben 202 091 ms alatt válaszolt. A tesztkeret legfeljebb 600 másodpercig vár, a játékidőt külön méri.

## Ötfős csapatválasztás, sárkányterem és ICC

Ha az első ötösnél a mágusok külön-külön két varázslatra képesek, a gyorsabb mágusnak még szüksége lehet egy harmadikra a lassabb társ első találatáig. Igazolt manahiánynál az azonos feltételeket teljesítő másik felállás is szóba kerülhet. A csere csak akkor élvez elsőbbséget, ha a teljes első varázslási ciklus finanszírozható. Ez a döntés önmagában nem engedélyez automatikus indulást.

Az 1971384-es kísérő látható volt a korábbi szerverpróba végpontjáról, az 1971385-ös takarásban maradt. A helyben indított dobás előtt külön vizsgáljuk a játékosok veszélyzónáit és az ellenfél útján a segítséghívás távolságát. A legkisebb mért távolság 10,091 yard volt a 10 yardos határ mellett. A naplóelemző a tank harci csomagjaiban azonosítja a csapattagok halálos találatait.

A Lady Deathwhisper próbákban az eredeti Shade négy nehézségi változatban a kijelölt célpont és a távolság szerint váltott. A Dominate Mind három érintett változatban a megfelelő irányítóhoz kötődött, majd megszűnt. A teszt adta meg az induló célpontot és idézést, illetve felhelyezte az aurát.

22 jegyzőkönyvben 1879 különböző C++-teszt 1902 futása és 49 Python-teszt sikerült.

## Vegyes RDF, Power Infusion és Lady Deathwhisper

A felajánlkozó bot a normál és heroic Wrath kategórián belül olyan célpontot keres, ahová a csoport minden tagja beléphet a szerver nyilvántartott korlátozásai szerint. Pótláskor a már kijelölt dungeont ellenőrzi. Az eredeti kategória megmarad, a végleges párosítást a szerver végzi. A natív teszt lefed egy csak páronként egyező felállást, az újra szabaddá váló közös célpontot és a túl alacsony felszerelés miatti heroic kizárást.

A pap kivárja az érvényes beosztást a Power Infusion használatával. A 132. változat nyolc korábbi tesztje még az első csoportfrissítés előtt várt sikeres használatot, egy új teszt pedig a 250 ms-os frissítési időn belül próbálkozott. Ezekben külön ellenőrizzük a várakozást és a friss beosztás melletti döntést.

Lady Deathwhispernél a Shade elől menekülő, tankoló vagy a szükséges varázslat használatában akadályozott bot kiesik a Dominate Mind célpontjainak kontrolljára kijelölhető szereplők közül. Az ember által már elkezdett kontrollt figyelembe vesszük. A natív raidharc még hátravan.

21 jegyzőkönyvben 1875 különböző C++-teszt 1898 futása és 47 Python-teszt sikerült.

## A 130. változat elkülönített szerverpróbája

A csapat legyőzte mindhárom Forge Mastert. A 125906-os járőrrel együtt a 125894-es munkás is harcba lépett. Az első mesterhez a tank gyalog közelített, ezért ez a harc kimaradt a Heroic Throw időméréséből.

A tank naplója szerint a 125953-as sárkányt Shield Slam ölte meg, az 1971381-es kísérőt az ötödik bot Frostboltja. Az öt bot újragyülekezett. A tank a 336,189 és 162,336 koordinátákon állva kezdte meg a második sárkány elleni harcot. Az első érintkezéstől a negyedik bot halálos Frostboltjáig 9510 ms telt el. A csapat mind az öt tagja továbbment.

Az 1971384-es és 1971385-ös kísérőknél a veszélyzóna ellenőrzése ismételten megállította a csapatot. Több mint 150 másodperc helyben várás után leállítottuk a tesztet. A 137-es kilépésű futás a részlépésekhez szolgáltat adatot. A harc a 68-as RDF-előkészítés után előre felszerelt 80-as csapattal zajlott.

## A második sárkány megközelítése normál Utgarde Keepben

A 130. változat térképi próbáján a 125949-es sárkánynál az útvonalkereső végpontja 1,347 yarddal magasabb volt a tényleges pozíciónál. Az álló ellenfél saját útvonala a tank felé ellenőrizhető. Ezt csak a támadás várható útjának mérésére használjuk. Az eredeti visszavonulás túl közel vitt volna a 125950-es ellenfélhez.

Az első páros legyőzése után, a korábban mért gyülekezési helyről a tank új pozícióba indulhat. A natív próba ellenőrizte a gyógyító és a három mágus útját, rálátását és hatótávját, valamint a következő lépés kiválasztását. A pozíciókat a próba adta meg. A szerverpróba eredményét külön rögzítjük.

Mind a 21 jegyzőkönyv ugyanazt a 2014 C++- és SQL-forrásfájlt igazolja. 1871 különböző C++-teszt 1894 futása és 47 Python-teszt sikerült.

## Emberi RDF-kérés és tiltólista

A 128. változat húsz natív LFG-tesztje átment. Jelentkezés előtt a bot ellenőrzi mindkét fél tiltólistáját. A csoport minden tagja számít, a hiányzó vagy másik karakterhez tartozó lista nem enged jelentkezést erre a kérésre. A teszt közben érkező tiltást, másik megfelelő játékost és nem vezető csoporttag kétirányú tiltását is vizsgálja. Ez az emberi kérésre adott jelentkezést ellenőrzi, a teljesen önálló szervezést külön kell igazolni.

## A heroic Nexus szerverpróbája

A 124. változatban a bot a halál után 122 261 ms elteltével már a külső térképen volt szellemként. Gyalog érte el a 4983-as portált. A szerver a 576-os térkép eredeti, heroic nehézségű 1-es példányába helyezte vissza élve. A normál próbához hasonlóan a csoportot, a belépést és a halált a teszt biztosította, a társak reakcióját késleltette. Ez egyetlen bot önálló visszajutását igazolja, a teljes csoport halála utáni helyreállás külön vizsgálat.

## Marrowgar, Mana Tide és a műhely első járőre

A 124. változatban a Marrowgar tüskéire csak elérhető, szabad sebző botok kapnak beosztást. A tank, a gyógyító, a boss célpontja, a fogoly és a játékos kimarad. A közelharci bot a boss előtti félkört és a Coldflame-et is kerüli. A három új döntési teszt sikerült. Teljes raidharc még szükséges.

A Mana Tide a szerver ütközésvizsgálatával számolt totemhelyről ellenőrzi a várható hatótávot, a már lerakott totemnél annak tényleges helyét használja. Az első fordítás hét tesztje elavult célpontadatokat használt. A javított tesztadatokkal és az eredeti varázslatokkal is sikeres a határérték, az emberi sámán lefedettsége és a költés előtti újraellenőrzés.

A normál műhelyben az első járőr elsőbbséget kap, a tank helyből próbálhat dobni rá az összes feltétel ismételt vizsgálata után. A normál Forge Master sebzésbecslésénél is a fizikai és tűzsebzést befolyásoló hatásokat vizsgáljuk. A második sárkánynál három mérésben a közelítési út végpontja nem felelt meg. A tank rálátott a célpontra, a hátsó szakasz 32 yard volt.

21 jegyzőkönyvben 1871 különböző C++-teszt 1894 futása és 47 Python-teszt sikerült. A járőr új sorrendjét külön szerverpróbán kell igazolni.

## A normál Nexus szerverpróbája

A 122. változat öt botjából a harmadik 127 736 ms után már szellemként volt a külső térképen. Saját mozgással, a 4983-as portálon át, élve visszajutott az eredeti 1-es példányba. Az induló csoportot, a belépést és a halálos esést a próbakeret biztosította, a társak reakcióját késleltette.

## Utgarde Keep – a csapat túljutott az első sárkánypáron

A 120. szerverpróba végén mind az öt bot életben volt. Az RDF-jelentkezés 68-as normál kategóriában történt, a harcokhoz előkészített 80-as összehasonlító karakterekkel. Tíz műhelyharcban tizenkét eredeti ellenfél halt meg, mindhárom Forge Masterrel együtt. Nyolc harcnál sikerült a tervet és a tényleges ellenfeleket egyértelműen összekapcsolni.

Az első harcban a tervezett 125907 és 125900 mellett a 125906-os járőr is csatlakozott. A 156 176 ms-nál rögzített minta már a tankot jelöli ellenfélként, a járőr életereje még 35 928. A mágus 1282 sebzésű Frost Novája 156 297 ms-nál érkezett. A napló nem igazolja, hogy ez a varázslat indította volna el a harcot. A kilencedik harcnál a legutóbbi engedélyezett feladat 1191 ms-os volt, ezért a hozzárendelés bizonytalan.

A 125953-as sárkány első észlelésétől a 1971381-es idomár halálos találatáig 17 066 ms telt el. A korábbi megakadás után most a pap és a három mágus is visszaért a tank közelébe, majd az ötös együtt továbbment. A 125949-es sárkány előtt 151 egymást követő mintában az útvonal ellenőrzése elutasította a támadást. A tesztet itt leállítottuk (137), a tesztszolgáltatások leálltak. Keleseth még nem került harcba.

## Nexus – szerverpróba előkészítése

A 122. változatban a `verify_full_world.py` a `--corpse-auto-cycle --nexus-corpse normal` és a `--corpse-auto-cycle --nexus-corpse heroic` kapcsolókkal vizsgálja a halál utáni visszatérést. A teszt adja a csoportot, a belépést és a halálos esést. A társak reakcióját késlelteti. Az AI-ra marad a várakozás a feltámasztásra, a lélek elengedése, a gyalogút és az eredeti példányba való visszalépés. A szerverpróba elfogadásához a portál, a térkép, a nehézség és a példányazonosító egyezése is kell.

A fordítás, az 1868 különböző C++-teszt és a 47 Python-teszt sikeres. Ez az ellenőrzés még nem tartalmazza a két teljes szerverpróba eredményét.

## Nexus – a szellem saját AI-val jut el a portálig

A 121. változatban a bot emberi vezetővel, normál és heroic nehézségen is 22 mozgásszakasszal tette meg a 375,34 yardos utat. A halál után a próbakeret állította a szellemet a coldarrai temetőbe. A bot az eredeti példányhoz kérte a belépést a 4983-as portálnál. A próbakeret az egyszeri kérés ellenőrzéséhez megvétózta a belépést, ezért a tényleges visszatérés külön szerverpróbát igényel.

21 jegyzőkönyvben 1868 különböző C++ teszt 1891 futása és 47 Python-teszt sikerült. A 2013 vizsgált forrásfájl egyezett, az előző ellenőrzésből egy teszt sem maradt ki.

## A 116. változat ismételt szerverpróbája

Azonos binárissal az RDF-jelentkezés és a belépés sikerült. A 68-as normál jelentkezés után a 80-as összehasonlító ötös a bejárati őröket és tizenegy műhelyellenfelet győzött le, köztük mindhárom Forge Mastert. Kilenc harcnál párosítható a dobás, a terv és a halál. A sárkányt a tank 47488-as, az idomárt a harmadik szereplő 42914-es varázslata ölte meg. A pap csomagnaplója alapján a két ellenfél első észlelésétől a második halálos találatig 15 787 ms telt el.

A tank (344.286, 156.561), a pap (379.447, 138.266) helyen állt. Az új távolsághatár önmagában nem oldotta meg a felzárkózást. A végleges napló utolsó 155 másodpercében 147 azonos elutasítás szerepel. A futást lezártuk (137), a tesztszolgáltatások leálltak. Mind az öt karakter életben volt, Keleseth elérése még hiányzott.

A 120. változat a két eredeti ellenfél halálát és újraéledési idejét mozgás közben is vizsgálja. A sárkányterem ismert, igazoltan helyben álló ellenfeleinél csak a feltételezett futásból adódó távolsági ráhagyást engedi el. Közvetlen támadási távolságban az útvonal továbbra is tiltott. A 125901-es munkás előtt 144 mintában a Shadow Protection volt a legrövidebb figyelembe vett hatás. A normál 24078-as és 24080-as ellenfelek fizikai és tűzsebzési becslésében a kizárólag árnyékellenállást adó 48169-es aura már nem korlátozza az időkeretet.

## Késő RDF-válasz, emberi varázslás és a Nexus mozgáspróbája

A 118. változatban a szerver késői RDF-válasz előtt újra lekéri az öt résztvevő állapotát. Csak az eredeti, változatlan és még megválaszolatlan ajánlat folytatható. A vezérlő az eredeti műveletazonosítót használja, és újból ellenőrzi a jogosultságot és az aktuális készenlétet. A belépésre és a szerepválaszra nem terjed ki az újraellenőrzés. A natív próbában az első válasz 1520 ms késést kapott. A módosított csoportverziót és az ismételt választ a szerver elutasította, az öt szabályos választ elfogadta.

Csoportos PvE-harcban a bot vár a Mana Tide, Divine Sacrifice, Misdirection és Tricks of the Trade használatával, ha a közös kiosztás átmenetileg nem elérhető. A natív tesztben az emberi sámán akkor is használhatta a Mana Tide-ot, amikor a karakterhez még tartozott AI, de a megfigyelő még nem indult el. A második sámán a hatótávon kívül lévő gyógyítót látta el.

A Nexus mindkét nehézségén a rendszer már a natív mozgásmotorral futotta végig mind a 22 szakaszt. A teszt minden lépés előtt újra ellenőrizte a teljes szakaszt, majd a szerver által elért pontot legfeljebb 0,1 yard eltéréssel fogadta el. Az induló karaktert és a temetői kezdőpontot a teszt biztosította. A portálátlépést ez a próba nem igazolja.

## A Nexus külső útja és az első sárkánypáros utáni felzárkózás

A 116. változatban a Coldarra 1319-es temető és a Nexus 4983-as bejárata közötti út mindkét nehézségen 22 szakaszból áll, hossza 375,34 yard. A két átlósan szomszédos térképrész között a köztes terepadatokat is be kell tölteni. A portál saját szintjéről kell talajt keresni, mert felülről a magasabban lévő platformra tervez a szerver. A teszt valódi karakterhalál után a szellem kezdőpontját és az ellenőrzött szakaszok végpontjait állítja be. A tényleges mozgás és a visszalépés teljes szerverpróbája még hiányzik.

Az előző, 110. változat elkülönített Utgarde Keep-próbáján a 68-as normál RDF-belépés után 80-as, összehasonlító raidfelszerelésű csapat harcolt. A két őr és a műhely tizenkét ellenfele után az ötös a 125953-as sárkányt és az 1971381-es idomárt is legyőzte. A pap nézetében a harcos 47498-as és a 4-es mágus 47610-es varázslata okozta a halálos találatokat. Az első érintkezéstől a második halálos találatig 15 109 ms telt el. A hét párosítható műhelyharc belefért a becslésbe. Kettőnél nem volt nyitó dobássebzés, egy harmadiknál 1052 ms telt el a legutóbbi engedélyezett minta és a találat között. Az 1000 ms-os határ változatlan.

A harc után a pap közel 40 yardra maradt a tanktól. A 149 mintán át ismétlődő felzárkózási elutasítás után a tesztet leállítottuk (137), a tesztszolgáltatások leállását ellenőriztük. Mind az öten életben voltak, Kelesethig nem jutottak el. Az új vezérlés az első pár igazolt halála után, a terem érintett részében, egyszerre egy lemaradó botot mozgat legfeljebb hat yarddal. A támadási feltételek változatlanok.

Mind a 21 ellenőrzési csoport sikerült, 1891 futással, 1868 különböző C++-teszttel és külön 47 Python-teszttel. Az első külön szerverpróbán az RDF-javaslat a válaszadásig 5648 ms-ot öregedett. Az 1500 ms-os frissességi határt átlépve a vezérlő az első igazolt válasz előtt karanténba tette a futást.

## Harci döntések és szerepkiosztás

A paladin közvetlenül a Divine Sacrifice előtt újra ellenőrzi, kiket véd már egy másik játékos Divine Guardian aurája. Ha két játékos helyet cserél, a foglalás címzettjei az élő lefedettséget követik. A vadász és a zsivány az előkészített Misdirection és Tricks of the Trade első fenyegetésátadó találatára is vár. Egyik döntéshez sem szükséges kliensaddon.

Az önálló ICC-csoportban a tankcsere előtt a vezérlő újból ellenőrzi a két kijelölt tankot és a futás érvényességét. Putricide-nál a nehézséghez tartozó Mutated Plague számít. Festergutnál a nyolc yardon belül álló ember spórája is fedezheti a csoportot. A Nexusban Ormorok tükrözésekor a varázsló botok a varázslat és a csatornázott részvarázslat tulajdonságait is figyelembe veszik.

A periodikus statisztika hat játékmód szerint mutatja a beállítást és az indítható profilok számát. Az Utgarde Keep műhelyében a becslés célpontonként a két gyengébb mágus sebzésével, mindhárom manaköltségével és három másodperc indítási tartalékkal számol. A sárkányteremben az idomár megközelítésekor a mozgási tartalék csak az igazolt párosra szűkíthető. További ellenfél vagy tényleges aggróveszély továbbra is kizárja a húzást.

A 111. változatban a két paladincsoport között mozgó szereplők a natív térképcellában is helyet cserélnek. A teszt ellenőrzi a 64205-ös és 70940-es aurát, azok forrását és a bot által vállalt címzetteket. A 20 korábbi tesztcsoportban 1866 különböző C++-teszt és külön 46 Python-teszt sikerült. A külön indított két új Nexus-próba mindkét nehézségen a Coldarra temető és a 4983-as bejárat közötti első lépésen akadt el. A hiányos útvonal vége (3733.33, 6932.8, 126.095). Önálló visszatérést itt még nem engedélyeztünk.

## Szerverpróba a 105. változattal

Az elkülönített, normál Utgarde Keep-próbában az RDF-szerepválaszok és a belépés sikerültek. A próba 68-as belépést és 80-as, összehasonlító raidfelszerelésű harci csapatot használt. A tank, a pap és a három Frost mágus a két bejárati őr után tíz műhelyharcban összesen tizenkét ellenfelet győzött le, köztük a három Forge Mastert. A 125906-os és a 125904-es ellenfélnél a nyitó találat nem volt egyértelmű. Nyolc harcnál párosítható a terv, a dobás és a megfigyelt halál. A tank legalacsonyabb mintavételezett életereje ezekben 95,5% volt.

A 125898-as munkásnál a dobás és az ellenfél halála között 10 102 ms telt el a becsült 9472 ms helyett. A 4. és az 5. karakter első Frostboltja 7093 és 7228 ms után talált, a 3. karakter közelharci találatát Frost Nova követte. A tervezett első találat 4618 ms volt. A pap és a tank külön csomagnaplója ugyanazokat az eseményeket is tartalmazhatja, így a két nézetet nem adtuk össze.

A sárkányteremben a tank a (355.703, 133.234, 30.7454), a pap a (375.55, 136.126, 30.766) helyen állt. Az idomár felől indított ellenőrzés a távolabbi, 1971382-es idomárt is akadálynak tekintette. Az utolsó 145 teljes útvonalminta 154 másodpercen át változatlan elutasítást mutatott. A tesztet megszakítottuk, mind az öt bot élt. A saját tesztszolgáltatások leálltak. A 137-es kilépés sikertelen próbát jelent. Kelesethig nem jutott el a csapat.

## 107. változat

Az új raid összeállításánál a hiányzó Misdirection vagy Tricks of the Trade kedvéért a tervező lecserélhet egy többletben lévő másik átirányítót, ha nem veszíti el ezzel valamelyik ismert képesség utolsó forrását. A 25 fős csapatban családonként egy tartalék a cél. A Mana Tide kiosztásához egyetlen egyértelmű, megtanult 16190-es varázslat kell a sámánnál. Ezek a feltételek a kiválasztást segítik, az aktuális használhatóságot a harci vezérlés ellenőrzi.

Mind a 20 tesztcsoport átment, 1874 futással és 1853 különböző C++-teszttel. A 45 Python-teszt tartalmazza a tesztcsapat azonosítását újrahasznált adatbázis esetén és a sárkány becsült, illetve engedélyezett támadásának elkülönítését.

## 105. változat

Az Utgarde Keep normál útvonalán a kijelölt helyén álló tank az idomár helyett a sárkányt választhatja, ha pontosan az ismert páros van jelen. A dobás és a visszaút feltételei továbbra is kötelezők. A 20 csoportban 1873 futás, 1852 különböző C++-teszt és külön 42 Python-teszt sikerült. A teljes szerverpróba eredményét ez az összesítés nem tartalmazza.

## Folytatás a 100. változat után

A 104. változattal mind a 20 tesztcsoport átment. Az 1872 C++-tesztfutás 1851 különböző esetet tartalmazott, az előző ellenőrzés mind az 1846 különböző tesztje szerepelt köztük. A közös forrásjegyzékben 2013 C++- és SQL-fájl egyezett. A 42 Python-teszt külön futott.

- Emberi Mana Tide után a sámán újrapróbálkozása a konkrét lejárt, el nem indított megbízáshoz kötődik. A köztes változatban a tervezett lejárat ellenőrzése egy natív tesztet elrontott. A javított változattal a 103 esetből mindegyik sikerült.
- Onyxia nyolc Deep Breath irányánál a bot közvetlenül a megszakítás előtt ellenőrzi a folyamatban lévő varázslatot. Az RDF-csapatválasztás azonos készültség mellett másik elérhető célpontnál is keres jobb képességadatokkal rendelkező csapatot.
- A karantén naplója megőrzi a belépési fázist, a visszaigazolások számát, az utolsó RDF-művelet adatait és a sikertelen írás állapotát. Az új világpróba a bejáratnál is mutatja az utolsó teljes ötös mintát.
- A normál műhely első kerülő célzásánál a tank a dobás előtt újra ellenőrzi a járőr megállóját és a fémmunkás elkülönítését. A naplóban a reversePatrol mező jelöli ezt az ágat.

### Elkülönített szerverpróbák korábbi binárisokkal

Az alapfelszereléses próba belépés előtt karanténba került. Az utolsó látott vezérlőverzió 26 volt, az eseménytáblában az 5. karakter szerepválaszának 27. visszaigazolása is szerepelt. A kiváltó ok nyitott. A felszerelésváltás csak a belépés után történik.

A 101. változat összehasonlító raidfelszereléssel végzett normál próbája a 68-as RDF-belépés után a 80-as tesztcsapattal mindhárom Forge Mastert elérte és legyőzte. Az öt bot átjutott a rámpán. A 12 műhelyharcból kilencnél egyezett a dobás, az előre jelzett csoport és a halálok naplója. A 125906-os ellenfélnél a feladat, a 125904-esnél az első találat nem volt egyértelmű. A 125902-esnél a terv két munkással számolt, csak egy lépett harcba. A 4. és 5. karakter Frost Novája csak ezt a munkást sebezte, a 125901-est később külön győzték le. A 125900-as munkást külön húzták a 125907-es járőr előtt. A tartalék célzás használata ebben a futásban nem bizonyítható.

A sárkányteremben a tank a (355.703, 133.234, 30.7454) pontig jutott. A 1971381-es idomár lett az első akadály a 125953-as sárkány helyett. A helyben álló ötös próbáját megszakítottuk, a teszt 137-es kóddal zárult, a saját szolgáltatások leálltak. Kelesethig nem jutottak el. Az alábbi korábbi szünetek és folytatási pontok a fejlesztés történetét dokumentálják.

## A 100. változat ellenőrzése

Azonos fordítással 1583 motorteszt, 20 natív LFG-teszt, 100 elkülönített MySQL-teszt, 103 célzott harci teszt, három külön útvonal- és képességpróba, tizennégy Onyxia-próba (két eset külön engedélyezett lövéssel is), két HoR-próba, négy Icehowl-próba, tizennégy Heroism/Bloodlust-próba, négy Mimiron-próba és hat Nexus-próba sikerült. A 39 Python-teszt külön futott. A tesztfuttató az elvárt csoportok hiányát is jelzi.

- Az Onyxia-csoportok szerepei 10 főnél 2 tank, 3 gyógyító és 5 sebző, 25 főnél 2 tank, 6 gyógyító és 17 sebző. Az eredeti csoportműveletek, az ötfős alcsoportok, a belépési feltételek, az elutasítás és a vezérlés visszavonása is szerepel a próbában. Külön tesztkarakter vizsgálta a külső útvonalat és a 112 szakaszos belső útvonalat üres pályán. A portálpróbában 10/10 és 25/25 bot jutott be.
- A normál és heroic Keleseth, Dalronn idézései, a harapás kiosztása, a Soul Reaper célpontja, az MD és a Tricks, a Divine Guardian, a Mana Tide, a Guardian Spirit, a Pain Suppression és a Hand of Sacrifice konkrét esetei átmentek. A spórák, a tankváltások, a kinetikus bombák, a jégtömbök és a portálok döntési tesztjei további harci próbát igényelnek.
- Mindhárom Forge Master elesett, mind az öt bot túlélte a műhelyeket. A normál és heroic automatikus sorba állítás, a teljes dungeon- és raidútvonalak, a vegyes csapatok, a helyreállítás és a tartós terhelés végső elfogadása nyitott.

A további szakaszok az egymást követő korábbi próbák eredményeit is megőrzik.

**A teljes vállalt fejlesztés nincs kész.** Az önálló dungeonfutás első tényleges harca és az azt követő rendezett mozgás már működött ellenőrzött környezetben. Teljes önálló normal/heroic dungeon- vagy raid-clear még nincs igazolva. A munka folytatódik, egyetlen összetartozó fejlesztésként a Playerbots modulban.

| Terület | Elkészült és ellenőrzött | Hátralévő munka |
|---|---|---|
| Statisztika | Dungeon-/raid-/mapállapot a periodikus Playerbots-statisztikában | Teljes futási és teljesítményelfogadás |
| Szerepek, közös AI | 5/10/25 fős szerepkiosztás; több MT/OT-, célpont-, heal-, mozgás-, pihenés- és AoE-javítás | Minden vállalt mechanika és régi választó bot-only/emberes lefedettsége |
| Support képességek | Natív MD/Tricks tankra; Infest→Divine Guardian; DSac/DG-átirányítási kontrollok; Mana Tide és Innervate részfolyamatok | Teljes képességkészlet, közös beosztás, cooldown-rotáció, helyettesítés |
| Csoport és dungeonbelépés | Tartós futás/foglalás; natív ötfős group/LFG, proposal és érkezés; visszavonható vezérlés | Pozitív automatikus jelöltkapacitás/csapatlefedettség, teljes restart-/bind-/útvonalfolyamat |
| Saját botcsapatos harc | Normal UK két bejárati őre után öt külön harc, öt túlélő. Az első ellenfélnél a vízelem fenyegetése jelent meg először | Következő trash-csoportok, forge-események, bossok, teljes normal és heroic pilot |
| Pet-AI | Védekező/passzív állás engedése saját futásban; a fő Guardian követési parancsának javítása; a fő guardian támadójának felismerése | Az idézések lejárata, pótlása és a további petek vezérlése |
| Helyreállás és lezárás | Evés/ivás, készlet/trade; halál–temető–visszafutás; öt natív kilépés és DB-ellenőrzött csoportbontás | Teljes saját clearhez kapcsolás, wipe/restart/crash elfogadás |
| Random normal/heroic | Random kérésépítés és közös szinttartományú ötfős jelöltek | Tényleges automatikus indulás, teljes 16 dungeon és nehézségeik |
| 10/25 fős raidek | 24 kezdő összeállítás, 63 szerepigény, két ellenőrzött Onyxia-csapat és útvonalpróba | Saját szervezés/belépés, végrehajtható profilok, stratégiák és teljes clear mind a 9 raidre |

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

A korábbi guardian-javítás forrásverzióján 1014 alapteszt, 83 natív regresszió, két célzott sanitizeres vizsgálat (6 és 151 eset), valamint egy World-próba sikerült. A hat guardian-eset a 83 között is szerepel.

## Eljutottak-e a petek a csapattal a műhelyig?

A 20261230T105238538861 World-próba 51,135 másodperces szakaszán mindhárom Water Elemental mind a 96 mintában azonosítható volt. Egyikük sem harcolt a mintavételek idején. A kezdőpontjuktól 54,57–55,26 yardra jutottak, végül mindhárman 2,85 yardra álltak a gazdájuktól.

Egy korábbi sikeres próbában a három közül csak egy volt jelen az utolsó mintában. A másik kettő eltűnésének oka a pozíciókból nem állapítható meg. A döntéshez az aktuális idézéseket újra fel kell mérni. A napló a megérkezést igazolja az adott futásban, a követési parancs és a mozgás közötti oksági kapcsolatot nem.

A [naplóelemző](../scripts/native_pve/guardian_arrival.py) a 20261230T105238538861 és a 20261230T090750581529 World-próba könyvtárával futott. Hiányzó utolsó minta esetén a végső távolság ismeretlen marad.

## Következő játékmeneti cél

A normál Utgarde Keep szerverpróbáján a csapat már legyőzte a három Forge Mastert és az első két sárkányt három kísérővel. A további útvonalhoz a sárkányterem többi ellenfelénél is ellenőrizni kell a megközelítést, a harcot és az újragyülekezést. A műhelyben külön kell követni a járőrök miatti eltéréseket és a dobás nélkül induló harcokat.

## Következő feladatok

1. A sárkányterem, Keleseth herceg, majd a további szakaszok és bossok bejárása az eredeti szervermechanikákkal.
2. A később bekapcsolódó ellenfelek, a megszakítások és a csapat erőforrásainak ellenőrzése a teljes út során.
3. Teljes normál és heroic próba, harc utáni újraszerveződéssel és halál utáni visszatéréssel.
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
