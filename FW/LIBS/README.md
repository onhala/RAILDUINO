# Knihovny a jejich licence

| Složka | Autor | Licence | Změněno v tomto repozitáři |
|---|---|---|---|
| `RailduinoLed`, `RailduinoPanel`, `RailduinoUpdate`, `RailduinoWeb` | Ondřej Hala | GPL-3.0 nebo novější | vlastní |
| `MgsModbus` | Marco Gerritse, podle `Mudbus` od Dee Wykoffa | GPL-3.0 nebo novější | ano |
| `SimpleModbusSlave` | v souborech není uveden | GPL-3.0, podle [přiloženého textu](SimpleModbusSlave/gpl-3.0.txt) | ano |
| `ethernet` | Arduino LLC, Paul Stoffregen a další, viz [AUTHORS](ethernet/AUTHORS) | LGPL-2.1 nebo novější, některé soubory MIT, Apache-2.0 nebo GPL-2.0/LGPL-2.1, viz jejich hlavičky | ano |
| `DS2438` | Joe Bechter, [bechter.com](http://projects.bechter.com) | [vlastní, jen nekomerční použití](DS2438/LICENSE) | ano |
| `OneWire` | Jim Studt, Paul Stoffregen a další | MIT | ne |
| `FastLED` | FastLED | [MIT](FastLED/LICENSE) | ne |
| `WiFiManager` | tzapu | [MIT](WiFiManager/LICENSE) | ne, firmware ji nepoužívá |

**Známý problém:** knihovna `DS2438` dovoluje jen nekomerční použití a to se neslučuje s GPL. Je už v původním projektu. Plánuje se náhrada vlastním kódem nebo knihovnou se svobodnou licencí, do té doby platí omezení pro firmware obou desek.

**Nová knihovna** musí mít licenci slučitelnou s GPL-3.0, třeba MIT, BSD, Apache-2.0 nebo LGPL. Přidej ji do tabulky, a když ji změníš, napiš to i do záhlaví změněných souborů.
