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
- **Možná cesta bez přerušení:** nechat zavaděč dokončit příkaz a odejít jeho vlastním skokem do aplikace, kde by řízení převzala stránka se skoky na `0x20000`. Je to jen nápad, nejdřív ověřit v rozboru, simulátoru se zámkem a pak na stole.
- Starý zavaděč z roku 2013: zápis stránky od `0x3F89E`, data `Y+11`, adresa zápisu `Y+0x120`, mazání `Y+0x132`, rámec aspoň `0x13A` bajtů.
- **Výměna zavaděče se dělat nebude** (rozhodnuto 29. 12. 2026): vyžadovala by ISP programátor a fyzický zásah do každé desky. Když se nepotvrdí cesta bez přerušení, zůstane nahrávání přes USB.
- **Když to deska neumí,** web to řekne hned, bez zkušebního zápisu: „Tahle deska neumí aktualizaci přes web, použij USB.“

## Jak se pozná, že je hotovo

Stejný test s otevřeným a zavřeným webem: žádné hlášení o routeru, žádný reset sítě, nejdelší průchod programem srovnatelný (dnes bez webu 0,17 s) a žádný ztracený příkaz.

## Rozsah

`.5` se týká LED desky. Reléová má ve flash volných jen asi 5 kB, stejný web dostane později po samostatném rozboru.

## Další verze (22122026.7)

Zatím jen záměr, nic z toho není naprogramované.

- **Seznam desek v okolí.** Desky samy vysílají zprávy `railN …` na UDP 55555, web je může ukázat a zrychlit tak hledání chyb při oživování.
  - Ze zprávy jde poznat číslo desky, IP adresa odesílatele a čas poslední zprávy. Popis, verze ani typ v ní nejsou.
  - Hodně pomůže u dvou desek se stejným číslem a u desky, která mlčí.
  - `hb` posílá LED deska jen se zapnutým Modbus RTU (DIP 6 ON). Jinak vysílá jen hodnoty čidel. Deska bez čidel tedy mlčí a pro seznam bude potřeba pravidelná zpráva vždy.
  - Broadcast neprojde mezi VLAN, seznam tedy ukáže jen desky ve stejné síti. Web to musí říct.
- **Co je potřeba vyřešit předem:**
  - Místo ve flash: `.6` má do limitu pro aktualizaci přes web jen asi 380 B, takže se musí nejdřív něco zmenšit.
  - Příjem: síťový čip má 4 spojení a všechna jsou rozdělená. Nabízí se přijímat stejným spojením, kterým deska vysílá. To si ale půjčuje i ping na router.
  - Zprávy cizích desek nesmějí zdržet příkazy ani zabrat paměť. Počet řádků musí být pevně omezený.
- **Posouzení UX celého webu** (odloženo 29. 12. 2026, začít jím `.7`). Přibylo rozmítání, základní nastavení, legenda kontrolek, DIP, pět stisků a varování na 24 V. Zadání:
  1. Co je v dnešním webu moc dlouhé, zdvojené nebo na špatném místě, i na mobilu u rozvaděče.
  2. Nové rozdělení do záložek a pořadí částí. Žádná funkce nesmí zmizet.
  3. Kam dát seznam okolních desek, co má být v řádku a jak ukázat stavy: nic neslyším, deska mlčí, stejné číslo, jiná VLAN.
  4. U každé změny odhad, kolik místa přidá nebo ubere.
