# Zkušební protokoly

Jeden protokol na každou verzi, která byla na skutečné desce. Bez protokolu se závěrem „vyhovuje“ se změna firmwaru nesloučí, hlídá to GitHub.

## Postup

1. Nahraj firmware na desku **na stole** a pusť [noční zkoušku](../bench/README.md#noc-bez-obsluhy-led-deska-od-22122026-8), aspoň 8 hodin.
2. Založ protokol ze záznamu: `python3 tests/bench/protokol.py SLOŽKA --commit COMMIT --hex LED.hex`.
3. Doplň ruční zkoušky, odchylky a závěr. Co se neměřilo, nech „neměřeno“ a napiš proč.
4. Přidej protokol do pull requestu. Simulátor se kvůli samotnému protokolu znovu nepouští.
5. U kontroly „zkouška na desce“ klepni na Review deployments a schval ji. Potom jde sloučit.

Do protokolu nepatří adresy sítě, čísla čidel, názvy místností ani hesla.

## Přehled

| Verze | Automatická část | Délka | Závěr |
| :--- | :--- | :--- | :--- |
| [`.6`](LED_22122026.6.md) | 215/237 | 11,8 h | nevyhovuje |
| [`.7`](LED_22122026.7.md) | 161/162 | 8,7 h | vyhovuje s výhradou |
| [`.8`](LED_22122026.8.md) | 15/19 | 0,9 h | nevyhovuje |
| [`.8.1`](LED_22122026.8.1.md) | 145/173 | 8 h | nevyhovuje |
| [`.8.2`](LED_22122026.8.2.md) | 180/192 | 8,2 h | nevyhovuje |
| [`.8.4.1`](LED_22122026.8.4.1.md) | 194/194 | 8,3 h | vyhovuje |
| [`.8.5`](LED_22122026.8.5.md) | 26/26 | 0,9 h | nedokončeno |

Verze `.8.3` a `.8.4` noc na desce neměly. Protokoly do `.8.5` vznikly zpětně ze surových záznamů. Co se s nálezy stalo, je v [nocni-zkousky.md](../../design/nocni-zkousky.md).
