# Testy na stole

Program `railduino_test.py` desku ovládá a kontroluje, ty jen propojuješ svorky a odpovídáš. Potřebuje Python 3.8 nebo novější, nic dalšího se neinstaluje. Pro nahrání přes USB je potřeba ještě `avrdude` (Mac: `brew install avrdude`).

> **Nikdy netestuj desku zapojenou v rozvaděči.** Test spíná výstupy. Program povolí jen adresy 14 a 15, které v provozu nepoužívej. Na svorky relé nepřipojuj 230 V.

## Příprava

1. Napájení 24 V, síťový kabel do **stejné sítě (VLAN) jako počítač** a USB kabel.
2. DIP přepínače reléové desky: adresa **15** (1–4 v poloze ON), přepínač 8 nech ON.
   LED deska má DIP zapojený jinak: podle firmwaru jsou 1–4 adresa, 5 zapíná Ethernet, 6 RS485. Nastav **15** (1–4 ON), 5 ON, 6 OFF a testuj ji bez druhé desky v síti.
3. Nahraj firmware přes USB. Program nejdřív ověří zavaděč:

```
cd tests/bench
python3 railduino_test.py usb --port /dev/cu.usbserial-XXXX
python3 railduino_test.py usb --led --port /dev/cu.usbserial-XXXX
```

Potom USB odpoj, deska poběží z 24 V. Test vypnutí napájení by s USB nefungoval.

## Rychlý test, asi 20 minut

`python3 railduino_test.py rychly` (LED deska: `--led`)

| Krok | Co uděláš |
|---|---|
| Heslo, filtr IP, pauza | nic |
| Relé 1–12 | posloucháš cvakání |
| Vstupy I1–I24 | dotýkáš se jich drátem od +24 V (VCC) |
| H1–H4 | propojíš je postupně drátem s kterýmkoli vstupem I. Na V+ musí být 24 V |
| AO1, AO2 | propojíš AO1–AI1 a AO2–AI2, měří se samo |
| L1–L4 | multimetr mezi V+ a L |
| Dallas | jedno čidlo zahřeješ, pak odpojíš a připojíš datový vodič |
| Restart, vypnutí napájení | jednou desku vypneš a zapneš |
| Aktualizace | při druhé instalaci desku na výzvu vypneš, má pokračovat sama |

LED deska má místo vstupů měření 12 analogových výstupů a zkoušku s LED páskem WS2811.

## Rozšířený test, asi hodina

`python3 railduino_test.py rozsireny`

Zapoj desku samu do sebe, dál už většina běží bez tebe:

| Odkud | Kam |
|---|---|
| +24 V (VCC) | V+, AC1, AC2 a jedna svorka každého z Q1, Q2, Q7, Q8 |
| druhá svorka Q1, Q2 a Q3–Q6 | I1–I6 a zároveň I17–I22 |
| druhá svorka Q7, Q8 | I7, I8 a zároveň I23, I24 |
| Q9 | I9 |
| H1, H2, H3 | I10, I11, I12 |
| Q10, Q11, Q12 | I13, I14, I15 |
| H4 | I16 |
| AO1, AO2 | AI1, AI2 |

Navíc proti rychlému testu:

- každý výstup zvlášť a kontrola, že se nesepnul jiný vstup
- 200 sepnutí s měřením rychlosti reakce
- pulzní vstup DI10 a kmitočet PWM
- vytažený síťový kabel, deska se nesmí restartovat
- 15 minut náhodné zátěže s kontrolou stavu a paměti

## Noc

`python3 railduino_test.py noc` běží 8 hodin (`--hodiny 12` změní délku). Každou minutu zapíše stav desky do `zaznam_….jsonl`.

## Noc bez obsluhy, LED deska od 22122026.7

`python3 noc_led.py --ip ADRESA_DESKY --zkouska` projde všechno za pár minut, bez `--zkouska` běží 8 hodin (`--hodiny`). Je to jediný soubor, dá se zkopírovat na server ve stejné síti a počítač vypnout. Desku pozná podle adresy na DIP (14 nebo 15) a firmwaru, jinou odmítne.

Střídá zavřený a otevřený web, rozbitá spojení, nárazy příkazů, pauzu, rozmítání, restart, Modbus TCP a klid. Zátěž má tyto části:

- **Různý interval čidel:** 5, 10 a 60 s. Kontroluje, že z každého čidla přišlo tolik zpráv, kolik má.
- **Maximum desky:** zrychluje od 100 do 3200 příkazů/s. Ztráta tu není chyba, zapíše se jako mez. Chyba je restart, zaseknutí nebo když deska po zátěži neběží zase normálně.
- **Všechno naráz:** 10 minut 50 příkazů/s, každé 2 s scéna na všechny výstupy, čidla po 5 s, tři otevřené stránky a dva nezdvořilí klienti. Povolená ztráta je 1 %.
- **Přihlašování:** špatná hesla pořád dokola a k tomu příkazy. Ověření hesla nesmí příkazy zdržet a po pěti pokusech se přihlášení musí zamknout.
- **Scéna všech výstupů:** 28 příkazů najednou bez mezer, 40krát, stav se porovná výstup po výstupu.
- **Restart v provozu:** v náhodném okamžiku, když běží příkazy, dvě stránky a nezdvořilý klient.

Původní interval čidel se na konci vrátí.

 U každé části spočítá odeslané a provedené příkazy a nejdelší zdržení programu. Vedle `souhrn.md` ukládá i surovou diagnostiku desky (`zaznam.jsonl`, `vypis.tsv`, `zpravy.tsv`). Konec předem: soubor `STOP` ve složce s výsledky.

Desce bez hesla nastaví zkušební a uloží ho do souboru `heslo`. Zruší ho 5 stisků resetu (smažou i ostatní nastavení) nebo příkaz `password reset` přes USB.

## Výsledek

Program uloží `vysledek_….md`. Při chybě ho pošli i se záznamem a s výpisem ze stránky `/debug` (tlačítko Save CSV).

`firmware/` obsahuje aktuální firmwary. Soubory `_zkusebni` jsou stejné, jen s jinou verzí, aby šla zkusit aktualizace tam a zpět.

## Co testy nepokryjí

- skutečnou zátěž relé a 230 V
- RS485 a Modbus RTU
- chování s tvým Miniserverem
