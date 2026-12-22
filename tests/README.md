# Testy

| Složka | K čemu |
|---|---|
| [`bench`](bench/README.md) | testy skutečné desky na stole, s průvodcem na obrazovce |
| [`sim`](sim/README.md) | testy bez hardwaru v simulátoru |

**Po změně firmwaru:** `sim/run.py build`, `scenarios` a `fuzz`, pak `release` a rychlý test na stole. Po změně aktualizace přes web navíc `cuts`. Do rozvaděče až po rozšířeném testu na stole.
