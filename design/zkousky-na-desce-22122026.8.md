# Zkoušky verze 22122026.8 na desce

LED deska na stole, zavaděč z roku 2013 se zámkem `0xCF`, napájení 24 V, USB odpojené. Proběhly 31. 12. 2026 a po půlnoci 1. 1. 2027.

## Souhrn

| Zkouška | Výsledek |
| :--- | :--- |
| Nahrání přes USB, start jen z 24 V | ✅ |
| Přechod z `.7`, heslo zůstalo | ✅ |
| 5 stisků resetu obnoví výchozí nastavení | ✅ |
| Kontrola firmwaru v paměti | ✅ součet sedí |
| 200 příkazů pro AO během dotazů na web | ✅ 200/200 |
| Aktualizace přes web tam a zpět, jednou s výpadkem 24 V | ✅ |
| Výpadky 24 V, 8× různá délka a 2× pět rychlých | ✅ |
| Vypnutí při opakovaném ukládání hesla, 10× | ✅ s výhradou |
| Vytažený síťový kabel | ✅ |
| Odpojené čidlo a datový vodič 1-Wire | ✅ |
| Odpojených 5 V k čidlům | ⚠️ deska závadu nepozná |
| Podpětí z laboratorního zdroje, nastavení a firmware | ✅ nic se nepoškodilo |
| Ochrana proti podpětí a záznam o něm | ❌ hranice 4,2 V je moc nízko, opraveno ve `.8.1` |
| Modbus RTU přes RS485 | ✅ 12/12 |
| Textové příkazy přes RS485 | ✅ 8/8 |
| Čtení DIP přepínačů po zapnutí napájení | ✅ 5/5 |
| LED moduly na výstupech 1 a 16 | ✅ |
| Multimetr: 5 V a analogové výstupy 1, 2, 6, 11, 12 | ✅ |
| Osmihodinový běh | s `.8` jen 54 minut, celý s `.8.1` a novějšími, viz [nocni-zkousky.md](nocni-zkousky.md) |

## Naměřené hodnoty

| Veličina | Hodnota |
| :--- | :--- |
| Napětí 5 V | multimetr na svorkách čidel 4,98 V, deska hlásí 5,14 V, tedy asi o 3 % víc |
| Analogový výstup 0 / 128 / 255 | 0,01 / 4,95 / 9,84–9,86 V, výpočtem 0 / 5,02 / 10 V |
| Odpověď webu | medián 28 ms, nejvíc 156 ms (69 dotazů za 70 s) |
| Odpověď webu během příkazů | nejvíc 71 ms |
| Nejdelší průchod programem | 172 ms, čtení čidel 1-Wire |
| Nejméně volné RAM | 1 495 B |
| Zápis jedné stránky při aktualizaci | 145 ms |
| Příkazy během přenosu firmwaru | 260/260 oběma směry |
| Instalace | 27 s, s výpadkem 27 s od výzvy k vypnutí |
| Návrat po zapojení síťového kabelu | 4 s, bez restartu |
| Odezva Modbus RTU při zátěži, 115200 Bd | medián 29 ms, nejvíc 165 ms |

## Zjištění

### 1. Krátký výpadek vypadá jako tlačítko reset

- **Naměřeno:** 4 z 10 kontrolovaných startů po krátkém výpadku deska označila jako `reset button`. RAM výpadek přežila a zavaděč maže příčinu resetu.
- **Riziko:** pět takových startů za sebou by obnovilo výchozí nastavení a smazalo heslo. Při zkoušce nastal nejvýš jeden za sebou.
- **Proč ochrana v `.8` nemusí stačit:** měří napětí jednou za 50 ms a při čtení čidel ještě řidčeji. Rychlý pokles může minout.
- **Potvrzeno v simulátoru:** pět výpadků po 5 ms v `.8` smazalo heslo i popis desky. Ve `.8.1` obojí zůstalo a v záznamu je „krátký výpadek napájení, ne tlačítko“. Pět opravdových stisků funguje v obou verzích.
- **Řešení:** verze `22122026.8.1` měří každou milisekundu v přerušení, krátký výpadek zapíše jako výpadek napájení a stisk nepočítá.

### 2. Čidla bez 5 V měří dál, ale jedna hodnota je špatně

- **Naměřeno:** po odpojení 5 V posílalo dál všech šest čidel. Teploty byly rozumné. `vad` z DS2438 klesl asi o 30 %, například z 2,54 na 1,82 V. Po připojení se hodnoty vrátily nahoru.
- **Příčina:** čidla se napájejí z datového vodiče přes odpor na desce. DS18B20 to podporuje jako parazitní napájení, má ale mít vývod VDD spojený s GND, ne volný. DS2438 pro převod napětí vlastní napájení potřebuje.
- **Jak se to pozná:** klidové napětí datového vodiče kleslo z 5,0 na 4,0 V. DS18B20 navíc na příkaz `0xB4` odpoví, jestli má napájení, a DS2438 umí změřit vlastní VDD.
- **Dnes:** deska chybu nehlásí, napětí sběrnice je jen vidět na webu.
- **Vyřešeno ve `.8.2`:** web upozorní, když je vodič sběrnice v klidu pod 4,5 V.

### 3. Výpadek uprostřed zápisu hesla se na desce nepodařilo trefit

Během 10 vypnutí proběhlo 28 zápisů a pokaždé platilo poslední potvrzené heslo. Napůl uložené heslo je ověřené jen v simulátoru: web to ohlásí a dovolí nastavit nové.

### 4. Podpětí: ochrana v `.8` má hranici moc nízko

Laboratorní zdroj místo 24 V, bez LED modulů a bez zátěže na AO. Napětí procesoru měří deska sama. Podle multimetru hlásí asi o 3 % víc, skutečné hodnoty jsou tedy o tolik nižší. Ve `.8.1` jde měření multimetrem zkalibrovat.

| Vstup | Procesor | Nejméně | Stav |
| :--- | :--- | :--- | :--- |
| 24 až 6,6 V | 5,12–5,14 V | 5,12 V | běží, všech 6 čidel |
| 6,4 V | 5,03 V | 4,96 V | běží, všech 6 čidel |
| 6,2 V | 4,86 V | 4,79 V | běží, všech 6 čidel |
| 6,0 V | 4,64 V | 4,62 V | běží, všech 6 čidel |
| 5,8 V | nezměřeno | nezměřeno | neodpovídá |
| zpět na 6,4 V | 5,03 V | 4,96 V | znovu odpovídá, 17 s po startu |

- **Rezerva:** bez zátěže deska běží v pořádku až do 6 V na vstupu. S LED moduly a zátěží to neplatí, neměřeno.
- **Bod návratu:** při zvyšování začala odpovídat při 6,4 V. Mezi 5,8 a 6,4 V se nezastavovalo a start trvá několik sekund, přesná mez proto známá není.
- **Zastavila se nad hranicí ochrany.** Při 5,8 V na vstupu by procesor měl podle průběhu mít asi 4,4 V, tedy víc než 4,2 V. Ochrana v `.8` se neprojevila a v diagnostice po ní nic nezůstalo. Proč se deska zastavila tak brzy, není ověřené. Samotný procesor se zastavuje až pod 2,7 V, může to být obvod, který hlídá reset, nebo pokles jiného napětí na desce.
- **5 restartů** přibylo během klesání a návratu a poslední start deska označila jako tlačítko reset. Potvrzuje to riziko z bodu 1, výchozí nastavení se ale neobnovilo.
- **Plynule na nulu a zpátky, 3×:** heslo, popis i firmware v pořádku.

**Řešení ve `.8.1`:**

- nic se neukládá, když deska naměří méně než 4,5 V, na téhle desce je to ve skutečnosti asi 4,36 V,
- pokles asi o 6 % pod obvyklé napětí se zapíše do záznamu událostí s časem a nejnižší hodnotou, například „napětí procesoru kleslo na 4,38 V“,
- záznam i nejnižší napětí v diagnostice přežijí restart při krátkém poklesu. Po delším vypnutí zůstane jen „start po zapnutí napájení“,
- start po poklesu se nepočítá jako stisk tlačítka.

V simulátoru ověřeno na poklesu na 4,6 V dlouhém 5 ms. Na desce zatím ne.

### 5. Modbus RTU přes RS485 v pořádku

Převodník USB–RS485 s čipem CH340, 115200 Bd, 8N1, adresa 15.

- FC3 (29 registrů najednou, čidla), FC6 i FC16 fungují. Příkaz poslaný ze sítě je v registru hned vidět.
- Zprávu s vadným kontrolním součtem deska zahodí, na adresu 14 mlčí, neexistující registr a neznámou funkci odmítne správnou chybou.
- Po 40 náhodných zprávách dál odpovídá.
- **Zátěž 40 s:** Modbus, příkazy ze sítě a web najednou. Z 960 dotazů zůstal jeden bez odpovědi, žádná hodnota nebyla špatná, web 139/139. Příčina jedné chybějící odpovědi není zjištěná. Master musí dotaz zopakovat, jako u každého Modbusu.

### 6. Textové příkazy přes RS485 v pořádku

DIP6 = OFF, stejný převodník a rychlost.

- 20/20 příkazů ze sběrnice, 30/30 při současných příkazech ze sítě.
- Příkazy pro cizí adresy (1, 7, 14, 150), moc dlouhou zprávu a náhodná data deska ignoruje a dál poslouchá.
- Teplota čidla přijde na sběrnici i do sítě stejně. Zprávy mezi sítí a sběrnicí LED deska nepřeposílá, to umí jen reléová.

### 7. DIP přepínače se po zapnutí čtou správně

První pokus o textové příkazy selhal, protože deska běžela dál v Modbus RTU. Podezření bylo na chybné čtení DIP6 při startu. Podle doby běhu (659 s) a počtu restartů (0) se ale deska od přepnutí nerestartovala. Potom při 5 vypnutích na 1 až 10 s přečetla všech sedm přepínačů pokaždé správně. **Změna přepínače platí až po restartu.**

### 8. LED moduly a analogové výstupy v pořádku

- **LED 1 a LED 16:** správné barvy, stmívání až do zhasnutí i plynulé dýchání, také při 100 příkazech během 8 s. Hodnotil člověk okem. Ostatních 14 výstupů se nezkoušelo.
- **AO 1, 2, 6, 11 a 12:** všechny stejné, plný rozsah je asi o 1,5 % pod 10 V. Měřeno naprázdno. Ostatních 7 výstupů se nezkoušelo.
- **Kalibrace AO se nepřidává:** plný rozsah už výstup vyčerpal, korekce by uměla jen ubírat. Na vstupu 0–10 V s odběrem do 1 mA je úbytek na 10 m vodiče 0,5 mm² pod 1 mV. Přesný přepočet patří do řídicího systému.
- `dim 0` znamená zhasnuto, plný jas je `dim 255`.

## Jak se zkoušelo

- Heslo zadával člověk přímo do programu, nikam se neukládalo.
- Firmware byl ten, který prošel simulátorem: 105 654 B, CRC32 `319B8C08`.
- Postup a výsledek aktualizace: [zkouska-aktualizace-pres-web.md](zkouska-aktualizace-pres-web.md).
- Stav verze a co zbývá: [plan-22122026.8.md](plan-22122026.8.md).
