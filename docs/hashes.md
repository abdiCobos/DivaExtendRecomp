# Hashes de referencia (NPJH50465 v1.01, JP)

| Archivo | Tamaño | SHA1 |
|---|---|---|
| ISO JP (PSN) | 1 799 192 576 | `1549099B9C2254088B87853B8554AFA840949D9F` |
| ISO JP «BAHAMUT» (UMD; base de los parches de fans; MD5 `4560397FDE6F5C6D468278B1EEFE4457`) | 1 799 192 576 | `02DE8C0E2F637FDF155A8BD2AC657013AC49D486` |
| `SYSDIR/EBOOT.BIN` (cifrado, `~PSP`, tag `0xD91613F0`, modo 9) | 7 185 664 | MD5 `4CF0292F462337A115F989C189E27428` |
| `SYSDIR/NPJH50465_EBOOT.BIN` (descifrado con `build/prxdec`) | 7 185 317 | `C140ECD714BFC5575AEC515C8146ADC75AD54F87` |

## Módulo

- Nombre `PdvApp` v1.1, PRX (`e_type` 0xFFA0), entry `0x001C1960`, gp `0x00007FF0` (relativo a la base).
- Segmento 0: 0x000000–0x567DB4 (código + datos de solo lectura). `.text` = 0x000000–0x3E3B90 (4 078 480 bytes).
- Segmento 1: 0x567DB8, 320 bytes en archivo y 251 432 en memoria (datos + BSS).
- Base de carga en Ghidra/PPSSPP: `0x08804000`.
- Imports: 29 bibliotecas, 265 funciones. Detalle en `docs/imports.md`.

- Código del EBOOT reubicado (4 078 480 bytes desde `0x08804000`, con las 5 instrucciones que cambian las traducciones de fans a cero), SHA256: `E8F033568DBEEE65CE4A181A6DF44A2017C199F94865E2BE72A381A90C546392`. Igual en la japonesa, la inglesa v2.0 rev3 y la española 3.01. Lo usa `modded_iso()`.
