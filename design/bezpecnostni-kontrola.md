# Bezpečnostní kontrola verze 22122026.8

Kontrola kódu a pokusy o průnik v simulátoru, 31. 12. 2026. Na skutečné desce se zopakují pokusy označené ⚡.

## Opravené chyby

| Kde | Co šlo udělat | Dopad | Oprava a test |
| :--- | :--- | :--- | :--- |
| **Modbus TCP** ⚡ | Klient, který posílá dotazy a nečte odpovědi, zastavil program | Deska se po 8 s opakovaně restartovala a výstupy zhasly | Odpověď se posílá bez čekání, klient bez odezvy se po 1 s odpojí. Test `f_modbus` |
| **Modbus RTU** (RS485) | Dotaz na víc než 29 registrů přepsal cizí paměť. Totéž o jeden bajt dlouhá zpráva | Pád nebo nesmyslné hodnoty, i při platném dotazu | Deska odpoví chybou 3. Délka se hlídá i při zápisu. Test ve `fuzz` |
| **Modbus RTU** (RS485) | Trvalé rušení na lince nikdy neukončilo čtení | Restart desky | Čte se nejvýš 300 bajtů v kuse |
| **Modbus RTU**, reléová deska | Zápis i čtení mimo registry, předávala se velikost v bajtech místo v registrech | Přepsání cizí paměti | Předává se počet registrů. Test ve `fuzz` |
| **Zámek hesla** ⚡ | Po přihlášení technika přijala deska správné heslo i během zámku, z jakékoli adresy | Pět pokusů za 30 s neplatilo, šlo hádat bez omezení | Během zámku projde jen zařízení, ze kterého se někdo přihlásil naposledy. Test `f_lock` |
| **Analogové výstupy** | Přes Modbus šlo zapsat víc než 255 | Napětí neodpovídalo hodnotě | Víc než 255 znamená 10 V |

Modbus TCP i RTU jsou ve výchozím nastavení vypnuté. Chyby v Modbus RTU jsou i ve starších verzích a v původní knihovně. Soubor `Railduino_1_3.ino` se neměnil.

## Co obstálo

- **Přihlášení:** bez hesla se nic nezmění a nic neprozradí. Změnu z cizí stránky zastaví hlavička `X-Railduino`.
- **Vložení skriptu:** popis desky, adresy čidel a ladicí výpis se na stránku vkládají jen jako text.
- **Aktualizace:** cizí, poškozený ani neúplný soubor se nenainstaluje. Zápis mimo volnou část paměti firmware odmítne.
- **Dostupnost:** obsazená spojení, pomalé a nedokončené požadavky, zahlcení příkazy, dlouhé a náhodné pakety. Příkazy projdou a deska se vzpamatuje sama.
- **DHCP:** odpověď uříznutá, cizí, vadná, odmítnutá, zdvojená i s náhodným obsahem. Další pokus přijde po minutě.

## Omezení, která zůstávají

- HTTP není šifrované. Kdo poslouchá na síti, uvidí heslo.
- Příkazy po UDP, RS485 a Modbus nemají heslo. Filtr podle IP adresy jde v místní síti obejít.
- Kontrolní součet firmwaru chrání před chybou přenosu, ne před útočníkem, který zná heslo.
- **Kontrola firmwaru za běhu není ochrana proti útoku.** Pozná jen náhodné poškození paměti. Kdo nahraje vlastní firmware, dá do něj i správný součet.
- Podepsaný firmware by nepomohl: přes USB se dá obejít, protože zavaděč podpis neověřuje, a přes web by chránil jen před tím, kdo už zná heslo. Proto se neplánuje.
- Výpadek napájení přesně při ukládání hesla nechá desku bez hesla. Web to oznámí a vyzve k novému nastavení, viz [FW/README.md](../FW/README.md#ochrana-paměti).
- USB a tlačítko reset nemají žádnou ochranu. K desce se nesmí dostat nikdo cizí.
- Kdokoli v síti může pěti špatnými hesly zamknout přihlášení na 30 s, a to opakovaně. Naposledy přihlášené zařízení pracuje dál, Miniserveru se to netýká.
- Deska bez hesla přijme první heslo od kohokoli. Nastav ho hned při montáži.
- Se zapnutým Modbus TCP zdrží každý dotaz desku asi o 10 ms.

Hlavní ochranou je proto oddělená síť, do které nemají přístup cizí zařízení.
