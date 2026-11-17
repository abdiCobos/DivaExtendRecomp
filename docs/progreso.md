# Progreso

## 2026-11-16: preparación

**Hecho**
- Repo git creado. El `.gitignore` excluye la ISO, `game/`, `refs/`, `tools/` y `build/`.
- ISO JP (NPJH50465 v1.01) extraída en `game/jp/`. El EBOOT sigue cifrado (`~PSP`).
- Repos de referencia en `refs/`: ProjectDivaRecomp, psprecomp (upstream y la rama `diva-recomp`), pspdecrypt, ghidra-allegrex, psp-ghidra-scripts y el conversor de charts 2nd→FT.
- Ghidra 12.2 y ghidra-allegrex v21.6 descargados en `tools/`. Sin instalar el plugin ni ejecutar.
- `scripts/cpk.py`: lector de CPK (TOC/ITOC, @UTF con XOR, CRILAYLA) probado con los 5 CPK del juego.
  - Archivos por CPK: Data 2952, Script 301, Sound 156, UmdData 200, Starting 2.
  - Ningún archivo usa CRILAYLA, así que esa parte **todavía no está probada con datos reales**.
  - `Diva2ExScript.cpk` tiene 148 charts `.dsc` (`pv_NN_{easy,normal,hard,extreme}.dsc`), todos empiezan por `01 00 00 00` y **no están cifrados**. También tiene 153 `.bin` (scripts de eventos, `Ex_mr_*`, `vrscript.bin`…).
- Skills del proyecto en `.claude/skills/`: `command-code`, `psp-extract`, `diva-formats`, `recomp-workflow`, `traduccion`.

## 2026-11-17: EBOOT descifrado y primer análisis

El usuario aprobó compilar y ejecutar psprecomp, pspdecrypt y Ghidra.

**Toolchain**
- Zig 0.x como compilador C/C++ (pip `ziglang`, `cmake` y `ninja`) en un venv en `%LOCALAPPDATA%\DivaExtendRecomp\toolchain`, igual que ProjectDivaRecomp. MSVC no compila el runtime: usa `dirent.h` y `__atomic_*` de GCC/Clang.
  - Como la app de Claude está empaquetada, `%LOCALAPPDATA%` se redirige a `...\Packages\Claude_*\LocalCache\Local\`.
- `build/allegrexrecomp/.../allegrexrecomp.exe`, compilado desde `refs/Rhalekey_psprecomp-diva`.
- `build/prxdec/prxdec.exe`: `scripts/prxdec/main.cpp` + `PrxDecrypter.cpp` y `libkirk` de pspdecrypt, sin zlib ni OpenSSL. Es GPL y de uso local.
- Ghidra 12.2 con la extensión ghidra-allegrex en `tools/ghidra_12.2_PUBLIC/Ghidra/Extensions/`, sobre Java 25 (Temurin).
  - El `.bat` falla si se llama desde Git Bash, porque la ruta tiene espacios. Llámalo desde PowerShell.
  - `support/launch.properties` lleva al final `VMARGS` que apuntan la configuración, la caché, `tmp` y `user.home` a `%USERPROFILE%\.diva-ghidra`. Con la carpeta por defecto, que la app redirige, Felix falla («data file must be inside the data dir»), y una ruta con espacios rompe el arranque de la JVM.
  - Proyecto analizado: `build/ghidra/DivaExtend.gpr` (EBOOT en base `0x08804000`, Allegrex). El análisis tardó unos 5 minutos y terminó bien, con 6 avisos de decompilación que saltan a direcciones sin reubicar (0x1CCxxx, 0x3Axxxx). Ábrelo con `tools/ghidra_12.2_PUBLIC/ghidraRun.bat`.

**Hecho**
- EBOOT descifrado: `game/jp/PSP_GAME/SYSDIR/NPJH50465_EBOOT.BIN`. Los hashes están en `docs/hashes.md`.
- El `decrypt` de psprecomp todavía no está implementado (fase 2b en su `docs/DECRYPT.md`). Por eso usamos prxdec.
- `scripts/prxinfo.py`: secciones, `module_info` e imports con sus NIDs.
- `scripts/nidcov.py` → `docs/imports.md`: **223/265 NIDs (84%) ya están en el HLE de psprecomp-diva**.
  - Faltan 42: scePower (7), sceRtc (5), sceMpeg AVC YCbCr (5, vídeo), ThreadMan (5), Kernel_Library (4), sceUtility GamedataInstall (4, la instalación de `DATA1.DNS`), NpDrm (3, por ser versión PSN), y sueltos de Display, Impose, Io, ModuleMgr, SysMem, Mp3 y Umd.
- `allegrexrecomp funcs/cover` informa **0 imports** y detecta funciones de más (73 810). **Causa:** en este EBOOT de PSN la tabla de nombres de secciones (sección 62, offset 0x567FC0, 1161 bytes) viene **en ceros**. psprecomp busca `.sceStub.text` por nombre (`container.c:340`), así que no encuentra la región de stubs ni el final de `.text`.
  - ProjectDivaRecomp no tuvo este problema porque su EBOOT (ULJM, UMD) conserva los nombres. Su `emit` solo añade `--hook <addr>` para sus parches.

## 2026-11-17: repo en GitHub y parche de psprecomp

- Repo: https://github.com/abdiCobos/DivaExtendRecomp (privado, MIT). Primer commit `3fb42ed` subido a `main`.
- **Parche** `patches/psprecomp-0001-stub-fallback.patch` (aplicado en `refs/Rhalekey_psprecomp-diva`, rama `divaextend-stub-fallback`). Si la tabla de nombres de secciones está vacía, `elf_parse` saca los stubs del `module_info` (`p_paddr` del primer program header → `stub_top`/`stub_end` → `funcs_p`) y recorta `.text` hasta donde empiezan.
  - Antes: 0 imports, 73 810 funciones, 2.41% de instrucciones inválidas.
  - Después: **238 imports**, 27 360 funciones, 0.09% inválidas.
  - Los stubs están en 0x3E3B90–0x3E43D8.
  - psprecomp sigue recorriendo toda la imagen («120% de .text»). Es intencional, para encontrar inicializadores de C++ fuera de `.text`.
- Pendiente: decidir si psprecomp entra como submódulo, apuntando a un fork en tu GitHub con este parche, igual que hace ProjectDivaRecomp.

**Siguiente**
1. Primer `allegrexrecomp emit` → `build/generated/` y revisar los avisos.
2. Primer `emit` a `build/generated/` y un host mínimo que cargue el módulo.
3. Stubs para los 42 NIDs que faltan, delegando los triviales (scePower, sceRtc) a Command Code.
4. Documentar el formato `.dsc` de extend (`docs/formats/dsc.md`).
