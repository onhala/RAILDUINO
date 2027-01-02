# Bezpečnost

Firmware ovládá skutečné výstupy v domě. Hlavní ochranou je oddělená síť bez cizích zařízení.

- **Web** je bez hesla jen pro čtení. Heslo nastav hned při montáži, první může nastavit kdokoli v síti.
- **HTTP není šifrované.** Web nezpřístupňuj z internetu, zvenku jen přes VPN.
- **Příkazy po UDP, RS485 a Modbus nemají heslo.** Filtr podle adresy Miniserveru jde v místní síti obejít.

Opravené chyby a známá omezení jsou v [bezpečnostní kontrole](design/bezpecnostni-kontrola.md).

## Nahlášení chyby

Bezpečnostní chybu nahlas soukromě přes [Report a vulnerability](https://github.com/onhala/RAILDUINO/security/advisories/new), ne ve veřejném issue. Opravuje se jen poslední verze v `master`.
