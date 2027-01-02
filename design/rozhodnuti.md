# Rozhodnutí

Co se rozhodlo, proč a co z toho plyne. Nejnovější nahoře. Podrobnosti jsou v odkazovaných dokumentech.

## 2. 1. 2027

### `.8.5`: pět věcí přesunutých z `9.0`
Rozhodnutí majitele: udělat je hned a společně pro obě desky.
- **Vadné čidlo nebo sběrnice** hlásí červený pruh nahoře na všech stránkách, s jménem čidla a tlačítkem k čidlům. Platí stejné pravidlo jako pro 5 bliknutí kontrolky, jedna chyba čtení neplaší. Bez 24 V se nezobrazí, tam je příčina jinde.
- **Změněné DIP přepínače** pruh nahoře už měly, přibyla jen kontrola. Přepínač 7 (zakončení RS485) program nečte, restart proto nechce.
- **Pauza Miniserveru platí i pro Modbus RTU.** Dřív přes RS485 výstup změnil i v pauze. Teď zápis odmítne výjimkou 06 (zaneprázdněno), čtení jde dál. Zápis pro všechny (adresa 0) se zahodí bez odpovědi, tak to chce norma.
- **Kresba na telefonu:** po klepnutí je vidět ovládání a místo k trefení zahrnuje i svorky. Analogové výstupy jsou na prst moc úzké, klepnutí proto ukáže jejich dlaždice.
- **Kratší stránka na telefonu:** víc než 4 čidla se sbalí na řádek s teplotou, vadné zůstane rozbalené. Záznam se skládá pod sebe a neposouvá se do strany.

### `.8.5`: nálezy tří UX posudků
Posuzoval se telefon, stejné chování částí a texty. Opravené nálezy hlídá `web_click.py`.
- **„Slyší Miniserver“ počítá i Modbus a RS485.** Dřív jen UDP, deska řízená jinak trvale blikala 4×. Počítá se zápis, čtení ne, protože číst může i jiný program.
- **Číslo mimo rozsah se nikdy neodešle ani tiše neupraví.** Platí pro jas, dýchání, napětí i interval čidel. Pole se vrátí a pod ním je rozsah. Smazaný jas dřív zhasl LED.
- **Posuvník jasu** se při držení prstem nevrací a na klávesnici neztrácí fokus.
- **Nic neuskočí pod prstem:** výšku všeho, co nahoře přibude nebo zmizí, vyrovná `steady()`.
- **Výsledek je tam, kde se klepne:** odpočet hledání v hlavičce, konec pauzy na její kartě, výsledek zkušebního příkazu u jeho pole.
- **Enter dělá totéž co tlačítko vedle** u všech polí s tlačítkem. U zkušebního příkazu dřív dotaz otevřel a hned zavřel.
- **Rozepsaná IP adresa Miniserveru** nezmizí, když se mezitím uloží jiné pole.
- **Červené potvrzení** mají kroky, které zastaví řízení nebo něco smažou: restart, pauza, mazání názvů a základní nastavení.
- **Při výpadku** mají údaje jen ke čtení čas posledního stavu, „Zamčeno“ jen ovládání.
- **„Vše v pořádku“ ve zdraví desky** neplatí, když je zvýrazněný kterýkoli údaj nebo svítí varování nahoře.
- **Texty se ověřují proti firmwaru** (`texts()` v `run.py build`): rozsahy, napěťový limit, příkazy USB, lhůta resetu a názvy svorek.
- **Šířky mezi telefonem a počítačem** (nález majitele): 12 analogových výstupů se na 640 až 830 px mačkalo v jedné řadě a text přetékal. Do 1000 px jsou teď dvě řady po šesti. `web_click.py` prochází 16 šířek od 320 do 1280 px.
- **Kontrolky ve světlém režimu** (nález majitele na `.8.4.1`): černý podklad byl natvrdo v obou režimech. Teď má barvu podle režimu a zhasnutá LED je prázdné kolečko.
- **Rozbalovací seznamy** měly v Safari na Macu výšku 23 px místo 44. Mají teď vlastní vzhled, všude stejný.
- **Přepínače adresy měl web obráceně.** Správně je 1 = +8, 2 = +4, 3 = +2, 4 = +1, jako v dokumentaci výrobce. Ověřeno 2. 1. 2027 na desce: po přepnutí přepínače 1 hlásila `.8.4.1` DIP4. Adresu deska čte správně, chyba byla jen v popisu. Změněný přepínač je teď označený i v kresbě, ne jen v pruhu nahoře.

## 1. 1. 2027

### `.8.5`: nálezy z posouzení společného webu
Našlo je posouzení makety reléové desky, platí pro obě desky. Každý hlídá kontrola v `web_click.py`.
- **Během nahrávání firmwaru z téhle stránky** web tvrdil „Spojeno“ a dovolil měnit výstupy, i když stav nečetl. Teď píše „Nahrává se firmware“, hodnoty označí jako staré a ovládání zamkne.
- **Nepotvrzené napětí** se ukazovalo jako skutečné. Když deska příkaz nepotvrdí, vrátí se poslední potvrzená hodnota.
- **Připravené napětí mohlo přebít novější příkaz** z Miniserveru. Když se napětí mezitím změní, příprava se zruší a web to řekne. Samotný výpadek ji nezruší: pokud se hodnota nezměnila, dotaz pořád platí.
- **Drobnosti:** posuvník lícuje s popiskem, zaškrtávátko se nesmrští a dotaz na napětí přečte i čtečka. V Ladění se na telefonu vejde výběr, pole i Zastavit na jeden řádek.
- **Číslo se neláme od jednotky:** pevnou mezeru doplňuje `t()` ve všech textech, v souborech `lang` se píše obyčejná.

### `.8.5`: sloupec napětí v dlaždicích analogových výstupů
- **Rozhodnutí majitele, platí pro obě desky:** každá dlaždice má svislý sloupec plněný odspodu podle napětí, stejný jako v kresbě desky. Číslo výstupu, napětí i poznámka zůstaly.
- Kresba i dlaždice používají stejné funkce `tubeOf()` a `level()`. V kresbě je sloupec nižší (26 místo 32), aby se nedotýkal čísel nad ním a pod ním.

### `.8.5`: nastavování analogových výstupů bez ptaní
- **Přání majitele:** při zkoušení a zprovozňování se web nemá u každé změny napětí ptát.
- **Rozhodnutí:** v dotazu jsou dvě další volby, „Nastavit a u tohoto výstupu se neptat“ a „Neptat se u žádného výstupu“. Druhá nejdřív ukáže varování a pak je na všech stránkách červený pruh s tlačítkem Zase se ptát.
- **Samo skončí** 10 minut po poslední změně, při výpadku spojení, po obnovení stránky a když se stránka skryje. Volba u jednoho výstupu navíc při výběru jiného výstupu a jiné záložky webu. Nikam se neukládá a pro ostatní lidi neplatí.
- **Kdy se napětí odešle:** posuvník po puštění, nikdy během tažení. Číslo po Enter nebo tlačítku Nastavit, protože z „10“ by jinak nejdřív odešla 1. Klávesy na posuvníku jen připraví. Když prst posouvá stránku, nepošle se nic.
- **Vždy se ptá:** zkouška rozsahu, příkaz `ao` v Ladění, restart, pauza, mazání názvů, neznámá adresa Miniserveru, aktualizace a základní nastavení.
- **Zamítnuto majitelem:** tlačítka s pevnými skoky napětí (0, 5, 10 V). **Nepřevzato:** dotaz při každém skoku nad 2 V, vrátil by ptaní právě při zkoušení.
- **Reléová deska** převezme stejné chování pro analogové výstupy a PWM. Relé zůstává na „vyber a přepni“.
- **Opravená chyba:** zkušební příkaz `ao3  255` se dvěma mezerami nebo `ao3` bez hodnoty prošel bez dotazu, deska ho přitom provedla. Web teď příkaz čte stejně jako firmware.
- **Zbývá:** zkusit na iPhonu, že posuvník při posouvání stránky nezmění napětí.

### `.8.4.1`: legenda kontrolek ukazovala jiný stav než deska
- **Nález majitele při ruční zkoušce `.8.4`:** po klepnutí na Najít desku se na desce střídaly obě kontrolky, ale v Nastavení byl dál zvýrazněný řádek „4 bliknutí“. Chyba jen ve webu, deska blikala i hlásila stav správně.
- **Příčina:** deska posílá běžný stav (`light`) a hledání (`find`) zvlášť a legenda četla jen první z nich.
- **Stejná chyba byla i jinde, opraveno:**
  - při nahrávání z tohoto prohlížeče zůstal zvýrazněný starý stav, teď svítí řádek o nahrávání a lišta hledání zmizí,
  - bez spojení a při restartu web dál tvrdil poslední stav, teď nezvýrazní nic,
  - konec hledání a pauzy se projevil až s dalším načtením, teď hned. Po pauze není do načtení zvýrazněné nic,
  - legenda se překreslovala při každém načtení a tím přerušovala blikání, teď jen při změně.
- **Pravidlo:** pořadí ve webu (`signal()`) je stejné jako ve firmwaru (`statusLed()`): aktualizace, Najít desku, běžný stav. Při změně jednoho změň i druhé.
- **Testy na to chyběly.** Přibylo 20 kontrol každého stavu v prohlížeči (`web_click.py`) a scénář `web_lights`, který počítá skutečné blikání výstupů a porovná ho s hlášeným stavem. Na původním webu šest z nich selže.
- **Potvrzeno na iPhonu:** výběr `.hex` z `.8.3` funguje, `.8.4` se tak nahrála.
- **Výsledky v simulátoru:** scénáře, web i poruchy bez chyby, noc 33/33, náhodné vstupy a dlouhý běh obou desek v pořádku, 59 výpadků proudu při aktualizaci bez nové chyby (4× známá nultá stránka).
- **Chyba simulátoru, ne firmwaru:** při zkratu na 1-Wire na okamžik přebil zkrat vnitřní odpor procesoru a deska „viděla“ neexistující čidlo. Podle časování se pak odpojené čidlo někdy počítalo jako rušení. Simulátor teď drží zkrat trvale.
- **Na desce:** nahráno 1. 1. 2027 přes web, kontrolní součet sedí a nastavení zůstalo. Osmihodinová noc prošla bez jediné chyby, 194 ze 194 částí. Podrobnosti jsou v [nocni-zkousky.md](nocni-zkousky.md).
- **Přihlášení v Safari na Macu** (2. 1. 2027, se záznamem dotazů): po správném hesle okno znovu nevyskočilo, ani po obnovení stránky. Všech 27 dotazů šlo s heslem a deska neposlala žádnou další výzvu. Trvalo to asi minutu. O ikonu si Safari tentokrát neřeklo, proto se ověřila přímo: deska na ni výzvu neposílá.
- **Noc s `.8.5` se zatím nespouští** (rozhodnutí majitele). Do `.8.5` může ještě něco přibýt před sjednocením s reléovou deskou.

### `.8.4`: opravy po testu `.8.2` a kontrolky vedle sebe
- **Číslování:** oprava předchozí verze zvedne nebo přidá poslední číslo (`.8.3.1`), nová funkce zvedne číslo před ním. Tahle verze má opravy i nové kontrolky, proto `.8.4`. `.8.3` se na GitHub samostatně nevydala.
- **Zdržení webu 13–14 ms:** interval čidel se ukládal celý najednou a deska čekala na zápis do EEPROM, 3,4 ms na bajt. Nově se ukládá po bajtech mezi příkazy jako popis desky a web během zápisu počká na další průchod. Před restartem se rozepsaný interval dokončí.
- **Proč to simulátor neukázal:** EEPROM v něm zapisovala okamžitě. Teď má skutečnou dobu zápisu a neopravená verze v něm zdrží 15 ms. Hlídá to scénář `web_save`.
- **Co zůstává najednou:** heslo, povolená adresa a kalibrace 5 V. Mění se ručně a výjimečně.
- **Přihlašovací okno v Safari se na `.8.2` objevovalo dál**, i po správném hesle. Po restartu prohlížeče přestalo.
  - **Zjištěno záznamem dotazů:** hned po přihlášení si Safari osmkrát řeklo o ikonu webu (`favicon.ico`, `apple-touch-icon`) bez hesla a deska pokaždé poslala výzvu k přihlášení. Jiné výzvy po přihlášení nechodily.
  - **Oprava:** na ikonu se výzva neposílá, platí pro obě desky.
  - **Nepotvrzeno:** že okno otevírala právě ikona. Při záznamu nevyskočilo.
- **Kontrolky na desce** (přání majitele): v legendě jsou obě vedle sebe jako na desce, vlevo modrá a vpravo zelená. Aktuální stav má rámeček a štítek „teď“.
- **Výsledky v simulátoru:** všechny scénáře a poruchy, noc 33/33, náhodné vstupy po 40 000 krocích a dlouhý běh obou desek, 59 výpadků proudu při aktualizaci bez nové chyby (4× známá nultá stránka), web v Chromiu i v jádru Safari. Uložení intervalu zdrží web 10 ms.
- **Skutečná rychlost EEPROM odhalila tři nepřesnosti v testech, ne ve firmwaru:** příprava reléové desky končila dřív, než dopsala výchozí nastavení, a dva dotazy ve scénáři webu přišly moc brzy po uložení hesla (trvá asi 0,4 s).
- **Nahráno do desky** z iPhonu. Noc proběhla až s `.8.4.1`. Přihlášení v Safari se ověřilo taky až s ní.

### Test `.8.2` na desce, celkový výsledek
Přehled všech nocí a co se s nálezy stalo je v [nocni-zkousky.md](nocni-zkousky.md).

- **Přes 8 hodin bez pádu**, 180 ze 192 částí v pořádku. Na konci prošla třikrát po sobě aktualizace přes web tam i zpět.
- **Všech 12 chyb je zdržení webu** 13–14 ms při limitu 12 ms, jen v částech Ukládání nastavení a hesla a Náhodný provoz, v každém kole. Žádný příkaz se v nich neztratil.
- **Proti `.8.1`:** 12 chyb místo 28 a nejvýš 14 ms místo 20 ms.

### `.8.3`: zpřesnění měření 5 V
- **Nález majitele:** pole „5 V podle multimetru“ v Nastavení je nevysvětlené a mate. Neříkalo, k čemu je, neukazovalo současný stav a vymazání ho potichu zrušilo.
- **Rozhodnutí:** patří k měřené hodnotě, ne mezi běžná nastavení. Je v Ladění, Zdraví desky jako rozbalovací „Zpřesnit měření 5 V (nepovinné)“.
- **Podoba:** vysvětlení k čemu je a kde měřit, co deska teď měří a jestli je zpřesněná, samostatné Uložit a Zrušit zpřesnění. Hodnota mimo 4,5 až 5,5 V řekne, že je závada v napájení.
- **Řádek v diagnostice** se jmenuje „Napájení procesoru (má být 5 V)“ a ukazuje „teď … V, nejméně … V“.

### `.8.3`: výběr souboru na iPhonu
- **Nález z ruční zkoušky:** na iPhonu nešel vybrat soubor `.hex`, byl zašedlý. Stránka omezovala výběr na `.hex,.bin` a systém Apple typ `.hex` nezná.
- **Rozhodnutí:** omezení je pryč na obou deskách. Nic nechránilo, soubor stejně kontroluje stránka i deska podle obsahu.
- **Obejití na starší verzi:** nahrát tentýž firmware jako `.bin`.

### Web se zkouší i v jádru Safari
- **Proč:** opakované přihlašování i zašedlý soubor `.hex` našla až ruční zkouška v Safari. Automatické zkoušky běžely jen v Chromiu.
- **Rozhodnutí:** `tests/sim/web_safari.py` pouští všech 92 kontrol v jádru Safari, hlídá počet přihlašovacích oken a vybírá soubor z disku. Používá systémový WebKit bez okna, takže se v Safari nic nepovoluje.
- **Kontrola zkoušky:** se starým pravidlem z `.8.1` se okno otevře samo, s novým ne. Opakování okna se napodobit nepodařilo, to dělá až aplikace Safari.
- **Co nepokryje:** nabídku souborů a přihlašovací okno v iPhonu. Ty se při nové verzi jednou zkusí v telefonu.

### `.8.3`: výsledky v simulátoru
- **Noc** 33/33, web zdržel nejvýš 12 ms. Dlouhý běh obou desek a tři sady náhodných vstupů po 40 000 krocích bez chyby.
- **Výpadky proudu při aktualizaci LED desky:** se zamčeným i nezamčeným zavaděčem po 59 pokusech, 0 nových chyb, pokaždé 4× známá nultá stránka.
- **Zkouška na stole** obou desek v pořádku. Aktualizace přes web prošla na obou se zamčeným i nezamčeným zavaděčem.
- **Web:** 92 kontrol v Chromiu i v jádru Safari, přihlášení v jádru Safari i proti skutečnému firmwaru.
- **Na desce:** nahráno a výběr `.hex` na iPhonu funguje. Noc s `.8.3` nebyla, nahradila ji novější verze.

### Zkouška na stole v simulátoru: dvě chyby simulátoru
- **Nález (1. 1. 2027):** `bench relay` nenašla čidla a deska při aktualizaci přes web spadla. Firmware je v obou případech v pořádku.
- **Čidla:** simulátor po změně směru pinu zapomněl úroveň sběrnice 1-Wire.
- **Pád:** bez proměnné `LOCK` simulátor vracel místo zámkových bitů obsah paměti programu. Firmware proto volal zamčený zavaděč z roku 2013, který v simulátoru nebyl. Výchozí hodnota je teď 0xFF, tedy nezamčeno.

### `.8.2` má být finální verze LED firmwaru
- **Zadání:** obsahuje všechno rozhodnuté i rozpracované, je co nejlépe optimalizovaná a důkladně zkontrolovaná. Kvůli tomu se do ní přesunulo i to, co mělo přijít až v `.9`.
- **Co přibylo:**
  - **Zdržení webu:** odpověď na špatné heslo se posílá po částech.
  - **Signál aktualizace:** od začátku nahrávání do restartu bliká jen zelená. Po zrušení hned a po opuštěné aktualizaci za 20 s se vrátí běžný stav.
  - **Přihlašování v Safari:** příčina je potvrzená v systémovém jádru Safari. Když stránka zruší dotaz, u kterého čeká přihlašovací okno, Safari zapomene heslo a další dotaz okno otevře znovu. Na dotazy stránky teď deska výzvu neposílá, stránka ukáže kartu s tlačítkem a přestane se ptát. Po změně hesla se sama načte znovu.
  - **Změněné DIP přepínače:** hláška nahoře na všech stránkách, například „DIP6: při startu OFF, teď ON“, s tlačítkem na restart.
  - **Stavová zpráva** `railN st …`, popis je v `FW/README.md`. Nečekaný restart se hlásí 10 minut, změny nejvýš jednou za 5 s, na RS485 jde stejně jako teploty.
  - **Čidla bez 5 V:** web upozorní, když je vodič sběrnice v klidu pod 4,5 V. Změřeno na jedné desce (5,0 V s napájením, 4,0 V bez něj), proto to není závada v kontrolce ani ve stavové zprávě.
- **Velikost a paměť:** úpravy ušetřily asi 2,2 kB programu a 450 B RAM. Se vším novým zbývá v limitu 14,4 kB. Stránka je uložená ve dvou částech, takže pro ni už neplatí strop 32 767 B.
- **Nezávislá kontrola kódu** našla a opravily se:
  - Špatně zadaná kalibrace 5 V mohla trvale zablokovat ukládání, aktualizaci i vlastní opravu.
  - Stará záložka Ladění na pozadí mohla po změně hesla zamykat přihlášení všem.
  - Nečekaný restart by se po 49,7 dnech hlásil znovu.
  - Drobnosti: karta bez nového pokusu po výpadku, 401 místo 429 na konci zámku, odpočet Najít desku při aktualizaci, neplatné číslo v kalibraci ji smazalo.
- **Zkoušky v simulátoru (1. 1. 2027):**
  - Celá rozšířená noc 32/32, web zdržel nejvýš 11 ms. Všechny scénáře a poruchy v pořádku.
  - Výpadek proudu při aktualizaci: 59 pokusů, 0 nových chyb. Ve 4 byla přerušená nultá stránka, což je známé omezení: deska pak může potřebovat nahrání kabelem.
  - Dlouhý běh se zrychleným časem a přetečením `millis()` bez chyby na obou deskách.
  - Náhodné vstupy: osm různých sad po 40 000 krocích na každé desce. Firmware se kvůli nim neměnil, opravily se tři chyby v samotném testu: chybějící `isHexadecimalDigit`, název hlavičky porovnávaný podle velikosti písmen a změna výstupů na konci pozastavení, kterou test přičítal právě zpracovanému dotazu.
  - **Noc zkouší i novinky z `.8.2`:** nová část Stavová zpráva (každou minutu i při provozu, shoda s `/health`, pozastavení se hlásí a odvolá), v části Přihlašování se ověřuje, že dotaz stránky neotevře přihlašovací okno, a v části Přerušená aktualizace hlášení kontrolky. Na starší verzi se tyto zkoušky přeskočí.
  - **Co noc na stole nevyzkouší:** zkrat a odpojení čidla, chybějící 24 V a změnu DIP. Ověřuje je jen simulátor, na desce až testovací stav s UniPi.
- **Do `.8.2` nepatří:** posouzení UX celého webu, převod reléové desky a testovací stav s UniPi. Jsou to samostatné úkoly.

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

### Noc s `.8.1`, celkový výsledek
- **Celých 8 hodin bez pádu** a bez nečekaného restartu. 145 ze 173 částí v pořádku.
- **Všech 28 chyb je zdržení webu** nad limit 12 ms: 19× 13 ms, 6× 19 ms, 3× 20 ms. Opravuje ho `.8.2`, v simulátoru nejvýš 11 ms.
- **Příkazy:** beze ztráty do 250 za sekundu, nejvíc asi 330 za sekundu. Příkaz i s dotazem trvá 61 ms, volná paměť nejméně 1331 B.
- **Co dál:** na desku jde `.8.2` a na ní rozšířená noc i s novinkami.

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
- **Změněno 1. 1. 2027:** je už ve `.8.2`, viz výš.
- **Proč:** o problémech za běhu se má dát dozvědět bez otevírání webu. Do `.8.1` se už nepřidává.
