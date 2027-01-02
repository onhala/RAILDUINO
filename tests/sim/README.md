# Simulátor desek

Spustí **skutečný přeložený firmware** včetně původního zavaděče na simulovaném ATmega2560 (knihovna simavr). Simulovaný je i síťový čip (W5500, u LED desky W5100 se 4 spojeními), DHCP, router, čidla Dallas a dráty mezi svorkami.

## Spuštění

V Ubuntu 24.04 nainstaluj balíky z `Dockerfile` a volej `python3 run.py …`. Na Macu použij Docker, ve složce repozitáře:

```
docker build -t railduino-sim tests/sim
docker run --rm -v "$PWD":/repo railduino-sim build
docker run --rm -v "$PWD":/repo railduino-sim scenarios
```

Obraz je ověřený na Macu s Apple Silicon (aarch64) a na x86_64 v GitHub Actions. Knihovna simavr se připojuje staticky, se sdílenou verzí z Ubuntu by se nepoužil rychlý model SPI z `avr_spi_fast.c`: deska je pak pomalá a scénáře `sec` a `dbg` hlásí chyby. Jinou knihovnu nastavíš proměnnou `SIMAVR_LIBS`.

| Příkaz | Co ověří | Trvá |
|---|---|---|
| `build` | překlad obou firmwarů, velikost, rozložení paměti | 2 min |
| `scenarios` | hesla, filtr IP, ladění, zmizelý prohlížeč, první start, výpadek routeru, na LED desce RS485 a interval čidel | 7 min |
| `scenarios zbytek` | totéž bez `web`, `faults` a `led_extra`, které jdou pustit zvlášť a souběžně | 6 min |
| `web` | web LED desky po krocích: obsazená spojení, nával příkazů, kontrola routeru, Modbus při pauze (součást `scenarios`) | 5 min |
| `bench relay rychly` | program ze složky `../bench` proti simulované desce | 15 min |
| `cuts` | výpadky proudu během aktualizace: začátek, konec a náhodná místa mezi nimi | 30 min |
| `upgrades` | každá vydaná verze ze složky `vydane` se přes web aktualizuje na novou a zpátky, heslo i nastavení musí zůstat. Jen část: `upgrades relay`, `upgrades 22122026.5` | 30 min |
| `settings led` | výpadek napájení při každém zápisu hesla a nastavení do EEPROM, i s napůl zapsaným bajtem. Potom platí staré heslo, nové, nebo deska ohlásí ztrátu | 10 min |
| `wear led 60` | dlouhý běh, při kterém se počítají zápisy do EEPROM: bez změny nastavení nesmí být žádný | 5 min |
| `limits` | volná RAM, velikost a nejdelší průchod programu se nesmí zhoršit proti `meze.json`. Po záměrné změně `limits ulozit` | 2 min |
| `soak relay 60` | náhodný provoz, zrychlený čas, kontrola paměti a stavu výstupů | 5 min |
| `fuzz 40000 1` | náhodné vstupy s kontrolou paměti, změny bez hesla | 3 min |
| `release` | zkopíruje firmwary do `../bench/firmware` | |

Časy jsou ze dvou jader. Výpisy jednotlivých běhů jsou v `out/run/<název>/log`.

`web_click.py` prokliká web LED desky ve skutečném prohlížeči: telefon i počítač, česky i anglicky, asi půl minuty. Stačí Python a prohlížeč (Playwright headless shell, Chromium nebo Chrome), běží proti ukázkovým datům. Starší `browser.py` (Playwright) platí jen pro reléovou desku a spouští se ručně proti `out/board` s portem pro web v posledním parametru.

`web_safari.py` dělá totéž v jádru Safari (WebKit) a přidává dvě věci: kolikrát se při práci otevře přihlašovací okno a skutečný výběr souboru `.hex` a `.bin` z disku. Jen na Macu s nástroji příkazové řádky od Applu, asi 2 minuty. Safari se nemusí povolovat ani otvírat, okno není vidět a uložená hesla ani historie se nepoužijí. Pomocný program `safari.swift` si přeloží sám. Nabídku souborů a přihlašovací okno přímo v iPhonu ověří jen telefon. `web_safari.py prihlaseni URL heslo` projde přihlášení na simulované nebo zkušební desce, nic na ní nemění.

## Na GitHubu

Každý pull request, který mění firmware nebo testy, pustí všechny sady z tabulky souběžně, zkrácenou noc LED desky a web v Chrome i v jádru Safari. V neděli v noci běží totéž nad hlavní větví s delším během. Náhodné vstupy používají číslo běhu, zopakuješ je třeba `fuzz 40000 57`. Seznam je v `.github/workflows/firmware.yml`.

## Soubory

- `board.c`: deska a její okolí. Parametry: firmware, DIP adresa, konec v ms, EEPROM nebo `-`, `0`, scénář, `0`, port webu.
- `soak.c`: dlouhý běh. Čas se posouvá skoky, takže projde i přetečení `millis()` po 50 dnech.
- `vydane/`: přeložené firmwary vydaných verzí, které umí aktualizaci přes web. Chybí reléová `22122026.2`: v simulátoru se zasekne už po prvním startu a týž den ji nahradila `.3`. Po vydání přidej další: `gzip -9nc out/led.bin > vydane/led_VERZE.bin.gz`.
- `scenarios/`: na řádku čas v ms, událost a její parametry (`udp`, `di`, `req` s hlavičkami za `|`, `noping`, `dhcp`, `rs` = příkaz po RS485 …).
- `host/`: firmware přeložený pro počítač.

## Signál LED a měření rychlosti

- LED deska: `board.c` čte signál všech 16 výstupů WS2811, vypíše změny barvy a každou odchylku časování hlásí jako `!!!`. Platí to v každém scénáři.
- S `PROF=od,do` (ms) uloží simulátor do `prof.out`, kolik taktů procesor strávil na které adrese. `prof.py cas` ukáže nejnáročnější funkce.

## Pokrytí

Sady spuštěné s `-e PROF=0,1e9` nechají `prof.out` ve složce každého běhu `out/run/*/`. `prof.py pokryti firmware.elf prof.out ...` je sečte a vypíše funkce, které se nespustily vůbec nebo jen zčásti. Měří se instrukce, ne řádky zdrojového kódu. Běhy obou desek nemíchat.

## Poruchy

`run.py faults` (je i ve `scenarios`) zkouší LED desku s poruchami, které se na stole vyrábějí těžko. Příkazy do scénáře:

- `owbus 1 short | open | noise N | ok`: zkrat, odpojená sběrnice, každý N-tý přečtený bit špatně, v pořádku
- `owcut N`: čidlo N se odpojí uprostřed čtení
- `owadd 1 101122334455 23.5`: další čip, i jiného typu (`10` = DS18S20, `3a` = DS2413)
- `net empty | junk N | long N | zero N`: prázdný, náhodný, dlouhý a nulový paket na port příkazů
- `light MS`: kolikrát modrá kontrolka blikla za posledních MS ms
- `lag A B`: každý TCP paket se potvrdí až za A až B ms, jako v pomalé síti se ztrátami
- `dhcpbad 1..5`: odpověď DHCP uříznutá, pro jiný dotaz, s vadnou délkou, odmítnutá, poslaná dvakrát, `6` náhodný obsah, `0` zase v pořádku
- `from 192.168.50.66`: další požadavky a příkazy přijdou z této adresy
- `mb 00 01 …`: dotaz Modbus TCP po bajtech. S `lag 900000 900000` se chová jako klient, který nečte odpovědi
- `vcc 3800`: napětí procesoru v mV, `flip ADRESA`: poškozený bit firmwaru
- `chip x`: síťový čip zapomene nastavení, procesor běží dál
- `net0 x`, `net1 x`: výpadek a návrat sítě, `poke ADRESA HODNOTA`: 32bitová proměnná v RAM (test přetečení `millis()`)

`run.py faults f_lock f_modbus` spustí jen vybrané běhy, `fuzz` posílá náhodné zprávy i do Modbus RTU na RS485.

## Co simulátor neumí

- Zamykací bity a skutečné chování flash při výpadku. Napůl smazaná stránka se napodobuje náhodnými bity.
- Přesné chování TCP při ztrátách (napodobuje se jen pozdní potvrzení) a elektrické zapojení desky. Rušení na 1-Wire je jen zjednodušené (vadné bity).
- Přesný čas. Reléová deska běží asi 2,5× pomaleji než ve skutečnosti, LED deska 5×. Testy ve složce `../bench` proto v simulaci počítají čas zpomaleně (proměnná `K`). Na pomalém počítači ji zvyš.

**Zamčený zavaděč z roku 2013:** `boot2013.bin` je kód přečtený z tovární desky. Je to `stk500boot` od Petera Fleuryho upravený pro Arduino, licence GPL-2.0 nebo novější, [zdrojový kód](https://github.com/arduino/ArduinoCore-avr/tree/master/bootloaders/stk500v2). Aktualizaci s ním vyzkouší `BOOT=/repo/tests/sim/boot2013.bin LOCK=0xCF python3 run.py cuts` a `… run.py bench led aktualizace`. `LOCK` napodobí zámek: zavaděč nejde z firmwaru přečíst a zapnutá přerušení v něm ohlásí chybu.
