# Rozhodnutí

Co se rozhodlo, proč a co z toho plyne. Nejnovější nahoře. Podrobnosti jsou v odkazovaných dokumentech.

## 1. 1. 2027

### Na stůl jde `.8.1` místo dokončení noci s `.8`
- **Proč:** k vydání je určená `.8.1`. Noc na ní řekne víc než srovnání `.8` s `.7`.
- **Stav:** noc s `.8` byla zastavená po 54 minutách, v prvním kole. Prošlo 15 z 19 částí, bez pádu a bez ztráty příkazu při běžné zátěži.
- **Jak:** aktualizaci přes web dělá majitel ručně, aby si ji vyzkoušel jako uživatel. Poznámky k ní patří sem.
- **Test:** první noc s `.8.1` začala 1. 1. v 1:31 na 8 hodin, běží s původním skriptem, rozšířený ještě není celý ověřený v simulátoru.

### Poznámky z ruční aktualizace na `.8.1`
- **Staré heslo přestalo platit** po obnovení výchozího nastavení a přihlašovací okno neřekne proč.
- **Přihlášení se opakovalo:** po zadání správného hesla byla stránka načtená, ale okno vyskakovalo dál a povolilo až po několika pokusech. Bylo to v Safari, v záložce otevřené ještě před změnou hesla, jinde web otevřený nebyl. Pravděpodobná příčina podle kódu, zatím nenapodobená: stránka se na pozadí ptá na stav a na 401 prohlížeč otevře přihlašovací okno. `send()` v `app.js` ale dotaz po 5 s zruší, takže rozepsané přihlášení propadne a další dotaz otevře okno znovu. Každý dotaz se starým heslem se navíc počítá jako špatný pokus, po pěti se přihlášení na 30 s zamkne.
- **Aktualizace proběhla na první pokus.** Po ní sedí verze i kontrolní součet, heslo a nastavení zůstaly.
- **Kontrolky během nahrávání nic neukazují.** Dnes bliká jen zelená při samotném přepisování, asi 20 s na konci, a legenda je schovaná na jiné stránce.
  - **Rozhodnuto:** aktualizace firmwaru musí mít vlastní, naprosto jednoznačný signál, který neznamená nic jiného. Platí od začátku nahrávání až do restartu a stránka Aktualizace ho vysvětlí.
  - **Vybraný vzor:** od začátku nahrávání až do restartu pravidelně bliká zelená a modrá je úplně zhasnutá. Jinde ten stav nenastane, modrá za běhu vždy bliká.
  - **Proč ne obě:** při přepisování modrou zhasíná zavaděč, ovládat jde jen zelená. Dva různé signály majitel nechtěl.
  - **Při úpravě pohlídat:** po zrušené nebo nedokončené aktualizaci se kontrolky musí vrátit k běžnému stavu.
- **Co dál:** napodobit to v prohlížeči se stránkou otevřenou před změnou hesla. Návrh opravy: na dotazy stránky (hlavička `X-Railduino`) deska pošle 401 bez `WWW-Authenticate`, okno tak nevyskočí, a stránka sama nabídne přihlášení tlačítkem a přestane se do té doby ptát.

### Noc s `.8.1`, stav po 4,5 h
- **Bez pádu** a bez nečekaného restartu, při běžném provozu beze ztráty příkazu.
- **Proti `.7`:** beze ztráty 250 příkazů/s místo 200, nejvíc asi 330/s místo 247, volná paměť nejméně 1331 B místo 477 B, provedení příkazu 61 ms místo 68 ms.
- **Horší než `.7`:** jen zdržení webu, viz níže.
- **Pád simulované desky při přerušené aktualizaci nebyl chybou firmwaru.** Simulátor neuměl říct, jaký zavaděč deska má, a firmware použil postup pro jiný. Noc v simulátoru teď běží se zavaděčem z roku 2013 a zámkem 0xCF, jako deska na stole.

### Limit 12 ms pro web se nezvedá
- **Proč:** `.8` ho překročila ve čtyřech částech (13–19 ms, nejvíc Přihlašování), `.7` měla nejvýš 12 ms. Příčina není známá.
- **Na `.8.1` je to stejné:** Přihlašování 19 ms, rozbitá spojení a Všechno naráz 13 ms. Simulátor to napodobí (18 a 13 ms), takže se oprava dá zkoušet bez desky.
- **Potvrdila to noc s `.8.1`** (prvních 4,5 h, šest kol): Přihlašování 19–20 ms, rozbitá spojení a Všechno naráz 13 ms, pokaždé stejně. Celá noc s `.7` byla ve všech třech pod limitem (10–11 ms), takže zhoršení přišlo s `.8`. Příkazy to nezdrželo, v těchto částech se žádný neztratil.
- **Pravděpodobná příčina u přihlašování:** poslední krok ověření hesla (asi 3 ms) a celá dlouhá odpověď na špatné heslo běží v jednom průchodu programu (`Panel::loop()`, stav `LOGIN`).
- **Co dál:** rozdělit to na dva průchody, odpověď posílat po částech a ověřit v simulátoru. Příčina 13 ms u rozbitých spojení je zatím neznámá.

### Noční test se rozšíří co nejvíc
- **Proč:** deska na stole se má využít naplno, to je samostatný cíl.
- **Co přibylo:** každý výstup zvlášť, ovládání z webu, ukládání nastavení a hesla, povolená adresa, náhodný provoz, restart při ukládání, kalibrace 5 V, přerušená a opakovaná aktualizace. Popis je v `tests/bench/README.md`.
- **Podmínka:** na desku jde až po celém průchodu simulátorem.

### Testovací stav s UniPi
- **Co:** Raspberry Pi s deskou UniPi bude natrvalo dělat testované desce okolí: výpadky 24 V, podpětí, RS485, skutečné měření výstupů a později vstupy reléové desky.
- **Proč:** noční test vidí jen to, co si deska myslí. UniPi změří, co opravdu udělala.
- **Zamítnuto:** spínání zdroje Wi-Fi zásuvkou (jen dlouhé výpadky, závislé na Wi-Fi) a RS232 modul do 15pinového konektoru zdroje (jiné úrovně napětí).
- **Stav:** čeká, až se UniPi najde. Kartu v Raspberry je možné celou smazat. Plán je ve větvi `local/hil-unipi`, soubor `design/testovaci-stav-unipi.md`.

## 31. 12. 2026

### Reléové desky převezmou vše z LED verze
- **Co:** společný firmware a stejný web, žádné jiné rozhraní. Nejdřív zkouška na stole, teprve potom desky v provozu.

### Stavová zpráva přijde ve verzi `.9`
- **Proč:** o problémech za běhu se má dát dozvědět bez otevírání webu. Do `.8.1` se už nepřidává.
