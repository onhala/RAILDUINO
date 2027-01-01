# Návrh webu a jeho provozu pro 22122026.5

Stav: schváleno a naprogramováno v 22122026.5. Zdroj stránky je ve [FW/web](../FW/web), [web-navrh.html](web-navrh.html) je původní klikací ukázka.

**Zásada:** řízení má vždy přednost. Web smí být pomalý, nikdy nesmí zdržet příkaz, LED ani čidla.

## Naměřený dnešní stav (22122026.4)

| Co | Kolik |
|---|---|
| Hlavní stránka | 8 253 B, 0,19 s |
| Stav `/status` | 882 B, asi 0,046 s, každé 3 s z každé otevřené záložky |
| Posílá se pokaždé | i názvy, adresy a nastavení, které se nemění |
| Skrytá záložka | ptá se dál (prohlížeč ji nanejvýš přibrzdí) |
| Kontrola routeru | při dotazech webu selhává a pokaždé zastaví desku na 1 s |

## Pravidla pro desku

1. **Kontrola routeru nečeká:** ping se odešle a odpověď se vyzvedne v dalších průchodech. Socket si půjčí od odesílání UDP; odeslání zprávy ping ukončí. Příjem UDP se kvůli pingu nikdy nezavře (dnes ano, po pěti vynechaných kontrolách).
2. Ping běží pořád, aby byla chyba vidět. Neúspěch se ale nepočítá, když s deskou někdo prokazatelně komunikuje (příkaz do 330 s nebo web do 60 s).
3. **Celé webové spojení je stavový automat:** čtení požadavku, odeslání i zavření po krocích, mezi nimi příkazy. Cíl byl 5 ms na průchod, naměřeno je nejvýš asi 9 ms. Výjimky: zápis stránky paměti při aktualizaci (asi 32 ms) a uložení hesla.
4. Proměnlivé odpovědi do 2 kB se připraví a pošlou najednou, aby se data mezi kousky nezměnila.
5. Nečinné spojení se po 2–3 s zavře. Prohlížeče si je otevírají dopředu a dvě by dnes web zablokovala.
6. Při návalu příkazů deska odpoví krátce HTTP 503 s důvodem.
7. Žádné trvalé spojení (WebSocket, SSE): síťový čip má jen 4 spojení.
8. **Paměť:** v běžném provozu zbývá asi 700 B, jen při ověření hesla (první přihlášení po startu a změna) krátce asi 300 B. Pod 250 B varuje Ladění, pod 200 B noční zkouška. Dlouhý požadavek před přihlášením deska odmítne, aby se s ověřením hesla nesešel.

## Pravidla pro prohlížeč

1. Stránka zůstane v mezipaměti a prohlížeč se jen zeptá, zda platí (`no-cache` + ETag z typu desky, verze a sestavení). Po aktualizaci se sama načte nová. Posílá se komprimovaná s uvedenou délkou.
2. Nastavení se načte při otevření a po změně, pravidelně jen krátký živý stav.
3. Dotaz po 5 s, po 2 minutách bez dotyku po 15 s, ve skryté záložce vůbec. Další až po odpovědi na předchozí.
4. **Výjimka Ladění:** záznam se čte po 1 s i ve skryté záložce, protože technik má přitom otevřený Loxone Config a deska si pamatuje jen 30–45 zpráv. Zmeškané se vypíšou.
5. Při neúspěchu pauzy 2, 4, 8, 16 a 30 s. Animace a vtipy běží jen v prohlížeči.

## Proč dnes selhává kontrola routeru

Příčina není prokázaná. `.5` zapíše číslo spojení a stav čipu před pingem a po něm a rozliší tyto možnosti:

| Možnost | Jak se pozná |
|---|---|
| Po webovém spojení zůstanou v čipu rozešlé ukazatele a odejdou stará data (nejspíš) | po otevření se liší TX_RD a TX_WR nebo není volných 2 048 B |
| Router neodpoví na ARP | příznak TIMEOUT po prodloužení čekání na 2 s |
| Odpověď přijde, ale čte se ze špatného místa | přijatá data beze shody |

Dřívější pokus s nečinným spojením nic nedokazuje: obsadil poslední volné spojení a deska kontrolu jen přeskakovala.

## Pro koho web je

Nástroj pro toho, kdo desku zprovozňuje a pak s ní pracuje v Loxonu. Není to ovládání domácnosti: deska zná jen čísla výstupů a jejich význam určuje Loxone.

- **Poznámka k výstupu** žije jen v otevřené záložce prohlížeče. Do desky se neukládá, aby se nerozešla s názvy v Loxonu. Dnešní ukládání názvů LED a AO do desky proto z webu záměrně zmizí.
- **Srozumitelné pro oba:** nejdřív jednou větou co se děje a proč, pak co s tím, technické údaje v rozbalovacím řádku.
- **Humor** nikdy v Ladění a Aktualizaci, při pauze, chybě, restartu ani u varování. Jediná výjimka: když deska neodpovídá nebo je počítač bez sítě, je pod vysvětlením tlačítko s minihrou. Sama se nespustí a skončí, jakmile se deska ozve.
- **Která deska to je:** v domě jich bývá víc. Hlavička i název záložky začínají adresou a popisem (`rail15 · popis`), nebezpečné kroky se ptají s názvem desky. Bez popisu web nabídne ho doplnit.
- **Najít desku:** obě kontrolky na desce (vývody 13 a 17) se 30 s rychle střídají, web odpočítává a umí to ukončit. Že je druhá kontrolka vidět, ověřit na desce.
- **Staré názvy výstupů** uložené dřívějším webem nová verze ukáže k opsání a po potvrzení smaže.
- **Pauza Miniserveru:** Modbus TCP zůstane čitelný, odmítne se jen zápis (dnes se odpojí celý).
- **Nákres desky** v Přehledu má svorky ve stejném pořadí jako skutečná krabička na DIN liště. Výstupy ukazují stav a jde na ně klepnout.
- **Rozmítání napětí** se potvrzuje celým rozsahem najednou. Běžící test je vidět na každé stránce i se zbývajícím časem a jde odtud ukončit.
- **Základní nastavení** vyžaduje současné heslo i potvrzení, protože po něm je deska v síti otevřená.
- **Bez hesla** jsou všechny ovládací prvky zamčené a u každé části je tlačítko, které vede přímo na nastavení hesla. Psát jde jen heslo a poznámky v záložce.
- **Dýchání LED** se volí jako vypnuto, pomalu, středně, rychle nebo vlastní čas v sekundách pro celý nádech a výdech. Příkaz `blk` se nemění, dál bere polovinu času v ms. LED se stejným časem dýchají na jedné desce spolu. Když se časy liší, web to napíše a nabídne je sjednotit. Dvě různé desky mají každá své hodiny a časem se rozejdou.
- **Analogové výstupy se potvrzují:** posuvník napětí jen připraví, na desku se pošle až po potvrzení s číslem výstupu a hodnotou. Stejně se ptá i zkušební příkaz `ao`. Příkazy z Miniserveru se provádějí hned. Napětí jde nastavit šoupátkem nebo napsat ve voltech, hodnota mimo 0 až 10 V se neodešle.
- **DIP přepínače** v Nastavení: poloha, význam a odkaz na dokumentaci výrobce. Osmý přepínač procesor nevidí. Bez 24 V se přepínače čtou špatně: web to napíše nahoře na každé stránce a polohy neukazuje.
- **Kontrolky na desce** mají v Nastavení vysvětlivku, zvýrazněný je současný stav. LED výstupy se k signalizaci nepoužívají, jsou to světla v domě.
- **Čidla** po sběrnicích, od pěti čidel v úsporném výpisu. V nákresu je jejich počet a rozsah teplot.
- **Důvod čekání se nesmí hádat:** že má deska napilno, web tvrdí jen tehdy, když to deska sama napsala (HTTP 503 s důvodem). Když nepřijde nic, řekne, že důvod nezná.
- **Jazyk** se zvolí podle prohlížeče, volbu z hlavičky si prohlížeč pamatuje. Každý jazyk je jeden soubor textů (`FW/web/lang/cs.json`, `en.json`); nový vznikne překladem anglického a sestavení ho samo přidá do výběru. Chybějící text nahradí angličtina a sestavení na něj upozorní. Které jazyky se do desky nahrají, se volí při sestavení. Hlášky desky chodí jako kódy a překládá je prohlížeč.
- **Vzhled** vlastní: klidné dlaždice, zelený akcent, světlý i tmavý režim. Bez loga, písma, ikon a rozvržení Loxone.

## Stavy spojení

| Stav | Kdy | Zobrazení |
|---|---|---|
| čekání | dotaz trvá přes 1 s | jen text v hlavičce |
| první neúspěch | 3 s | oranžový štítek, hodnoty označené časem, ovládání zamčené |
| deska neodpovídá | druhý neúspěch, asi 8 s | červený štítek s běžícím časem a karta: co se děje, od kdy, co udělat |
| počítač bez sítě, odmítnuté heslo | hned | karta s vlastním postupem |
| deska má napilno | druhá odpověď 503 | karta, že se nemusí nic dělat |
| restart z webu | hned, po 60 s přejde na „neodpovídá“ | karta |
| návrat | hned | zelená karta s délkou výpadku a případným restartem, ovládání se odemkne po 1 s |

Příkazy zadané bez odpovědi se samy neopakují a web řekne, že neví, jestli se provedly.

## Co dnešní web umí a kde to bude

| Dnes | Nově |
|---|---|
| Adresa, IP, brána, MAC, verze, doba běhu, popis | hlavička, Nastavení → Údaje o desce, Ladění → Zdraví |
| LED 1–16: barva, jas, dýchání v ms, test, nápověda UDP | Přehled |
| AO 1–12: hodnota 0–255 a volty | Přehled |
| Názvy LED a AO v desce | záměrně nahrazeno dočasnou poznámkou |
| Čidla: sběrnice, ID, teplota, vlhkost, světlo, napětí, chyby čtení, víc než 10 čidel | Přehled, navíc čas měření |
| Cyklus 1-Wire, Modbus TCP, popis | Nastavení |
| Heslo, režim jen pro čtení bez hesla | Nastavení, upozornění na každé stránce |
| IP Miniserveru, použít poslední, poslední příkaz, odmítnuté, varování před neznámou adresou | Nastavení |
| Restart s potvrzením | Nastavení |
| Pauza Miniserveru 5/15/60 min, ukončení, upozornění | Ladění, upozornění na každé stránce |
| Zkušební příkaz | Ladění |
| Záznam: 7 sloupců, filtr druhu a textu, zastavit, vymazat, CSV, počet a zmeškané | Ladění |
| Paměť, halda, průchody za s, nejdelší průchod a část, restarty a důvod | Ladění → Zdraví |
| Aktualizace: soubor, kontrola typu a délky, průběh, výsledek | Aktualizace |

## Aktualizace přes web: otevřený problém

**Do vyřešení nespouštět `/update` na žádné desce, ani s `.3` a `.4`.** Dá se čekat, že se deska při prvním zkušebním zápisu zasekne a pomůže jen vypnutí napájení.

- **Zamčený zavaděč.** Zámek `0xCF` (běžné tovární nastavení Arduina, přečteno na jedné desce) zakazuje aplikaci zavaděč číst a podle datasheetu vypíná přerušení, dokud zavaděč běží. Otisk ani dnešní návrat přes přerušení watchdogu proto nemohou fungovat. Na skutečné desce nevyzkoušeno, simulátor zámek nenapodobuje.
- **Chyba v instalaci.** `copier.c` nastaví adresu mazání jen před prvním pokusem, zavaděč ji po zápisu zvýší. Opakovaný pokus by smazal sousední stránku. Opravit i v reléovém firmwaru.
- **Cesta bez přerušení nalezena 31. 12. 2026:** když je `r7` nenulové, zavaděč po zápisu skočí na adresu 0 a RAM nechá být. Celá instalace prošla v simulátoru na zavaděči přečteném z desky. Podrobnosti jsou v `boot2013.h`, postup na stole v [zkouska-aktualizace-pres-web.md](zkouska-aktualizace-pres-web.md).
- Starý zavaděč z roku 2013: zápis stránky od `0x3F89E`, data `Y+11`, adresa zápisu `Y+0x120`, mazání `Y+0x132`, rámec aspoň `0x13A` bajtů.
- **Výměna zavaděče se dělat nebude** (rozhodnuto 29. 12. 2026): vyžadovala by ISP programátor a fyzický zásah do každé desky. Když se nepotvrdí cesta bez přerušení, zůstane nahrávání přes USB.
- **Když to deska neumí,** web to řekne hned, bez zkušebního zápisu: „Tahle deska neumí aktualizaci přes web, použij USB.“

## Jak se pozná, že je hotovo

Stejný test s otevřeným a zavřeným webem: žádné hlášení o routeru, žádný reset sítě, nejdelší průchod programem srovnatelný (dnes bez webu 0,17 s) a žádný ztracený příkaz.

## Rozsah

`.5` se týká LED desky. Reléová má ve flash volných jen asi 5 kB, stejný web dostane později po samostatném rozboru. Postup je v části [Reléová deska](#reléová-deska-převzít-vše-z-led-verze).

## Rozpracovaná verze (22122026.8)

Pořadí a podmínky jsou v [plan-22122026.8.md](plan-22122026.8.md). Ještě se do ní bude přidávat, nenahrávat do desek. Před nahráním pustit všechny sady v `tests/sim`.

- **Hotovo:** zámek přihlášení říká, že se pokusy sčítají ze všech zařízení. Zámek i zrušené přihlášení ukazují, jak smazat zapomenuté heslo na desce.
- **Zbývá: opravy a vylepšení ze zátěžové zkoušky `.7`** (30. 12. 2026, 8 hodin). Výsledek: 161 ze 161 dokončených částí v pořádku, poslední část přerušilo ruční vypnutí desky v 18:27, není to chyba. Projít celý výsledek, nejen chyby. Chyby opravit jako první a ke každé přidat test, který ji hlídá. Zatím k prověření:
  - Vyřešeno: zpoždění 1,0 až 1,1 s u webu není zdržení desky. Je to opakovaný pokus počítače o spojení po 1 s, když deska nemá volné spojení (má jen 4). Příkazy to nezdrží. Rozložení časů tomu odpovídá, záznam síťového provozu nebyl.
  - Nad 200 příkazů/s se příkazy ztrácejí (při 250/s asi 10 %). Zjistit, jestli jde strop levně zvednout.
- **Zbývá: výběr typu čidla DS2438 na webu** (schváleno 31. 12. 2026). Deska typ poznat nemůže: čip pošle jen sériové číslo, teplotu a dvě napětí. Web dnes u každého píše vlhkost a světlo, i když to platí jen pro některé moduly Unica.
  - Volby: **nevybráno** (výchozí, teplota a obě napětí), **Unica: vlhkost a světlo**, **Unica: jen vlhkost**, **Unica: analogový nebo digitální vstup** (zatím jako napětí, přepočet až po ověření na modulu `VD`).
  - Změřená napětí jsou vidět vždy. U přepočtu je i použitý vzorec, aby šel opsat do Loxone Configu: vlhkost `25 * VAD - 12,5` %, světlo `VSENS * 4000` lx.
  - Volba platí jen v otevřené záložce jako poznámky (`sessionStorage`, podle sériového čísla čidla). Deska nic neukládá, zprávy do Loxone ani Modbus se nemění.
  - Typy jsou v jedné tabulce v `app.js`, nový typ je jeden řádek. Cizí moduly se přidají až po ověření na skutečném kusu, mají jiné vzorce.
  - Moduly bez `S` v označení nejspíš světlo neměří: tři takové na stole hlásily 0 V i při rozsvícení, dva `VSL+` 0,16 až 0,19 V.
- **Zbývá: neznámé čipy na 1-Wire.** `lookUpSensors()` i `searchNewSensors()` berou vše kromě DS2438 (`0x26`) jako DS18B20, takže třeba ze spínače nebo DS18S20 (`0x10`) může jít nesmyslná teplota.
  - Jako teploměr číst jen čipy, které kód opravdu umí: DS18B20 (`0x28`), další jen po ověření převodu.
  - Neznámý čip ukázat na webu jako „tohle čidlo deska neumí“ a neposílat z něj žádnou teplotu. Nesmí posunout pořadí ostatních čidel, řídí se jím registry Modbus.
  - Přidat test do simulátoru.
- **Zbývá: diagnostika 1-Wire** (přidáno 31. 12. 2026). Pro každou sběrnici a každé čidlo říct, co je špatně a co s tím.
  - **Sběrnice:** v pořádku / zkrat nebo vodič držený v nule / vodič je v klidu nahoře, ale nikdo neodpovídá (odpojený kabel nebo čidla bez napájení). Dnes `OneWire::reset()` vrací v obou případech 0, rozlišit čtením vodiče po uvolnění.
  - **Klidové napětí vodiče:** obě sběrnice jsou na vývodech 63 a 64, což jsou zároveň analogové vstupy A9 a A10. Měření trvá asi 0,1 ms. Přesnost a zapojení ochran ověřit multimetrem na stole, do té doby jen jako orientační údaj.
  - **Čidlo:** počet dobrých čtení, bez odpovědi (samé jedničky) a poškozených (nesedí kontrolní součet). Poškozená data ukazují na rušení, dlouhý kabel nebo špatný spoj, žádná odpověď na odpojení.
  - **Vzory odjinud** (prověřeno 31. 12. 2026):
    - [Loxone 1-Wire Extension](https://groups.google.com/g/loxone-english/c/1zPXXG_1dOc) vypisuje u každého čidla počet dotazů, chyb kontrolního součtu a „85 Degree Problems“. Převzít stejné tři údaje, technik je zná. Uživatelé si tam stěžují, že při mrtvé sběrnici zůstane viset poslední hodnota, proto stáří hodnoty ukazovat zřetelně.
    - [FreeBSD](https://manpages.debian.org/testing/freebsd-manpages/ow_temp.4freebsd.en.html): pár chyb kontrolního součtu je běžných, hodně jich znamená rušení, kabeláž nebo moc čidel. Ukazovat tedy podíl z počtu čtení, ne jen počet, a neplašit kvůli jedné chybě.
    - [Tasmota](https://tasmota.github.io/docs/DS18x20/) i [ESPHome](https://esphome.io/components/sensor/dallas_temp/): čidlo určuje jeho adresa, pořadové číslo se při výměně posune.
    - **85 °C** je hodnota DS18B20 po zapnutí. Opakovaně znamená výpadky napájení čidla. Počítat zvlášť. Skutečných 85 °C se od chyby nedá odlišit, proto jen upozornit a zprávy do Loxone neměnit.
    - Souhrnné „zdraví v procentech“ nepřebírat, váhy jsou jen něčí odhad.
  - **Tlačítko „Prohledat znovu“** a seznam nalezených čipů s typem, i neznámých.
  - **Nejde zjistit:** místo závady na kabelu ani odběr. Web to nesmí předstírat.
  - Měří se jen při běžném čtení a po krátkých krocích, příkazy nesmějí čekat déle než dnes (asi 170 ms jedno čidlo). Zprávy do Loxone se nemění.
- **Zbývá: přehlednější web** (všech osm bodů schváleno 31. 12. 2026, kontrola v náhledu na telefonu a na počítači, z pohledu elektrikáře a člověka, který ladí Loxone). Dělat až po úspoře místa.
  1. **Rozmítání napětí:**
     - Přejmenovat na „Zkouška rozsahu“, tlačítko ukazuje nastavené napětí: „Vyzkoušet 0 až 10 V“. Rozmítání je slovo z laboratoře.
     - Spouštět přímo u vybraného výstupu, ne samostatným formulářem s dalším výběrem výstupu.
     - Výchozí je jedno tlačítko: 0 až 10 V, 20 s tam a 20 s zpět, 5 minut. Vlastní hodnoty jsou pod tlačítkem „Nastavit napětí a čas“ hned vedle, sbalený text uživatel přehlédl. Potvrzení zůstane.
     - Dnes se po spuštění na telefonu u formuláře nic nezmění a „Ukončit test“ je o několik obrazovek výš. Místo „Spustit“ se má na stejném místě ukázat „Zastavit“, aktuální napětí a zbývající čas. Oznámení nahoře zůstane pro ostatní stránky.
     - Napsat, že test ukončí i ruční změna výstupu.
  2. **Analogové výstupy ovládat jako LED:** 12 dlaždic s číslem a napětím, po klepnutí jeden panel s nastavením. Na telefonu mají dnes i s testem přes 2 000 bodů na výšku.
  3. **Číslo výstupu nesmí zmizet:** „AO 1“ je dnes jen šedá nápověda v poli poznámky, po napsání poznámky není vidět.
  4. **Přehled začne odpovědí, jestli deska slyší Miniserver:** poslední příkaz, odkud a kdy přišel, a odkaz do záznamu zpráv.
  5. **Ladění:** nejdřív záznam zpráv a zkušební příkaz, potom pauza a zdraví desky. „Ukončit pauzu“ ukázat jen během pauzy.
  6. **LED:** jas má posuvník i samostatné pole pod sebou, spojit do jednoho řádku.
  7. **Chybějící popis desky** připomínat velkým rámečkem jen v Přehledu, ne na každé stránce.
  8. **Základní nastavení:** dlouhý odstavec rozdělit na „co se smaže“, „co zůstane“ a „jak bez hesla“.
- **Hotovo v simulátoru, zbývá deska: ušetřit místo ve flash.** LED firmware 120 468 → 97 840 B, do limitu zbývá 24 016 B. RAM: nejmenší volná v krátkém testu 688 → 1 882 B.
  - Místo 16 kopií z FastLED vysílá do LED jedna funkce `sendLed()` (`FW/LIBS/RailduinoLed`). Signál je v simulátoru na takt stejný na všech výstupech. **Ověřit pohledem na skutečné desce na všech 16 výstupech.**
  - Příkazy se čtou bez `String`. 6 milionů náhodných příkazů dalo stejný výsledek jako dřív.
  - Analogové výstupy se zapisují jen při změně, jeden se vždy obnoví navíc.
  - Dávka 40 příkazů: 90 → 61 ms. Skutečný strop (dřív asi 200/s) změřit na desce.
  - Reléový firmware beze změny, zbývá mu 1 668 B.
- **Zbývá: prověřit aktualizaci přes web i se zamčeným zavaděčem z roku 2013** (`Compiled on Mar 7 2013`, zámek `0xCF`). Podklady jsou výš u bodu Zamčený zavaděč. Přes web ji na takové desce nespouštět, dokud neprojdou kroky 1 až 3.
  1. **Rozbor:** potvrdit na kódu zavaděče cestu bez přerušení, tedy nechat ho dokončit zápis a převzít řízení na `0x20000`. Zjistit, jestli zápis zvládne i kopírka a co se stane po výpadku v každém kroku.
  2. **Simulátor:** přidat tento zavaděč, chování zámku (zavaděč nejde z aplikace číst, přerušení jsou v něm vypnutá) a sadu `cuts` s výpadky napájení.
  3. **Oprava kopírky:** opakovaný pokus v `copier.c` může smazat sousední stránku, viz výš. Týká se i reléového firmwaru.
  4. **Deska na stole:** nejdřív jedna volná stránka, potom celá aktualizace tam a zpět, nakonec výpadek 24 V během instalace. Záchrana je nahrání přes USB, to zavaděč nepřepisuje.
  - Když se cesta nepotvrdí, zůstane nahrávání přes USB a web to dál řekne předem.
- **Zbývá: lepší simulátor** (schváleno 31. 12. 2026). Podle toho, co dnes nepokrývá:
  - **Hotovo:** kontrola signálu na všech 16 LED výstupech a měření, kde procesor tráví čas.
  - **Zavaděč z roku 2013 a zámek `0xCF`:** potřeba pro aktualizaci přes web, patří k jejímu úkolu.
  - **Neznámé čipy na 1-Wire** (`0x10`, `0x3A`) a chyby na sběrnici: vadný kontrolní součet, zkrat, čidlo odpojené uprostřed čtení.
  - **Síť:** ztracené, opožděné, zdvojené a příliš dlouhé pakety, vadné odpovědi DHCP.
  - **Strop příkazů:** `.7` v simulátoru zvládne 390 příkazů za sekundu beze ztráty, skutečná deska provede nejvýš asi 248/s. Rychlost SPI v simulátoru odpovídá 8 MHz, příčina je tedy jinde a zatím neznámá. Změřit na desce v kroku 6 a podle toho simulátor srovnat.
  - **Web ve skutečném prohlížeči automaticky:** klikání a rozložení na telefonu i počítači. `browser.py` se dnes pouští ručně.
  - **Přehled pokrytí:** které funkce a větve firmwaru testy vůbec nespustí. Podle něj doplnit scénáře.
  - **Chyby z desky jako testy:** každou chybu ze zkoušky na stole nejdřív napodobit tady, potom opravit.
- **Bezpečnostní kontrola a zkouška odolnosti** jsou v simulátoru hotové, výsledek je v [bezpecnostni-kontrola.md](bezpecnostni-kontrola.md). Původní zadání: až po úspoře místa, aby se kontroloval výsledný kód. Zkoušet jen v simulátoru a na desce na stole (adresa 14 nebo 15).
  1. **Čtení kódu:** všechny vstupy ze sítě, tedy web, UDP, Modbus TCP, RS485, DHCP a odpovědi na ping. Hranice bufferů, přetečení čísel, neúplná a příliš dlouhá data.
  2. **Přihlášení:** obejití hesla, zámek po 5 pokusech, změna hesla, požadavky z cizích stránek (`X-Railduino`), vložení skriptu přes popis desky, čidla nebo ladicí výpis.
  3. **Aktualizace přes web:** podvržený, poškozený a přerušený firmware. Kontrolní součet chrání před chybou přenosu, ne před útočníkem.
  4. **Útoky na dostupnost:** obsazení všech 4 spojení, pomalé požadavky, zahlcení UDP, schválné držení zámku přihlášení. Příkazy z Miniserveru musí jet dál a deska se musí sama vzpamatovat.
  5. **Náhodné vstupy:** rozšířit `fuzz` o Modbus TCP, DHCP a síťové pakety.
  - Známá omezení, která patří do závěru: HTTP není šifrované, příkazy po UDP a Modbus TCP nemají heslo a filtr podle IP adresy jde v místní síti obejít. Hlavní ochranou proto zůstává oddělená síť.

## Další verze (22122026.9)

Změněné DIP přepínače a stavová zpráva jsou už ve `.8.2`, viz [rozhodnuti.md](rozhodnuti.md). Zbývá posouzení UX.

- **Změněné DIP přepínače nejsou dost vidět** (postřeh ze zkoušky na desce 1. 1. 2027). Hláška je jen v části DIP přepínače. Má být i nahoře na stránce mezi ostatními varováními, s konkrétní změnou (například „DIP6: při startu ON, teď OFF“) a tlačítkem Restartovat. Stránka má do limitu 32 767 B jen asi 20 B, místo se musí nejdřív uvolnit.
- **Posouzení UX celého webu** (odloženo 29. 12. 2026). Přibylo rozmítání, základní nastavení, legenda kontrolek, DIP, pět stisků a varování na 24 V. Zadání:
  1. Co je v dnešním webu moc dlouhé, zdvojené nebo na špatném místě, i na mobilu u rozvaděče.
  2. Nové rozdělení do záložek a pořadí částí. Žádná funkce nesmí zmizet.
  3. U každé změny odhad, kolik místa přidá nebo ubere.

- **Stavová zpráva pro nadřízený systém** (rozhodnuto 1. 1. 2027). Porucha uvnitř běžící desky je dnes vidět jen na webu a na kontrolce. Vadné čidlo se na UDP jen odmlčí, takže v řídicím systému zůstane jeho poslední hodnota.
  - **Podoba (návrh):** `railN st <porucha> <vadná čidla> <5 V v mV> <doba běhu v s> <restarty>`, například `rail15 st 0 0 5140 86400 0`. Porucha je součet bitů: čidlo, sběrnice 1-Wire, chybí 24 V, nízké napětí 5 V, poškozený firmware, nečekaný restart, pozastavené příkazy. 0 = v pořádku.
  - **Kdy:** každých 60 s, po startu a hned při změně poruchy, na stejný port jako čidla. Dosavadní zprávy ani Modbus registry se nemění.
  - **Příjemce:** hlásí poruchu, když není 0 nebo když zpráva 3 minuty nepřijde.
  - **Dořešit:** jak dlouho po startu držet bit nečekaného restartu, nejmenší odstup zpráv při kolísající poruše, posílání na RS485.
  - **Hotovo, když:** simulátor vyrobí každou poruchu a zpráva ji správně ohlásí i odvolá, příkazy nečekají déle než dnes a totéž projde na desce na stole.

### Vyřazeno: seznam desek v okolí

Rozhodnuto 31. 12. 2026. Web měl ukázat ostatní desky ve stejné síti podle zpráv `railN …`, které samy vysílají na UDP 55555.

- **Podmínka zadání:** nepřidávat kvůli tomu nové zprávy a vystačit s dnešním provozem a spojeními.
- **Spojení by nechybělo.** W5100 má 4 a všechna jsou obsazená, ale zprávy by šlo přijímat na spojení, kterým deska vysílá. Muselo by používat port 55555 místo 55554, změnil by se tedy port odesílatele.
- **Seznam by ale nebyl úplný:**
  - LED deska bez čidel nic nevysílá, `hb` posílá jen se zapnutým Modbus RTU. Bez nové zprávy by chyběla právě deska, kterou člověk hledá.
  - Ze zprávy se pozná jen číslo desky, IP adresa a čas. Popis, verze ani typ v ní nejsou.
  - Broadcast neprojde mezi VLAN.
- **Přínos je malý.** Adresy desek ukáže router. Další příjem by navíc nesměl zdržet příkazy ani zabrat paměť. Užitečné by bylo jen odhalení dvou desek se stejným číslem.

Vrátit se k tomu má smysl, jen kdyby desky začaly z jiného důvodu pravidelně vysílat, že běží. Stavová zpráva v `.9` tuhle podmínku splní, rozhodnutí se tím ale samo nemění.

## Reléová deska: převzít vše z LED verze

Rozhodnuto 1. 1. 2027. Reléová deska dostane všechno, co se osvědčilo na LED desce, včetně stavové zprávy. Samotný původní firmware 2.1 nestačí. Začne se po dokončení `.8`, `.8.1` a po ověření stavové zprávy na LED desce.

1. **Místo ve flash.** Do limitu 121 856 B zbývá podle [FW/README.md](../FW/README.md) jen desítky bajtů, místo se musí uvolnit úpravami. Úspora z LED (náhrada FastLED) tu nepomůže.
   - Dnešní stránky reléové desky mají v paměti asi 33 kB nekomprimovaného textu. Společná stránka má po gzip kompresi 32 765 B, pouhá výměna tedy skoro nic neušetří.
   - Stránku pro reléovou desku proto sestavit bez částí jen pro LED (barvy, jas, dýchání, test LED) a dál ji zmenšit. Každý typ desky dostane jen to, co umí.
   - Další místo: kód, který dnes skládá HTML přímo v desce, a čtení příkazů bez `String`.
   - Výstupem je seznam rozdílů proti LED verzi a změřená velikost po každém kroku.
2. **Převzít:** neblokující web a ping brány, měření napětí a ochranu ukládání, kontrolu firmwaru, diagnostiku 1-Wire a hledání čidel za provozu, bezpečnostní opravy, obnovu nastavení a stavovou zprávu. Žádná dnešní funkce reléové desky nesmí zmizet (PWM, čítání pulzů, analogové vstupy, brána RS485 a další).
3. **Stejné UI jako LED deska**, žádný jiný vzhled ani ovládání. Místo LED budou na stránce části, které má reléová deska: 12 relé, 4 HSS a 4 LSS spínače (i PWM), 2 analogové výstupy, 24 digitálních vstupů s čítáním pulzů, 2 analogové vstupy a 1-Wire.
4. **Tvar ID čidel.** Verze 2.1 doplňuje do ID úvodní nuly, starší firmware ne. Po aktualizaci by řídicí systém čidla nepoznal. Umožnit zachování původního tvaru, nebo změnu ID popsat v postupu.
5. **Relé při startu a restartu.** Změřit, co výstupy udělají při zapnutí, po restartu hlídačem, při nahrávání a při výpadku sítě, a za jak dlouho se jejich stav obnoví.
6. **Testy:** všechny sady v simulátoru, potom deska na stole a dlouhá zátěž jako u LED.
7. **Nasazení:** po jedné desce, nejdřív tam, kde výpadek nejmíň vadí. Předtím záloha flash i EEPROM.
