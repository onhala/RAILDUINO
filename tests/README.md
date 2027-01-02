# Testy

| Složka | K čemu |
|---|---|
| [`bench`](bench/README.md) | testy skutečné desky na stole, s průvodcem na obrazovce |
| [`sim`](sim/README.md) | testy bez hardwaru v simulátoru |
| [`protokoly`](protokoly/README.md) | protokoly ze zkoušek na skutečné desce |

**Po změně firmwaru:** `sim/run.py build`, `scenarios` a `fuzz`, pak `release` a rychlý test na stole. Po změně aktualizace přes web navíc `cuts`. Do rozvaděče až po rozšířeném testu na stole.

U pull requestů, které mění `FW` nebo `tests`, spouští totéž (`build`, `scenarios`, krátký `fuzz`) GitHub Actions, viz `.github/workflows/firmware.yml`. Test na stole to nenahrazuje: sloučení změny firmwaru čeká na ruční schválení a [protokol ze zkoušky na desce](protokoly/README.md).
