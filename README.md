# Railduino – firmware s webem, laděním a aktualizací po síti

[![Testy firmwaru](https://github.com/onhala/RAILDUINO/actions/workflows/firmware.yml/badge.svg)](https://github.com/onhala/RAILDUINO/actions/workflows/firmware.yml)
[![Dokumentace](https://img.shields.io/badge/dokumentace-online-blue.svg)](https://onhala.github.io/RAILDUINO/)
[![Licence](https://img.shields.io/badge/licence-GPL--3.0-green.svg)](LICENSE)
[![Loxone](https://img.shields.io/badge/integrace-Loxone-orange.svg)](https://www.loxone.com)

Upravený firmware pro desky **Railduino**, vzdálené vstupy a výstupy pro Loxone a další řídicí systémy. Vychází z projektu [PavSedl/RAILDUINO](https://github.com/PavSedl/RAILDUINO), jehož autorem je Ing. Pavel Sedláček. Tohle je nezávislá odbočka, ne oficiální firmware výrobce.

> **In English:** An independent fork of the Railduino firmware (Arduino Mega 2560 I/O modules for Loxone). It adds a password-protected web interface, a live message log, firmware updates over the network and many reliability fixes, tested in a board simulator. The LED firmware is also tested on a real module, the relay firmware not yet. The LED module web is in English too, and so is the [user manual](https://onhala.github.io/RAILDUINO/).

![Webová stránka LED desky s ukázkovými daty](docs/media/led_web_prehled.png)

## Proč tahle odbočka vznikla

- **LED deska zlobila.** Plynulé rozsvěcení a zhasínání LED se po několika dnech běhu začalo trhat. Čas se počítal v desetinných číslech a ta na tomhle procesoru s dobou běhu ztrácejí přesnost.
- **Opravy se k ní nedostaly.** Firmware LED desky je samostatný soubor. Kontrola čidel, hlídač zaseknutí (watchdog) i kontrola sítě z reléové desky v něm chyběly.
- **Návrhy zůstaly bez odezvy.** V prosinci 2026 jsem opravy nabídl do původního projektu ([#6](https://github.com/PavSedl/RAILDUINO/pull/6), [#7](https://github.com/PavSedl/RAILDUINO/pull/7)). Odpověď nepřišla, tak jsem je po necelých dvou týdnech stáhl a pokračuju tady.
- **Deska je v rozvaděči.** Nový firmware šel nahrát jen kabelem USB. Chtěl jsem ho měnit po síti, bez rozebírání a bez programátoru.
- **Nebylo vidět, co se děje.** Když něco nereagovalo, nešlo snadno poznat, jestli příkaz z Loxone vůbec dorazil. A web reléové desky mohl ovládat kdokoli v síti, protože neměl heslo.

## Co je navíc proti původnímu firmwaru

Srovnání s verzí 2.1 z 13. 11. 2026, ze které odbočka vychází.

| | LED deska | Reléová deska |
|---|---|---|
| Webová stránka | nová, česky a anglicky, i pro telefon | původní, doplněná |
| Heslo a povolená adresa Miniserveru | ano | ano |
| Záznam přijatých a odeslaných zpráv | ano | ano |
| Pozastavení příkazů z Miniserveru při zkoušení | ano | ano |
| Aktualizace firmwaru přes web | ano | ano |
| Pravidelná zpráva o stavu a poruchách do Loxone | ano | zatím ne |
| Hledání nových čidel 1-Wire bez restartu | ano | zatím ne |
| Hlídání 5 V, chybějících 24 V a poškozeného firmwaru | ano | zatím ne |

**Hlavní opravené chyby**

- **LED:** trhané dýchání po dnech běhu a čtvrtá číslice příkazu `blk`, která se na výstupech 10 až 16 ztrácela.
- **Čidla na LED desce:** DS18B20 na druhé sběrnici se nikdy nečetla, adresy se špatným kontrolním součtem prošly a víc než 10 čidel přepsalo cizí paměť.
- **Síť:** výpadek routeru nebo DHCP desku nezablokuje, čekající příkazy se neztratí a poškozená zpráva program nezacyklí.
- **Web:** prohlížeč, který zmizí uprostřed načítání, desku nerestartuje.
- **Modbus:** některé dotazy přepisovaly cizí paměť nebo desku zastavily.
- **První start** s prázdnou pamětí nastavení.

**Na co si dát pozor při přechodu z původního firmwaru**

- Příkazy a zprávy čidel pro Loxone mají stejný zápis jako dřív.
- LED deska má **Modbus TCP ve výchozím stavu vypnutý**, zapíná se na webu. Čidla měří po 60 s místo 30 s, i to jde na webu změnit.
- Skripty, které na reléové desce volají `/command`, musí nově poslat heslo a hlavičku `X-Railduino: 1`.

Podrobnosti a omezení, která zůstávají, jsou v [bezpečnostní kontrole](design/bezpecnostni-kontrola.md).

## V jakém je to stavu

| Deska | Verze v `master` | Vyzkoušeno |
|---|---|---|
| LED | `22122026.8.4.1` | v simulátoru i na skutečné desce na stole, osmihodinová noční zkouška bez chyby (194 ze 194 částí) |
| Reléová | `22122026.6` | zatím jen v simulátoru, zkouška na stole se chystá |

Cílem je společný firmware a stejný web pro obě desky. Používáš ho na vlastní odpovědnost, **vyzkoušej ho nejdřív na stole, ne v rozvaděči**.

## Instalace

> [!IMPORTANT]
> Soubory `.hex` přímo ve složce `FW` jsou **původní firmware** bez úprav z tohoto repozitáře.

1. **Sestav firmware.** Stačí Docker:

   ```bash
   docker build -t railduino-sim tests/sim
   ```

   ```bash
   docker run --rm -v "$PWD":/repo railduino-sim build
   ```

   Výsledek je `tests/sim/out/led/led.ino.hex` a `tests/sim/out/relay/relay.ino.hex`. Postup pro Arduino IDE je v [FW/README.md](FW/README.md#překlad).
2. **Poprvé ho nahraj přes USB.** Původní firmware aktualizaci po síti neumí.
3. **Hned nastav heslo** na webu desky. Do té doby je web jen pro čtení a první heslo může nastavit kdokoli v síti.
4. **Další verze** nahraješ v prohlížeči na stránce `/update`.

> [!WARNING]
> Výpadek napájení v jednom krátkém okamžiku instalace (dvakrát asi 9 ms) desku zastaví a pomůže jen nahrání přes USB. Měj po ruce kabel a neaktualizuj za bouřky.

Web používá nešifrované HTTP. Nezpřístupňuj ho z internetu.

## Dokumentace

- [Uživatelský návod](https://onhala.github.io/RAILDUINO/) (anglicky): zapojení, web, příkazy UDP, Modbus a příklady pro Loxone
- [Vývoj firmwaru](FW/README.md): překlad, paměť, kontrolky, jak funguje aktualizace přes web
- [Testy](tests/README.md): simulátor a zkouška na stole
- [Rozhodnutí](design/rozhodnuti.md) a [noční zkoušky](design/nocni-zkousky.md)
- [Bezpečnost](SECURITY.md)

Chybu nebo nápad napiš do [Issues](https://github.com/onhala/RAILDUINO/issues). S hardwarem, zárukou a původním firmwarem se obrať na [výrobce](https://onhala.github.io/RAILDUINO/about/).

## Autoři a licence

- **Původní firmware, návod a hardware:** Ing. Pavel Sedláček, [SEDtronic.eu](http://sedtronic.eu), © 2019–2026
- **Úpravy a nové části v tomto repozitáři:** Ondřej Hala ([onhala](https://github.com/onhala)), © 2026–2027, část kódu vznikla s pomocí AI

Firmware má licenci [GPL-3.0](LICENSE) nebo novější, stejně jako původní. Převzaté knihovny mají vlastní licence, přehled je ve [FW/LIBS](FW/LIBS/README.md).

> [!WARNING]
> **Jen pro nekomerční použití, dokud se nevymění jedna knihovna.** Čidla DS2438 čte převzatá knihovna, jejíž [licence](FW/LIBS/DS2438/LICENSE) komerční použití nedovoluje a s GPL se neslučuje. Týká se to firmwaru obou desek i původního projektu. Než ho použiješ komerčně nebo budeš šířit dál, knihovnu nahraď. Pomoc s náhradou je vítaná.
>
> *Non-commercial use only for now: the bundled DS2438 library does not allow commercial use, which also conflicts with the GPL. A replacement is planned and contributions are welcome.*
