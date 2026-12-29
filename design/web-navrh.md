# Návrh webu a jeho provozu pro 22122026.5

Klikací ukázka: [web-navrh.html](web-navrh.html). Stav: návrh ke schválení, ve firmwaru zatím nic z toho není.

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

1. Kontrola routeru nečeká: ping se odešle a odpověď se vyzvedne v dalších průchodech.
2. Když s deskou někdo prokazatelně komunikuje, ping se přeskočí.
3. Odpověď webu se posílá po kouscích, mezi nimi se vyřizují příkazy. Cíl: web nepřidá na jeden průchod víc než 5 ms (ověřit měřením).
4. Při návalu příkazů deska odpoví jen krátké „mám napilno“ a prohlížeč to zkusí později.
5. Žádné trvalé spojení (WebSocket, SSE): síťový čip má jen 4 spojení a jedno by bylo stále obsazené.

## Pravidla pro prohlížeč

1. Stránka se stáhne jednou a zůstane v mezipaměti podle verze firmwaru. Posílá se komprimovaná.
2. Názvy a nastavení se načtou při otevření a po změně. Pravidelně jen krátký živý stav.
3. Dotaz po 5 s, po 2 minutách bez dotyku po 15 s, ve skryté záložce vůbec. Další dotaz až po odpovědi na předchozí.
4. Při neúspěchu pauzy 2, 4, 8, 16 a 30 s.
5. Animace a vtipné texty běží jen v prohlížeči.

## Co uvidí člověk

- **Stáří dat:** deska nemá hodiny, pošle stáří měření v sekundách a čas dopočítá prohlížeč. Hodnota starší než 2,5 cyklu se označí jako neaktuální.
- **Čekání:** do 1 s nic, od 1 s poznámka v hlavičce, od 3 s domeček s rozsvěcenými okny. Po delším výpadku klidná zpráva, co zkontrolovat. Poslední známé hodnoty zůstávají vidět.
- **LED:** 16 výstupů najednou, úprava jen u vybraného. Dnes je na stránce 117 políček.

## Aktualizace přes web na deskách s různým zavaděčem

Jeden firmware pozná zavaděč podle otisku a použije jeho adresu zápisu. Neznámý odmítne.

- Dnes podporovaný: vstup `0x3F3E8`.
- Starší zavaděč z roku 2013: zápis stránky je v něm také, podle rozboru kódu od `0x3F89E`, s jiným rozložením proměnných (adresa stránky `Y+0x120`, adresa mazání `Y+0x132`, data `Y+11`). **Zatím jen přečteno z kódu, nevyzkoušeno.** Ověřit v simulátoru, pak na stole.

## Jak se pozná, že je hotovo

Stejný test s otevřeným a zavřeným webem: žádné hlášení o routeru, žádný reset sítě, nejdelší průchod programem srovnatelný (dnes bez webu 0,17 s) a žádný ztracený příkaz.
