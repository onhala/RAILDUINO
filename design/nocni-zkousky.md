# Noční zkoušky LED desky

Přehled všech nocí na desce na stole. Spouští je `tests/bench/noc_led.py`, postup je v [tests/bench/README.md](../tests/bench/README.md#noc-bez-obsluhy-led-deska-od-22122026-8). Důvody oprav jsou v [rozhodnuti.md](rozhodnuti.md).

| Verze | Začátek | Délka | V pořádku | Nejméně volné RAM | Web zdržel nejvýš | Chyby |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| `.6` | 29. 12. 2026 22:39 | 11,9 h, zastavená | 215/237 | 44 B | 255 ms | 21× málo paměti, 1× web |
| `.7` | 30. 12. 2026 10:47 | 8,7 h | 161/162 | 477 B | 12 ms | 1× ručně vypnutá deska, není to chyba |
| `.8` | 1. 1. 2027 0:19 | 0,9 h, zastavená | 15/19 | 1 351 B | 19 ms | 4× web |
| `.8.1` | 1. 1. 2027 1:31 | 8 h | 145/173 | 1 331 B | 20 ms | 28× web |
| `.8.2` | 1. 1. 2027 9:54 | 8,2 h | 180/192 | 1 809 B | 14 ms | 12× web |
| `.8.4.1` | 1. 1. 2027 21:32 | 8,2 h | **194/194** | 1 732 B | 12 ms | žádné |

Limit pro web je 12 ms. Od `.8.2` je zkouška rozšířená, počty částí se proto nedají přímo porovnat. Verze `.8.3` a `.8.4` noc na desce neměly, jen v simulátoru.

## Co se s nálezy stalo

| Nález | Verze | Stav |
| :--- | :--- | :--- |
| Paměť klesla na 44–56 B při rozbitých spojeních a plné zátěži | `.6` | Vyřešeno: `.7` nejméně 477 B, od `.8` přes 1 300 B |
| Web jednou zdržel 255 ms | `.6` | V dalších nocích se neopakovalo, příčina zapsaná není |
| Ztráta příkazů nad 200 za sekundu | `.7` | Zlepšeno: `.8.1` beze ztráty do 250 za sekundu |
| Web zdržel 13–20 ms u přihlašování, rozbitých spojení a plné zátěže | `.8`, `.8.1` | Opraveno ve `.8.2`, v těchto částech se už neobjevilo |
| Web zdržel 13–14 ms při ukládání intervalu čidel | `.8.2` | Opraveno ve `.8.4`, noc s `.8.4.1` to potvrdila: Ukládání nastavení a hesla i Náhodný provoz nejvýš 12 ms |

## Noc s `.8.4.1`

- **První noc bez jediné chyby.** Na konci prošla třikrát aktualizace přes web tam i zpět.
- **Restarty:** 113, všechny vyžádal test. Deska ani jednou nehlásila nečekaný restart a stavová zpráva za celou noc žádnou závadu.
- **Příkazy:** beze ztráty do 250 za sekundu, nejvíc asi 332 za sekundu.
- **Zdržení webu je na limitu, bez rezervy:** ve většině měřených částí vyšlo aspoň jednou 12 ms, v pěti z nich v každém nebo téměř každém kole. Každá větší úprava webu se proto musí znovu změřit.
- **Napětí procesoru** 4,98 až 5,00 V je nižší než v dřívějších nocích (5,12 až 5,14 V), protože měření je nově zpřesněné podle multimetru.

## Co vypadá jako chyba, ale není

- **Mezery ve zprávách čidel až 143 s** (noc s `.8.2`, interval 60 s): změna intervalu i restart spustí odpočet od začátku. Všechny mezery nad 90 s leží u částí, které to dělají.
- **88 začátků pauzy a jen 73 konců** (noc s `.8.2`): jeden konec nahradil restart, zbytek test nestihl přečíst. Všechny chybí v části Náhodný provoz, kde provoz přepíše paměť posledních zpráv na desce. Jiná ojedinělá událost by tam mohla uniknout stejně. Restarty hlídá test zvlášť podle počítadla.
- **Jeden dotaz trval 1 079 ms** (noc s `.8.4.1`): test po nepovedeném spojení čeká 1 s a zkusí to znovu. Ostatní byly do 230 ms.
- **1 106 dotazů bez odpovědi** (noc s `.7`): deska byla na konci vypnutá.
