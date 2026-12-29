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
| `web` | web LED desky po krocích: obsazená spojení, nával příkazů, kontrola routeru, Modbus při pauze (součást `scenarios`) | 5 min |
| `bench relay rychly` | program ze složky `../bench` proti simulované desce | 15 min |
| `cuts` | výpadky proudu během aktualizace: začátek, konec a náhodná místa mezi nimi | 30 min |
| `soak relay 60` | náhodný provoz, zrychlený čas, kontrola paměti a stavu výstupů | 5 min |
| `fuzz 40000 1` | náhodné vstupy s kontrolou paměti, změny bez hesla | 3 min |
| `release` | zkopíruje firmwary do `../bench/firmware` | |

Časy jsou ze dvou jader. Výpisy jednotlivých běhů jsou v `out/run/<název>/log`.

`browser.py` ovládá stránky ve skutečném prohlížeči (Playwright). Spouští se ručně proti `out/board` s portem pro web v posledním parametru.

## Soubory

- `board.c`: deska a její okolí. Parametry: firmware, DIP adresa, konec v ms, EEPROM nebo `-`, `0`, scénář, `0`, port webu.
- `soak.c`: dlouhý běh. Čas se posouvá skoky, takže projde i přetečení `millis()` po 50 dnech.
- `scenarios/`: na řádku čas v ms, událost a její parametry (`udp`, `di`, `req` s hlavičkami za `|`, `noping`, `dhcp`, `rs` = příkaz po RS485 …).
- `host/`: firmware přeložený pro počítač.

## Co simulátor neumí

- Zamykací bity a skutečné chování flash při výpadku. Napůl smazaná stránka se napodobuje náhodnými bity.
- Zpoždění a ztráty v síti, rušení na 1-Wire, elektrické zapojení desky.
- Přesný čas. Reléová deska běží asi 2,5× pomaleji než ve skutečnosti, LED deska 5×. Testy ve složce `../bench` proto v simulaci počítají čas zpomaleně (proměnná `K`). Na pomalém počítači ji zvyš.
