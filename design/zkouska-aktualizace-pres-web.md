# Zkouška aktualizace přes web na stole

Pro desku se zamčeným zavaděčem z roku 2013 (`Compiled on Mar 7 2013`, zámek `0xCF`). **Jen deska na stole s adresou 14 nebo 15, nikdy deska v provozu.**

## Než se začne

- [ ] V simulátoru prošla celá instalace i výpadky napájení (`run.py cuts` se zavaděčem z roku 2013 a zámkem).
- [ ] Je po ruce počítač s USB kabelem a příkazem `avrdude`. USB nahrání desku vždy zachrání, zavaděč se při aktualizaci nepřepisuje.
- [ ] Připravené soubory: `.hex` verze `.8`, stejný firmware s příponou `TEST` a záložní `.7`.
- [ ] Sériové číslo USB převodníku sedí s deskou na stole.

## Postup

| Krok | Co se udělá | V pořádku, když |
| :--- | :--- | :--- |
| **1. USB** | Nahrát `.8` přes USB, vypnout, odpojit USB, zapnout jen 24 V | Web běží, `/update/info` hlásí `"web":1` a `"lock":207` |
| **2. Jedna stránka** | Spustit jen začátek aktualizace a zrušit ho. Zapíše se zkušební stránka do volné části paměti | Deska odpoví do sekundy, nerestartuje se a firmware je beze změny |
| **3. Přenos** | Poslat celý firmware `TEST`, zatím bez instalace. Současně posílat příkazy pro LED a AO | Žádný příkaz se neztratí, kontrolní součet sedí |
| **4. Instalace** | Dokončit aktualizaci na `TEST` | Deska se sama vrátí s verzí `TEST`, nastavení a heslo zůstaly |
| **5. Zpět** | Aktualizovat z `TEST` na `.8` | Verze bez `TEST` |
| **6. Výpadek** | Opakovat instalaci a vypnout 24 V asi v polovině, pak zapnout | Po zapnutí instalace sama pokračuje a dokončí se |
| **7. Špatný soubor** | Poslat firmware pro reléovou desku a poškozený soubor | Web oba odmítne a deska běží dál |

Kroky 1 a 6 dělá člověk u desky (kabel, vypínač), ostatní jde ovládat z počítače.

## Výsledek 31. 12. 2026

**Všech sedm kroků prošlo** na desce se zavaděčem z roku 2013 a zámkem `0xCF`.

| Krok | Naměřeno |
| :--- | :--- |
| Jedna stránka | odpověď za 145 ms, bez restartu, 21/21 příkazů |
| Cizí a poškozený soubor | odmítnuté |
| Přenos | 260/260 příkazů pro AO, oběma směry |
| Instalace `TEST` | deska zpět za 27 s |
| Zpět na `.8` s vypnutím 24 V asi po 10 s | po zapnutí se instalace sama dokončila, za 27 s od výzvy k vypnutí |
| Potom | kontrolní součet firmwaru sedí, heslo zůstalo, nejdelší průchod 169 ms |

Výpadek byl jen jeden. Další místa přerušení jsou ověřená jen v simulátoru (2× 59 výpadků).

## Kdy přestat

- Krok 2 se nepovede nebo se deska restartuje: dál nepokračovat, `.8` vyjde s aktualizací jen přes USB.
- Deska po instalaci nenaběhne do 2 minut: vypnout, zapnout, počkat další 2 minuty. Potom nahrát přes USB.

## Co se ví předem

- Po dobu instalace deska nereaguje na příkazy. Výstupy drží stav a po restartu se vypnou.
- Při přenosu se deska na každé stránce zdrží asi o 60 ms, protože tak dlouho drží řízení zavaděč. Příkazy zatím čekají v síťovém čipu.
- Když napájení vypadne přesně při přepisu nulté stránky (dvakrát asi 9 ms), pomůže jen USB. V kroku 6 proto vypínat až v polovině.
