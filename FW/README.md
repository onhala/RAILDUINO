# Vývoj firmwaru

| Soubor | Deska |
|---|---|
| `Railduino_2_1/Railduino_2_1.ino` | reléová deska, FW 2.1 |
| `Railduino_LED.ino` | LED deska (16× WS2811, 12× analogový výstup) |
| `LIBS/RailduinoWeb` | společný web: heslo, filtr IP Miniserveru, ladicí stránka |
| `LIBS/RailduinoPanel` | webserver LED desky po krocích, který nikdy nečeká na síť |
| `web` | stránka LED desky: `index.html`, `app.js`, `view.js` a texty v `lang` |
| `LIBS/RailduinoUpdate` | aktualizace firmwaru přes web |
| `LIBS/ethernet`, `LIBS/MgsModbus`, `LIBS/DS2438` | převzaté knihovny s opravami, nepoužívej místo nich verze ze správce knihoven |

Testy a simulátor jsou ve složce [`tests`](../tests/README.md).

## Překlad

V Arduino IDE nastav složku se skicami tak, aby obsahovala `libraries` s obsahem `FW/LIBS`, desku **Arduino Mega 2560** a jádro **Arduino AVR 1.8.6**. S jiným jádrem firmware testovaný nebyl.

Do první instalace se firmware nahrává přes USB (`avrdude -c wiring -b 115200 -D`), další už přes stránku `/update`.

## Stránka LED desky

- Po změně čehokoli ve složce `web` spusť `python3 FW/web/build.py`. Vytvoří `LIBS/RailduinoPanel/panel_page.h` (komprimovaná stránka a její ETag). Zastaralý soubor odhalí `tests/sim/run.py build`.
- **Bez desky:** `python3 FW/web/preview.py` a otevři `http://127.0.0.1:8099`. Adresa `/mode?off` (nebo `busy`, `login`, `restart`, `many`, `ok` …) přepne, jak se náhradní deska chová. Všechny režimy jsou vypsané na začátku `preview.py`.
- **Nový jazyk:** zkopíruj `lang/en.json` a přelož texty vpravo. Sám přibude do výběru, chybějící text nahradí angličtina. Jen některé jazyky: `build.py cs en`.
- Odpovědi desky mají v hlavičce `X-Code` kód, větu k němu má stránka v textech `c_…`.
- Síťový čip W5100 má 4 spojení: 2 pro příkazy a zprávy, 2 pro web. Se zapnutým Modbus TCP má web i Modbus po jednom.
- Jeden krok webu trvá na desce nejvýš asi 12 ms, výjimkou je ověření hesla (asi 50 ms při prvním přihlášení po startu).

## Kontrolky a napájení LED desky

Od 22122026.6. Stejný přehled je na webu v Nastavení. Řádek, který právě platí, je zvýrazněný, od 22122026.8.4 má i štítek „teď“ a kontrolky jsou vedle sebe jako na desce (modrá vlevo, zelená vpravo). Od 22122026.8.4.1 zvýraznění počítá i s Najít desku a s nahráváním a bez spojení se neukazuje.

| Modrá kontrolka | Význam |
|---|---|
| svítí | deska startuje a čeká na IP adresu, nejdéle asi 15 s |
| 1 bliknutí za sekundu | všechno v pořádku (síť vypnutá přepínačem se nekontroluje) |
| 2 bliknutí | router nepřidělil adresu, deska to zkouší dál |
| 3 bliknutí | router neodpovídá |
| 4 bliknutí | síť funguje, ale od startu nepřišel žádný příkaz (od 22122026.8) |
| 5 bliknutí | závada čidla, sběrnice 1-Wire nebo 24 V, nízké napětí 5 V nebo poškozený firmware, podrobnosti na webu (od 22122026.8) |
| pomalu svítí a zhasíná | Miniserver je pozastavený |
| střídá se se zelenou | Najít desku 30 s, po 5 stiscích resetu rychleji 3 s |
| nesvítí, bliká jen zelená | nahrává se nebo instaluje nová verze přes web, nevypínat (od 22122026.8.2 už od začátku nahrávání) |

Zelená krátce blikne při každém příkazu a odeslané zprávě.

**Jen z USB, bez 24 V, se DIP přepínače čtou jako ON**, i když jsou OFF. Deska se pak může hlásit na adrese 15 se zapnutým Modbus RTU. Napětí 24 V deska neměří, pozná ho nepřímo: na chvíli připojí vnitřní odpor procesoru. Vstup, který drží přepínač v ON, zůstane na nule, vstup bez napájení se trochu zvedne (`dipLevel` v `/health`, mez `dipDeadLevel`). Když je opravdu všech sedm přepínačů ON, rozdíl poznat nejde a web to napíše.

## Stavová zpráva

Od 22122026.8.2 LED deska hlásí svůj stav na stejný port jako teploty (UDP 55555, v textovém režimu i na RS485):

`railN st <porucha> <vadná čidla> <5 V v mV> <doba běhu v s> <restarty>`, například `rail15 st 0 0 5140 86400 0`

| Porucha (součet) | Význam |
|---|---|
| 0 | v pořádku |
| 1 | aspoň jedno čidlo neodpovídá, počet je v dalším čísle |
| 2 | sběrnice 1-Wire má zkrat |
| 4 | chybí 24 V |
| 8 | nízké napětí 5 V |
| 16 | poškozený firmware v paměti |
| 32 | nečekaný restart, hlásí se 10 minut po startu |
| 64 | příkazy jsou pozastavené z webu |

- Chodí po startu, každých 60 s a při změně poruchy, nejvýš jednou za 5 s.
- Příjemce má hlásit závadu, když porucha není 0 nebo když zpráva 3 minuty nepřijde.
- Restart poznáš podle počtu restartů. Doba běhu začíná po 49,7 dnech znovu od nuly. Počet restartů se nuluje vypnutím napájení.

## Čidla 1-Wire za provozu

Od 22122026.6 LED deska hledá nová čidla i za běhu: poprvé po prvním měření, potom nejvýš jednou za minutu, vždy po dokončeném kole. Starší verze hledají čidla jen při startu.

**Proč:** po výpadku napájení může čidlo naběhnout později než deska. Při startu chybí a starší firmware o něm neví až do dalšího restartu, i když už je dávno v pořádku.

- Jedno volání najde jedno čidlo a trvá asi 15 ms, příkazy tedy nečekají na celou sběrnici.
- Nové čidlo jde vždy na konec seznamu. Pořadí určuje registry Modbus a nesmí se změnit. Po restartu se pořadí určí znovu podle adres.
- Čidlo, které vypadne, v seznamu zůstane, hlásí chybu a po návratu se čte dál.
- Nové čidlo se zapíše do událostí na webu.

## Rozmítání napětí a základní nastavení

LED deska od 22122026.6.

- **Rozmítání** (Přehled, Analogové výstupy) je test pro oživování. Jeden výstup jede lineárně mezi dvěma napětími tam a zpátky, nejdéle 10 minut. Počítá to deska, takže běží i po zavření stránky. Požadovaná hodnota se nemění a výstup se k ní vrátí. Každý příkaz z Miniserveru pro ten výstup test hned ukončí.
- **Základní nastavení** (Nastavení, dole) chce současné heslo. Smaže heslo, popis, IP adresu Miniserveru a staré názvy, vypne Modbus TCP, vrátí měření čidel na 60 s a desku restartuje. Adresa z DIP a firmware zůstanou. Jen heslo smaže `password reset` přes USB.
- **Základní nastavení tlačítkem** nepotřebuje heslo. Stiskni reset pětkrát, vždy až se kontrolka znovu rozsvítí (dřívější stisk se nemusí započítat, další musí přijít do 10 s po startu). Kontrolky pak 3 s rychle střídavě blikají a nastavení se smaže. Další stisk během blikání to zruší.
  - Dlouhé podržení použít nejde, procesor při stisknutém resetu stojí.
  - Vypnutí napájení a restart hlídačem (watchdog) se nepočítají. Hlídač se pozná podle toho, že před ním program nejméně 8 s neprošel hlavní smyčkou.
  - Každé otevření sériové linky přes USB desku také resetuje a počítá se jako stisk. Neotvírej ji pětkrát rychle za sebou.

Od 22122026.7 web vysvětluje i čekání: během pomalého prvního načtení ukáže hlášku (česky i anglicky) a po 20 s to zkusí znovu. Po pěti špatných heslech řekne, že je přihlášení na 30 s zamčené, a stránku pak načte sám.

Stránku komprimuje `build.py` programem 7-Zip, když je nainstalovaný. Bez něj je asi o 1 kB větší a firmware se nemusí vejít do limitu pro aktualizaci přes web.

## Ochrana paměti

LED deska od 22122026.8.

- **Kontrola firmwaru:** po startu a pak jednou za 24 hodin deska spočítá CRC32 celého firmwaru, po 32 bajtech v průchodu, a porovná ho s hodnotou uloženou při sestavení. Diagnostika ukazuje stav i součet.
  - Neshoda se jednou ověří. Potom kontrolka hlásí závadu (5 bliknutí), web ukáže varování a zapíše se událost.
  - **Deska běží dál.** Poškozený může být jen text stránky a kvůli tomu nemají zhasnout světla.
  - Součet zapisuje `tests/sim/run.py build` za značku `RAILDUINO-CRC:`. Firmware z Arduino IDE ho nemá, web pak hlásí, že kontrola není možná.
  - Pozná jen náhodné poškození, ne podvržený firmware. Nepomůže ani při poškozené nulté stránce, protože se program vůbec nespustí.
- **Podpětí:** procesor potřebuje při 16 MHz aspoň 4,5 V, zastaví se ale až pod 2,7 V. Když naměří méně než 4,5 V, nic neukládá do EEPROM a odmítne aktualizaci. Výstupy ovládá dál. Omezení skončí 3 s po návratu napětí.
  - Napětí se měří každou milisekundu v přerušení, jen při zápisu do flash ne. Bez kalibrace je přesnost asi 10 % a omezení se může zapnout dřív nebo později.
  - **Kalibrace:** na webu v části Ladění, Zdraví desky, Zpřesnit měření 5 V se zapíše napětí změřené mezi 5V a GND na svorkách čidel (4,5 až 5,5 V). Deska podle něj přepočítá svou referenci (`vccRef` v `/health`) a tím i hranici podpětí. Tlačítko Zrušit zpřesnění ji odstraní. Uložená je v EEPROM od adresy 3060 a pět stisků resetu ji nesmaže, protože patří k procesoru.
  - Pokles asi o 6 % pod obvyklé napětí deska zapíše do záznamu událostí s časem a nejnižší hodnotou, nejvýš jednou za minutu. Záznam vznikne 3 s po návratu napětí, nebo hned po startu, když RAM výpadek přežila.
  - Start po takovém poklesu se nepočítá jako stisk resetu. Krátký výpadek, který RAM přežije, totiž jinak vypadá stejně jako tlačítko.

- **Výpadek při ukládání hesla** (zápis trvá asi 0,14 s): neplatí staré ani nové heslo, web je jen pro čtení a nahoře píše, že se heslo nestihlo uložit a má se nastavit znovu. Pozná se podle značky `SEC_WRITING` v EEPROM. Výpadek přesně při zápisu značky ji nechá smazanou (0xFF): když součet záznamu sedí, platí dál uložené heslo, jinak deska hlásí ztrátu. Celý záznam 0xFF = heslo nikdy nebylo nastavené. Do nastavení nového hesla ho může nastavit kdokoli v síti, stejně jako u nové desky. Ostatní nastavení zůstane. Reléová deska ukáže jen obecné upozornění, že heslo není nastavené.

## Než změníš firmware

- **Zvedni verzi** (`FW_VERSION`, u LED `fwVer`). Podle ní stránka `/update` pozná, že nový firmware běží. Verze nesmí obsahovat středník.
- **Velikost:** firmware smí mít nejvýš 121 856 B, jinak nepůjde nahrát přes web. LED verzi zbývá asi 14 kB, reléové necelých 0,5 kB.
- **Texty stránek** (`PROGMEM`) musí ležet v prvních 64 kB flash.
- **Obsluha `WDT_vect`** v `RailduinoUpdate.cpp` a soubor `layout.h` se nesmí změnit. Používá je i kopírka ze staršího firmwaru.
- **Odpověď po síti nikdy neposílej přes `EthernetClient::write()`** v hlavní smyčce. U klienta, který data nečte, čeká bez konce a desku restartuje hlídač. Vzor je `sendReply()` v `MgsModbus.cpp`. Výsledek bezpečnostní kontroly je v [../design/bezpecnostni-kontrola.md](../design/bezpecnostni-kontrola.md).
- Příkaz se vykonává na jednom místě, ve funkci `executeCommand`. Mění jen registry `Mb.MbData`, výstupy se nastaví v dalším průchodu `loop()`.
- LED deska ověřuje heslo po krocích asi 3 ms, přihlášení k webu proto nezdrží příkazy a samo trvá asi 0,4 s. Jen uložení nového hesla ji zdrží asi o 0,25 s.
- **Zápis do EEPROM trvá 3,4 ms na bajt.** Víc bajtů najednou zdrží web i příkazy, proto se interval čidel od 22122026.8.4 ukládá po jednom bajtu v průchodu (`saveCycleByte()`). Před restartem se zbytek dopíše ve `finishCycle()`.
- RAM je málo. Zprávy čidel se skládají rovnou do odesílacího bufferu, skládání přes `String` bralo přes 400 B.
- Program nesmí nikde čekat déle než pár sekund. Watchdog desku po 8 s restartuje.

## Paměť EEPROM

| Adresa | Obsah |
|---|---|
| reléová 0–2987 | nastavení a názvy (konstanty `EEPROM_…` ve skice) |
| LED 1, 10–13, 91, 200–1347 | Modbus TCP, interval 1-Wire, popis, názvy |
| LED 3060–3063 | kalibrace měření 5 V, základní nastavení ji nemaže |
| 3000–3051 | heslo (solený SHA-256) a IP Miniserveru, na obou deskách |

## Jak funguje aktualizace přes web

Do flash ATmega2560 smí zapisovat jen kód v zavaděči. Původní zavaděč Arduina přitom síť neumí a bez ISP ho vyměnit nejde. Firmware proto zapisuje stránky **jeho kódem**: připraví data na zásobník tak, jak je zavaděč čeká, skočí doprostřed obsluhy příkazu pro zápis (`0x3F3E8`) a řízení si vezme zpět přerušením watchdogu po 32 ms.

| Adresa | Obsah |
|---|---|
| `0x00000` | běžící firmware |
| volná horní část | přijatý nový firmware |
| `0x20000` | stránka se skoky na začátek, viz níže |
| `0x3BB00` | kopírka (`copier/copier.c`), 4 stránky |
| `0x3BF00` | záznam o rozdělané instalaci |
| `0x3E000` | původní zavaděč, nikdy se nemění |

1. Prohlížeč posílá firmware po 2 kB. Deska mezitím normálně pracuje, každá stránka ji zdrží o 32 ms.
2. Deska ověří kontrolní součet a značku `RAILDUINO-FW:1:relay:` nebo `led:`.
3. Uloží kopírku a záznam, kopírka přepíše firmware. Pro zamčený zavaděč je to `copier13.c`. Pořadí zápisů je v `copier.c`: v každém okamžiku vede start desky zpět do kopírky.
4. Kopírka smaže záznam a desku restartuje.

**Pojistka na `0x20000`:** původní zavaděč má chybu. Po restartu watchdogem skočí na `0x20000` místo na `0`. S prázdnou pamětí to nevadí, program doběhne zpět do zavaděče. S uloženým firmwarem by se spustil nesmysl, proto tam je stránka plná `jmp 0`.

**Podmínky a omezení**

- **Zamčený zavaděč z roku 2013** (`Compiled on Mar 7 2013`, zámek `0xCF`, běžný u továrních desek) nedovolí přerušení. Podporuje ho verze od 22122026.8, viz `boot2013.h`: zavaděč po zápisu sám skočí na adresu 0 a začátek firmwaru pozná návrat podle `GPIOR2`. Jedna stránka zdrží desku o 61 ms. Ověřeno v simulátoru i na desce na stole, tam i zpět a jednou s výpadkem napájení, viz [zkouška na stole](../design/zkouska-aktualizace-pres-web.md). Starší firmware to neumí, na takové desce v něm `/update` nespouštěj.
- Zamčený zavaděč firmware přečíst nemůže, předpokládá verzi z roku 2013 a pozná omyl podle zkušebního zápisu na volnou stránku. Čitelný zavaděč ověří předem, zná dvě verze `stk500boot_v2_mega2560`.
- Výpadek proudu ve špatné chvíli desku zastaví, viz tabulka níž.
- Při nízkém napětí procesoru (pod 4,5 V) deska aktualizaci odmítne. Náhlému výpadku během instalace to nezabrání.
- Firmware, který se nerozběhne, opraví jen USB. Návrat ke starému není.
- Během zápisu se můžou ztratit pulzy na DI10–12.

**Výpadek napájení během aktualizace**

| Fáze | Co se stane |
| :--- | :--- |
| Přenos souboru | nic, běží dál původní firmware. Výpadek sítě také nevadí |
| Instalace, asi 26 s | po zapnutí sama pokračuje a dokončí se |
| Přepis nulté stránky, během instalace dvakrát asi 9 ms | **deska po zapnutí nenaběhne**, pomůže jen nahrání přes USB |

- **Proč to nejde odstranit:** procesor po zapnutí začíná v nulté stránce a ta se při aktualizaci musí přepsat. Pomohl by jen jiný zavaděč, ten přes web vyměnit nejde a neměníme ho.
- **Jak je to pravděpodobné:** náhodný výpadek během instalace se trefí asi v 1 případě z 1 400. V simulátoru na to míří 4 z 59 výpadků schválně.
- **Oprava:** nahrát firmware přes USB. Zavaděč zůstává v pořádku, deska není zničená.
- **Jak riziko snížit:** neaktualizovat za bouřky ani při práci na rozvaděči, zdroj mít na UPS, desky aktualizovat po jedné a mít po ruce USB kabel.

Po změně `copier.c` nebo `layout.h` spusť `LIBS/RailduinoUpdate/copier/build.sh`, vytvoří `copier.h`.

## Známá omezení

- RS485 je jedna linka pro oba směry. Příkaz, který přijde ve chvíli, kdy deska sama posílá hodnotu čidla, se ztratí.
- Když neodpovídá DHCP, čeká deska při obnově adresy až 4 s, nejvýš jednou za minutu. Příkazy se opozdí.
- LED deska čte nejvýš 10 čidel na každé ze dvou sběrnic 1-Wire.
- Vstupní napětí ani odběr deska měřit neumí. Údaj o 5 V procesoru je bez kalibrace s nepřesností asi 10 %, vypovídá hlavně o poklesu.
- Čtení jednoho čidla DS2438 zdrží program asi o 150 ms.
- Pravidelné obnovení stavu výstupů z Loxone nezahrnuje vypnutí. Příkaz, který se ztratí v síti, deska sama nepozná.
