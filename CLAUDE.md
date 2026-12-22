# Pokyny pro AI agenty

- Firmware desek Railduino (Arduino Mega 2560). Přehled, rozložení paměti a pravidla: [FW/README.md](FW/README.md). Testy: `tests/README.md`.
- Tento repozitář je **veřejný fork** `PavSedl/RAILDUINO`. Pull requesty zakládej do `onhala/railduino`, do původního projektu jen na výslovnou žádost. Nepiš sem nic z konkrétní instalace: adresy sítě, čísla čidel, názvy místností, hesla.
- Firmware z rozvaděče se nedá snadno zachránit. Před nahráním musí projít `tests/sim` a test na stole.
- Nikdy neposílej příkazy ani firmware deskám v provozu. Testy na stole používají jen adresy 14 a 15.
- `layout.h`, obsluha `WDT_vect` a protokol značky `RAILDUINO-FW:1:` jsou smlouva mezi starým a novým firmwarem. Bez rozmyslu je neměň.
- Každá změna firmwaru zvedá verzi a musí zůstat v limitu velikosti. Kontroluje to `python3 tests/sim/run.py build`.
