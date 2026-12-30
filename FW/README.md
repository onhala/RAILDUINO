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

Testy a simulátor jsou ve složce `tests` (samostatný pull request).

## Překlad

V Arduino IDE nastav složku se skicami tak, aby obsahovala `libraries` s obsahem `FW/LIBS`, desku **Arduino Mega 2560** a jádro **Arduino AVR 1.8.6**. S jiným jádrem firmware testovaný nebyl.

Do první instalace se firmware nahrává přes USB (`avrdude -c wiring -b 115200 -D`), další už přes stránku `/update`.

## Stránka LED desky

- Po změně čehokoli ve složce `web` spusť `python3 FW/web/build.py`. Vytvoří `LIBS/RailduinoPanel/panel_page.h` (komprimovaná stránka a její ETag). Zastaralý soubor odhalí `tests/sim/run.py build`.
- **Bez desky:** `python3 FW/web/preview.py` a otevři `http://127.0.0.1:8099`. Adresa `/mode?off` (nebo `busy`, `login`, `restart`, `many`, `ok`) přepne, jak se náhradní deska chová.
- **Nový jazyk:** zkopíruj `lang/en.json` a přelož texty vpravo. Sám přibude do výběru, chybějící text nahradí angličtina. Jen některé jazyky: `build.py cs en`.
- Odpovědi desky mají v hlavičce `X-Code` kód, větu k němu má stránka v textech `c_…`.
- Síťový čip W5100 má 4 spojení: 2 pro příkazy a zprávy, 2 pro web. Se zapnutým Modbus TCP má web i Modbus po jednom.
- Jeden krok webu trvá na desce nejvýš asi 9 ms, výjimkou je ověření hesla (asi 50 ms při prvním přihlášení po startu).

## Kontrolky a napájení LED desky

Od 22122026.6. Stejný přehled je na webu v Nastavení, zvýrazněný je řádek, který právě platí.

| Modrá kontrolka | Význam |
|---|---|
| svítí | deska startuje a čeká na IP adresu, nejdéle asi 15 s |
| 1 bliknutí za sekundu | deska běží a síť funguje |
| 2 bliknutí | router nepřidělil adresu, deska to zkouší dál |
| 3 bliknutí | router neodpovídá |
| pomalu svítí a zhasíná | Miniserver je pozastavený |
| střídá se se zelenou | Najít desku |

Zelená krátce blikne při každém příkazu a odeslané zprávě.

**Jen z USB, bez 24 V, se DIP přepínače čtou jako ON**, i když jsou OFF. Deska se pak může hlásit na adrese 15 se zapnutým Modbus RTU. Napětí 24 V deska neměří, pozná ho nepřímo: na chvíli připojí vnitřní odpor procesoru. Vstup, který drží přepínač v ON, zůstane na nule, vstup bez napájení se trochu zvedne (`dipLevel` v `/health`, mez `dipDeadLevel`). Když je opravdu všech sedm přepínačů ON, rozdíl poznat nejde a web to napíše.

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

## Než změníš firmware

- **Zvedni verzi** (`FW_VERSION`, u LED `fwVer`). Podle ní stránka `/update` pozná, že nový firmware běží. Verze nesmí obsahovat středník.
- **Velikost:** firmware smí mít nejvýš 121 856 B, jinak nepůjde nahrát přes web. Reléová verze má rezervu asi 5 kB.
- **Texty stránek** (`PROGMEM`) musí ležet v prvních 64 kB flash.
- **Obsluha `WDT_vect`** v `RailduinoUpdate.cpp` a soubor `layout.h` se nesmí změnit. Používá je i kopírka ze staršího firmwaru.
- Příkaz se vykonává na jednom místě, ve funkci `executeCommand`. Mění jen registry `Mb.MbData`, výstupy se nastaví v dalším průchodu `loop()`.
- LED deska ověřuje heslo po krocích asi 3 ms, přihlášení k webu proto nezdrží příkazy a samo trvá asi 0,4 s. Jen uložení nového hesla ji zdrží asi o 0,25 s.
- RAM je málo. Zprávy čidel se skládají rovnou do odesílacího bufferu, skládání přes `String` bralo přes 400 B.
- Program nesmí nikde čekat déle než pár sekund. Watchdog desku po 8 s restartuje.

## Paměť EEPROM

| Adresa | Obsah |
|---|---|
| reléová 0–2987 | nastavení a názvy (konstanty `EEPROM_…` ve skice) |
| LED 1, 10–13, 91, 200–1347 | Modbus TCP, interval 1-Wire, popis, názvy |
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
3. Uloží kopírku a záznam, kopírka přepíše firmware. Pořadí zápisů je v `copier.c`: v každém okamžiku vede start desky zpět do kopírky.
4. Kopírka smaže záznam a desku restartuje.

**Pojistka na `0x20000`:** původní zavaděč má chybu. Po restartu watchdogem skočí na `0x20000` místo na `0`. S prázdnou pamětí to nevadí, program doběhne zpět do zavaděče. S uloženým firmwarem by se spustil nesmysl, proto tam je stránka plná `jmp 0`.

**Podmínky a omezení**

- **Zamčený zavaděč** (zámek `0xCF`, běžný u továrních desek) aktualizaci přes web znemožňuje. LED firmware od 22122026.5 a reléový se stejnou knihovnou to poznají ze zámku a řeknou předem, bez zkušebního zápisu. Se staršími `/update` na takové desce nespouštěj.
- Zavaděč musí být `stk500boot_v2_mega2560.hex` z jádra Arduino AVR. Firmware to ověří, když ho může přečíst, a vždy zkusí zápis na volnou stránku.
- Výpadek proudu přesně při mazání nebo zápisu nulté stránky (asi 18 ms z celé instalace) desku zastaví. Pomůže nahrání přes USB.
- Firmware, který se nerozběhne, opraví jen USB. Návrat ke starému není.
- Během zápisu se můžou ztratit pulzy na DI10–12.

Po změně `copier.c` nebo `layout.h` spusť `LIBS/RailduinoUpdate/copier/build.sh`, vytvoří `copier.h`.

## Známá omezení

- RS485 je jedna linka pro oba směry. Příkaz, který přijde ve chvíli, kdy deska sama posílá hodnotu čidla, se ztratí.
- Když neodpovídá DHCP, čeká deska při obnově adresy až 4 s, nejvýš jednou za minutu. Příkazy se opozdí.
- LED deska čte nejvýš 10 čidel na každé ze dvou sběrnic 1-Wire.
- Vstupní napětí ani odběr deska měřit neumí. Údaj o 5 V procesoru je s nepřesností asi 10 %, vypovídá hlavně o poklesu.
- Čtení jednoho čidla DS2438 zdrží program asi o 150 ms.
- Pravidelné obnovení stavu výstupů z Loxone nezahrnuje vypnutí. Příkaz, který se ztratí v síti, deska sama nepozná.
