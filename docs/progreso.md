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

## 2026-11-17: C generado y primer build

- `allegrexrecomp emit <eboot> build/generated divaex` tarda 13 s. Genera 432 archivos (147 MB): `divaex_funcs_000..427.c` (27 360 funciones, 137 774 entradas interiores), `divaex_imports.c` (238 imports) y `divaex_register.c` (`psp_recomp_register`).
- **Trampas** (`psp_unimplemented`): 4650 en total, pero **todas** las VFPU sin decodificar (2734) y las instrucciones desconocidas están **fuera de `.text`**, es decir, datos que se tomaron por código.
  - Dentro de `.text` solo hay 238 `break`, que son asserts del propio juego. **Todo el código real se traduce, VFPU incluido.**
- Compila con Zig (`-O2 -w -fwrapv -fno-strict-aliasing -DPSPRECOMP_FAST_MEMORY`). El archivo más pesado tarda unos 22 s.
- `src/host/main.c`: host mínimo adaptado de ProjectDivaRecomp (MIT), sin extras. Carga el módulo, registra las funciones, abre la ventana, arranca el módulo y lanza un watchdog que muestra estadísticas cada 5 s y cierra tras N segundos.
- `CMakeLists.txt`: compila `diva_extend` con psprecomp desde `refs/` (parcheado) y el C de `build/generated/`.

### Parches de psprecomp (`patches/`, sobre `4dd4242` de Rhalekey/psprecomp `diva-recomp`)

1. `0001`: stubs de imports desde `module_info` cuando la tabla de nombres de secciones está en blanco.
2. `0002`:
   - El respaldo también localiza el propio `module_info`. Sin él, `emit` no leía la tabla de NIDs y los 238 thunks salían como «unlisted import».
   - El emisor escribe al final de la función las etiquetas que el cuerpo no llegó a emitir, porque se detiene en el primer hueco interior de otra función. Cada una lleva una trampa `psp_unimplemented(…, "label not emitted")`. Hay 20, todas en datos tomados por código, y antes rompían la compilación de 3 archivos.

Para aplicarlos: `git am patches/*.patch` sobre un clon de psprecomp en la rama `diva-recomp`, en el commit `4dd4242`.

### Build

- `cmake --build build/game --target diva_extend` (Zig, Ninja). El build completo tarda unos 6–7 minutos y genera `build/game/diva_extend.exe` (53 MB).
- Necesita `SDL3.dll` 3.4.18 (win32-x64, SHA256 `75C2C0FC…5F2C`) junto al exe, descargado de libsdl-org/SDL.

### Primer arranque (30 s)

Comando: `build/game/diva_extend.exe <eboot descifrado> game/jp game/data 30`. Log en `build/game/run.txt`.

- El módulo `PdvApp` carga en 0x00000000–0x00567DB4 y registra 165 344 funciones con sus entradas.
- `module_start` devuelve 0 y crea y arranca el hilo `user_main` (entry 0x001C1A80).
- Falta `sceKernelSetCompiledSdkVersion603_605` (0x1B4217BC). Es inofensivo, porque devuelve 0.
- **Bloqueo actual:** desde `ra=0x0001D854`, un bucle de escritura de bytes (memset/memclr) llega a `0x01800000` (= `MODULE_SPAN`) y sigue. El destino final se calcula como `0x01800000` (`t0`) y el tamaño sale negativo (`a2=0xFED078A6`). Después hay un desbordamiento de pila del host (0xC00000FD).
  - Hipótesis: el juego pide la memoria libre o el tamaño de la partición (sysmem) y el valor no encaja con el mapa que fija el host (`MODULE_SPAN 0x01800000`, `USER_MEMORY_END 0x0A000000`).
  - Hay que revisar en Ghidra la función que llama en 0x0001D854 y las llamadas a sysmem previas.

## 2026-11-17: ¡el juego arranca y dibuja!

**Causas raíz encontradas**
1. **Delay slot de llamadas** (parche `0003`). Un `jal` cuyo delay slot pertenecía a otra función «falsa» se emitía sin ejecutar el slot. Ejemplo: en 0x1D84C, `jal memset` / `ori $a2,1` borraba 0xFED078A6 bytes en vez de uno. Ahora el emisor ejecuta una copia del slot antes de la llamada y retoma en a+8.
2. **El EBOOT es un PRX reubicable y psprecomp no reubica.** Su cargador (`src/module.c`) carga solo el primer PT_LOAD, en su dirección tal cual, sin aplicar reubicaciones. Funciona con el primer DIVA (EBOOT de dirección fija), pero no con extend: 2 segmentos y 189 102 reubicaciones, 8154 de ellas relativas al segmento de datos.
   - Además, las semillas HI16/LO16 de psprecomp ignoran el segmento base, así que las referencias a datos se tomaban por punteros a código y creaban funciones falsas. Esa era la causa de fondo del punto 1.
   - **Solución:** `scripts/prxreloc.py` reubica el PRX en 0x08804000 (algoritmo de PPSSPP: R_MIPS_32/26/HI16/LO16 de tipo A) y escribe un ELF con un solo PT_LOAD contiguo y las reubicaciones con `r_offset` absoluto, para seguir usándolas como semillas. Resultado: `gp` 0x08D73DA8 y 23 729 funciones (antes 27 360, muchas falsas).
3. **HLE que faltaba** (parche `0003`): `sceKernelWaitSemaCB` (alias de WaitSema), `sceKernelMemset` y `sceKernelMemcpy` (el sistema de archivos de CRI limpia sus estructuras con ellas; el stub las dejaba con basura) y `sceDisplayIsVblank` (devuelve 0).

**Pipeline actual**
```
python scripts/prxreloc.py game/jp/PSP_GAME/SYSDIR/NPJH50465_EBOOT.BIN game/jp/PSP_GAME/SYSDIR/NPJH50465_EBOOT.reloc.elf
build/allegrexrecomp/.../allegrexrecomp.exe emit <reloc.elf> build/generated divaex
cmake --build build/game --target diva_extend
build/game/diva_extend.exe <reloc.elf> game/jp game/data 40
```
El host guarda una captura cada 5 s en `game/data/frame_NNNs.ppm`. `scripts/ppm2png.py` las convierte a PNG.

**Resultado (40 s)**
- Arrancan los hilos `user_main`, `igPSPPowerManager` (motor Alchemy), CRI FS (File Access, Memory File System, Data Decompression, Server Manager), CRI ADX (Audio, File, Idle, Wave out) y `SceWaveMain`.
- 981 flips y 372 513 comandos de la GE.
- **Muestra el logo «Presented by SEGA» y la pantalla de aviso de autoguardado, que espera ○.** Sin caídas.
- Siguen faltando: `sceKernelSetCompiledSdkVersion603_605`, `sceImposeSetLanguageMode` y `sceNpDrmSetLicenseeKey`. Las tres son inofensivas con su retorno 0.

## 2026-11-17: pantalla de título y menú

**Entrada**
- El runtime ya lee teclado y mando cuando la ventana tiene el foco:
  - Teclado: **Z = ✕, X = ○, A = □, S = △, Q/W = L/R, Enter = Start, Retroceso = Select**, y las flechas como cruceta.
  - Mando: XInput (Xbox) o SDL3.
- **Modo sin manos** (`DIVAEX_AUTO`): una lista de botones separados por comas (`circle,none,start,up,circle`). Desde el segundo 20 pulsa uno cada 3 s durante 100 ms y repite el último. Admite pasos de espera `until:DIR=VAL[/botón]` (ver «recorrido por todos los modos»). Mientras está activo, la entrada real no cuenta.
- `DIVAEX_SHOT_MS`: intervalo entre capturas (por defecto, 5000).
- `scripts/run.ps1 [-Seconds N] [-Auto] [-Keys "..."] [-NoBuild]`: compila, ejecuta y convierte las capturas a PNG.

**HLE** (parche `0004`): `sceUtilityGamedataInstall*` es un diálogo que termina enseguida. Los datos de `INSDIR` siguen leyéndose del disco.

**Resultado** con `-Keys "circle,none,none,start,up,circle,..."`:
1. El logo de SEGA y el aviso de autoguardado (○ lo cierra).
2. Título animado en 3D con «PRESS START BUTTON».
3. START abre el menú NEW GAME / LOAD GAME / GAME DATA INSTALL. El cursor empieza en LOAD GAME y arriba lo mueve a NEW GAME.
4. LOAD GAME sin partida: `savedata` en modo 4 (LISTLOAD) devuelve «no data», como debe.
5. **NEW GAME → pantalla negra.** El juego sigue vivo: unos 50 flips/s, la GE trabaja, no hay caídas y no aparecen funciones del sistema nuevas sin implementar.

**Audio**: `src/host/audio_out.c` copiado de ProjectDivaRecomp (MIT, waveOut, sin dependencias) y conectado con `psp_audio_set_sink`.
- `DIVAEX_MUTE=1` deja el audio a su ritmo real pero a volumen cero. `scripts/run.ps1` lo activa salvo que se pase `-Sound`.
- El sonido real todavía no se ha escuchado.

**Depuración de la pantalla negra tras NEW GAME** (pendiente)
- No es el audio: con salida de audio sigue en negro.
- No es la lectura de archivos: con `PSPRECOMP_TRACE_IO=1`, los 5 CPK se abren al arrancar y después de NEW GAME no se abre nada. No se abre ningún `.pmf`.
- `DIVAEX_DUMP=1` vuelca los hilos al final. Todos ciclan con normalidad (`user_main` en su bucle de frames) y `CRI FS Data Decompression` estaba en la CPU en el momento del volcado.
- Con 3 minutos de prueba sigue negro: unos 42 flips/s y unos 135 000 comandos de GE por segundo.
- **Hipótesis principal:** `psp_display_capture` lee el framebuffer de la memoria emulada, y el renderizador GL podría estar dibujando solo en la ventana (por ejemplo, una escena 3D sin copiarla a la VRAM emulada). Comprobar la ventana real o una captura del lado GL (`psp_render_gl_take_screenshot`).

**Renderizador OpenGL** (2026-11-17): el host usaba el rasterizador por software de psprecomp. Ahora elige `gl` (OpenGL 3.3, como ProjectDivaRecomp) a 2x (960×544). `DIVAEX_RENDERER=software` vuelve al de CPU y `DIVAEX_SCALE=1..8` cambia la resolución. Las capturas `frame_*_gl.ppm` salen del lado GL, es decir, de lo que muestra la ventana.
- **Con GL, NEW GAME también da negro en la ventana real**, así que el negro es de verdad.
- `DIVAEX_DUMP=1` ahora vuelca también los contadores de llamadas HLE. Comparando el título (34 s) con el negro (60 s), **no aparece ninguna llamada nueva** tras NEW GAME: sigue el mismo bucle (GE, pantalla, `sceCtrlPeek`, `sceUmdGetDriveStat`, audio) y llama mucho a `sceKernelGetSystemTimeWide`.
- Hipótesis: el juego espera algo de su propia lógica, como un temporizador o un estado. Relacionado con el ritmo anómalo de unos 220 vblanks/s.

### Avance rápido y juego manual (2026-11-17)

- **Tab** (con la ventana enfocada) sube el refresco a 4x mientras se mantiene, y el juego va unas 4 veces más rápido. `DIVAEX_TURBO=1` lo deja fijo.
  - Con turbo, el aviso de autoguardado llega a los ~16 s en vez de ~25 s. La carga inicial depende más de la lectura de archivos que del refresco.
- `Jugar.bat`: ejecuta el build actual con sonido y sin límite de tiempo, para jugar a mano.
- Mando Xbox (XInput), según el mapeo por defecto de psprecomp: A = ✕, B = ○, X = □, Y = △, LB/LT = L, RB/RT = R, Start = Start, Back = Select, cruceta = cruceta.
- Probado sin efecto: copiar `INSDIR/DATA1.DNS` a `ms0:/PSP/SAVEDATA/NPJH50465INSTALL/`. Tras NEW GAME el juego ni siquiera lo abre.

## 2026-11-18: opciones en settings.ini

`game/data/settings.ini` (lo leerá y editará el launcher): renderizador, escala, modo de ventana, suavizado, contador de FPS y volumen. Detalles en `docs/launcher.md`.

## 2026-11-18: rendimiento y ritmo de frames

**Medido antes:** unos 37 FPS en el título y entre 39 y 42 en la canción, irregulares (frames de 16 y de 33 ms mezclados), con aproximadamente un núcleo de CPU ocupado.

**Herramientas nuevas** (todas solo para depurar):
- `PSPRECOMP_TRACE_HLE_*`: la traza HLE lleva marca de tiempo (QueryPerformanceCounter, en ms).
- `PSPRECOMP_TRACE_GE_TIME=1` → `ge_time.txt`: cuándo empieza y cuánto dura cada lista, cada flip y cada callback de la GE.
- `DIVAEX_VBTRACE=1` → `vbtrace.txt`: el bucle de vblank del host.
- `scripts/timeline.py build/game` junta las tres en una sola línea de tiempo.
- **Perfilador por muestreo** (`src/host/sampler.c`):
  - Se activa con `DIVAEX_SAMPLE=<ms desde el que empezar>`; `DIVAEX_SAMPLE_THREAD=user_main` muestrea un solo hilo.
  - Cada ~1 ms detiene los hilos y anota dónde están. Si el hilo está fuera del exe, desenrolla la pila para saber desde qué función nuestra se llegó, y guarda cadenas de 5 llamadas.
  - Necesita el build con símbolos: `cmake -DDIVAEX_PROFILE=ON` en `build/game-prof` (Zig genera un `.pdb`, que DbgHelp lee).
- Los hilos del juego tienen nombre en Windows (`SetThreadDescription`).

**Hallazgos**
1. **El juego usaba la GPU integrada** (Intel Iris Xe, `igxelpicd64.dll`) en un portátil con RTX 3050. Windows asigna la integrada a quien no pide otra.
   - Ahora el host exporta `NvOptimusEnablement` y `AmdPowerXpressRequestHighPerformance`.
   - La lista principal del PV bajó de ~7 ms a ~0,65 ms, y el total de la GE por frame de ~9,5 ms a ~2,8 ms.
2. **El hilo principal no está limitado por la CPU:** el código del juego apenas aparece en el perfil. `user_main` pasa ~49 % esperando el vblank y ~43 % el semáforo de la GE.
3. **El ritmo de frames lo decidía una carrera entre hilos.**
   - El flip lo hace el manejador de vblank del juego (`0x08AC99B8` → `0x08AB6BC8(obj, 2)` → `0x08AB6CF8`). Hay una cola de flips en `obj+560`: si la GE ya terminó el frame (`obj+512 ≥ id`), llama a `sceDisplaySetFrameBuf` y el manejador lanza la primera lista del frame siguiente.
   - El hilo principal encola el flip **después** de despertar del vblank (`WaitVblankStartCB` → `DelayThreadCB(1 ms)` → cola), así que el flip ocurre en el vblank **siguiente**.
   - Antes, la interrupción la daba un bucle del host que despertaba por su cuenta, entre 1 y 2 ms antes o después que el hilo principal. Según quién ganara, el frame duraba 1 o 2 vblanks.
   - **Arreglo (parche `0010`):** la interrupción de cada vblank se entrega una sola vez y **antes** de que siga quien espera ese vblank, como en la PSP. La entrega quien llegue primero: el bucle del host o el propio `WaitVblank`.
   - **Resultado:** 30,0 FPS estables en el título y en la canción, con frames regulares de 33 ms. Es el ritmo que imponen el orden de la PSP y la lógica del juego; la lógica sigue corriendo a 60 Hz.
4. **Los picos de 40 ms en el flip** se repetían cada 5 s: eran las capturas del modo de prueba, que leen la imagen de la GPU. Ahora, al jugar normalmente (sin segundos en la línea de órdenes ni `DIVAEX_SHOT_MS`), el host no hace capturas ni escribe estadísticas.
5. **NID informativos implementados** (devuelven 0): `sceKernelSetCompiledSdkVersion603_605`, `sceImposeSetLanguageMode`, `scePower_469989AD` y `sceNpDrmSetLicenseeKey`.

## 2026-12-08: pantalla ancha (fase G0 y G2)

- **Qué se probó:** el lienzo ancho que el runtime heredó del port del primer DIVA (`psp_render_gl_set_wide(1)` y la vista 2, «mostrar más»), activado en el host. La prueba fue en una ventana de 1682×713 (~21:9), con partida nueva hasta una canción (como `soak.ps1`) y una captura de la ventana cada 6 s.
- **Lo que funciona sin hacer nada más:**
  - Los avisos, el logo de Crypton, el título, los menús de traspaso y de instalación, la pantalla de carga y los resultados ocupan todo el ancho. El fondo se extiende, y las piezas 2D pegadas a un borde se van a ese borde (el logo del título a la derecha, la lista de canciones a la izquierda, el panel del personaje a la derecha).
  - **Las canciones muestran escenario de verdad a los lados:** en ねこみみスイッチ aparecen los personajes chibi y el fondo que en la PSP quedan fuera. El renderizador ensancha la proyección por su cuenta, y el juego **no** descarta los modelos de fuera de la vista de la PSP (el riesgo que apuntaba el plan). Las notas, la barra de arriba (con su marcador de avance) y la de vida siguen en su sitio.
  - El ritmo no cambia: 28,9 flips/s a escala 2 durante 170 s.
- **Lo que falla (G1):** las barras de abajo. En la lista de canciones la de botones se corta por la izquierda («ーセレクト» en vez de «△:キャラクターセレクト»), y «ITEM» queda del otro lado de sus rayas. La lógica que recoloca la barra reconoce las piezas de la hoja de botones del primer DIVA, no las de Extend.
- **Arreglo de la línea de indicaciones (parche `0026`):** con una captura por segundo en 480×272 se ve que la de la lista de canciones corre de lado como una marquesina. En pantalla ancha, cada palabra iba al borde más cercano según dónde estuviera, y la línea se partía en dos. Ahora, si en este cuadro o en el anterior una indicación de abajo cruza el borde de la PSP (fuera de las canciones), se quedan todas donde las pone el juego, y el lienzo ancho muestra la línea continuando hasta los dos bordes. Las indicaciones quietas («◇:移動 ○:選択 ✕:戻る») siguen yendo al borde derecho.
- **Opción (G2):** «Pantalla ancha» en el launcher y `pantalla_ancha` en `settings.ini`, **experimental y desactivada por defecto**. Con el renderizador por software no hace nada (el interruptor se apaga). `DIVAEX_WIDE=0|1|2` la fuerza en las pruebas.

## 2026-12-08: FFmpeg propio en Linux, distribuciones probadas con Docker y opciones de texturas

- **Qué ofrece cada distribución** (contenedores de Docker, `apt`/`dnf`/`pacman`):

  | Distribución | glibc | SDL3 | libavcodec |
  |---|---|---|---|
  | Ubuntu 22.04 | 2.35 | no | no (en la imagen base) |
  | Ubuntu 24.04 | 2.39 | **no** | 60 (FFmpeg 6.1) |
  | Ubuntu 25.10 | 2.42 | 3.2.20 | 61 |
  | Ubuntu 26.04 | 2.43 | 3.4.2 | 62 |
  | Debian 12 | 2.36 | **no** | 59 |
  | Debian 13 | 2.41 | 3.2.10 | 61 |
  | Fedora 42 / 43 | 2.41 / 2.42 | 3.2–3.4 | 61 (`libavcodec-free`, sin H.264) |
  | Arch | 2.44 | 3.4.22 | FFmpeg 9.1 |

  El juego abre `libavcodec.so.62` (FFmpeg 8), que casi ninguna trae, y en Fedora el de serie no decodifica H.264. Por eso los vídeos salían en negro fuera de Ubuntu 26.04.
- **FFmpeg propio (`divaex.c`):** «prepare» baja el FFmpeg 8.1 LGPL de BtbN para Linux (el mismo lanzamiento que usa el launcher de Windows; 63 MB, comprobado por SHA256). Saca solo `libavcodec`, `libavutil`, `libswresample` y `libavformat` a `build/game` con el nombre que abre el juego (171 MB del paquete se quedan sin extraer) y su licencia como `FFMPEG-LICENSE.txt`. Piden glibc 2.28.
  - «play» pone `build/game` en `LD_LIBRARY_PATH` del juego. Un RUNPATH en el ejecutable no basta: no llega a las dependencias de lo que se abre con `dlopen` (libavcodec pide libavutil por su nombre), y Zig pone RUNPATH aunque se pida RPATH.
  - Probado en WSL (que tiene su propio FFmpeg 8 en el sistema): el juego carga las de `build/game`, y el vídeo de apertura se decodifica («movie opened», ATRAC3plus abierto).
  - «play» también lo baja si el juego se preparó con una versión que no lo hacía.
- **Volver a enlazar tras una actualización (`divaex.c`):** como `sdk.txt` en Windows. La huella de `sdk/lib` y `sdk/host` queda en `build/game/sdk.txt`; si cambia, «play» vuelve a enlazar (unos segundos) antes de abrir el juego. Probado borrando `sdk.txt`.
- **Bibliotecas en otras distribuciones** (el juego preparado en WSL, `ldd` dentro de cada contenedor con SDL3 y GL instalados): Ubuntu 25.10, Debian 13, Fedora 43 y Arch encuentran todo. Ubuntu 24.04 y Debian 12 no tienen SDL3 en sus repositorios, así que no se puede jugar ahí sin compilarla. Va en `LEEME.txt` y en el mensaje de error de «prepare».
- **Opciones de texturas (Fase E1 y E2, parche `0025`):**
  - `texturas = juego | suave | pixel` y `anisotropico = 0 | 2 | 4 | 8 | 16` en `settings.ini` (`DIVAEX_TEXFILTER` y `DIVAEX_ANISO` para pruebas). En el launcher: selector «Texturas» e interruptor «Anisotrópico» (16×, o lo que dé la gráfica), apagados con el renderizador por software.
  - Solo cambian las texturas del juego. Las imágenes que el juego dibuja para volver a leerlas y los reemplazos en alta resolución conservan su filtro.
  - El anisotrópico necesita niveles más pequeños: se generan (`glGenerateMipmap`) para las texturas que se leen suaves, una vez por subida. Si la gráfica no tiene `GL_EXT_texture_filter_anisotropic`, el registro dice «not available» y no hace nada.
  - Medido en Windows (Iris Xe, escala 3, partida nueva hasta la lista de canciones, 140 s): las tres variantes a ~29 flips/s y el mismo brillo medio en cada captura (las pantallas negras son transiciones, iguales en las tres). «Píxel nítido» se nota en el pelo y en los fondos; el anisotrópico, poco de frente.

## 2026-12-08: canción completa en Linux (WSL), audio de WSLg y paquete 0.9-prueba

- **Canción completa:** con partida nueva y ○ cada 3 s (`DIVAEX_AUTO`, como `scripts/soak.ps1`), el juego de Linux en WSL jugó ねこみみスイッチ hasta los resultados y siguió 6 min sin caídas.
  - En la canción y en los resultados: 30 FPS estables, como máximo 5 pausas de más de 50 ms por minuto.
- **Menús lentos a veces:** en «Traspaso de datos» y en la lista de canciones bajó a 5–9 FPS en tres corridas, con d3d12 y con llvmpipe por igual. En otra corrida idéntica fue a 30 FPS todo el tiempo.
  - En Windows la misma secuencia va a 30 FPS.
  - Los tiempos por hilo (`DIVAEX_DUMP`) se parecen a los de Windows, sin ningún hilo ocupado.
  - Lo más probable es que sea la máquina virtual de WSL y no el juego. **Pendiente:** confirmarlo en un Linux real.
- **Audio con ruido en WSLg:** el usuario oía ruido y sonido a ratos.
  - Un tono limpio con SDL3, sin el juego (`tono.c`: S16 estéreo a 44,1 kHz con callback, como `audio_out.c`), también sonaba con ruido. Cambiar el tamaño de bloque (384 a 2931 frames) no dio un resultado repetible.
  - El juego produce el mismo audio en los dos sistemas (~172 bloques/s), pero en WSL la cola de `audio_out.c` se llena hasta su tope (1000 ms) y en Windows se queda en 20–30 ms. O sea, la salida de WSLg (PulseAudio por escritorio remoto) consume menos de lo que debe.
  - **Conclusión:** es el audio de WSLg y no el port. No se cambió nada. En un Linux real el sonido va directo a la tarjeta.
- **Paquete `DivaExtendRecomp-0.9-prueba-linux.tar.gz`** (solo local, 2 MB), con los arreglos de la ventana en WSLg (parche `0024`) y la GPU automática.
  - Probado desde cero en WSL: `prepare` con la ISO tardó 5 min (incluye bajar Zig y pspdecrypt), y el juego arrancó con D3D12 sin variables de entorno.

## 2026-12-08: en WSL el juego se veía trabado (ahora dibuja con la GPU)

- **Síntoma:** en WSLg el juego se veía como a 10 FPS.
- **Lo que medimos:**
  - El juego en sí va bien: en los menús (pasando el aviso con `DIVAEX_AUTO`) da 30 flips/s, con un intervalo de 33,4 ms (p99 33,5) y presentes de ~4 ms, igual que en Windows.
  - Da lo mismo con llvmpipe que con d3d12, así que el problema no estaba en lo que mide el juego.
  - Se descartaron el audio (SDL `dummy`, `pulseaudio`, `pipewire`), leer el disco por `/mnt/c` (9P) y el ritmo de los vblanks.
  - El aviso de autoguardado va a 20 flips/s en Linux y a 30 en Windows. No se investigó.
- **Causa probable:** WSLg copia cada fotograma de la ventana a Windows con la CPU («COPY MODE»), y Mesa dibujaba por defecto también con la CPU (llvmpipe).
- **Arreglo (`src/host/main.c`):** si existe `/dev/dxg` (la GPU de Windows en WSL) y Mesa trae `d3d12_dri.so`, el juego pone `GALLIUM_DRIVER=d3d12` antes de abrir la ventana. Si el usuario ya puso `GALLIUM_DRIVER` o `LIBGL_ALWAYS_SOFTWARE`, eso manda.
  - Se comprueba que el controlador exista porque con uno inexistente Mesa no hace respaldo y GLX falla con `BadValue`.
  - El usuario confirmó que con la GPU se ve fluido.

## 2026-12-07: la ventana de Linux se veía vacía en WSLg

- **Síntoma:** el usuario oía el juego, pero la ventana no aparecía, o aparecía vacía con «[WARN:COPY MODE]» en el título. Las capturas del modo de prueba sí salían bien, porque se leen de la imagen del juego en la GPU y no de la ventana.
- **Causa:** el compositor de WSLg no tiene `fifo-v1`, así que SDL usa X11 (XWayland). Ahí, con GLX, eligió el visual **DirectColor** 0x3f2, y XWayland/WSLg dejaba esa ventana vacía. Con `SDL_VIDEO_X11_VISUALID=0x023` (TrueColor) el juego se vio.
- **Arreglo (parche `0024`):**
  - En X11 la ventana usa EGL (`SDL_HINT_VIDEO_FORCE_EGL`), que elige el visual TrueColor 0x23 sin tener que nombrarlo. La variable de entorno sigue mandando.
  - `SDL_RaiseWindow` trae la ventana al frente al crearla.
- **Sin probar:** Wayland nativo (`SDL_VIDEODRIVER=wayland`) también se veía vacío en WSLg, y no se investigó más.

## 2026-12-07: idiomas en Linux (español e inglés) con un rasterizador TTF propio

- **`src/lang/ttf.c`:** lee y dibuja texto con una fuente TrueType, en C puro y sin GDI ni FreeType.
  - Lee `cmap` (formatos 4 y 12), `loca`/`glyf` (contornos simples y compuestos: las letras con acento son compuestas) y `hmtx`.
  - La cobertura sale de la acumulación de área con signo por segmento, como font-rs, con las curvas cuadráticas aplanadas.
  - Imita a `CreateFont(-px)` + `TextOut(1, 1)` de GDI: ancho = suma de avances redondeados + 4, alto = `usWinAscent` + `usWinDescent` + 2, línea base en 1 + ascent.
  - No hace hinting ni kerning (TextOut tampoco aplica kerning). Una gamma de 0,75 en el suavizado compensa que GDI engorda los trazos al aplicar el hinting.
- **`test_ttf`** (ctest `ttf`) dibuja 6 textos de los estilos de las imágenes. En Windows además los compara con GDI:
  - Ancho, alto y línea base coinciden en los 6.
  - La tinta queda entre 1 % y 13 % por debajo, con una diferencia media de 3 a 9 sobre 255 por píxel.
  - A ojo, son iguales salvo el grosor.
- **`divaex`** arma los idiomas incluidos igual que el launcher de Windows: el EBOOT con las frases, el parche `Diva2ExData.cpk.divaex` con la fuente y las 68 imágenes redibujadas, el disco con enlaces duros y `lang.ini`.
  - La primera vez elige el idioma del sistema (`LC_ALL`, `LC_MESSAGES` o `LANG`): `es*` → `es-MX`, `ja*` → japonés y el resto → `en`.
  - `divaex lang es-MX|en|ja` lo cambia.
  - `divaex play` rehace un idioma si cambió su tabla, `letras.txt`, la fuente o `divaex`.
- **Probado en WSL desde cero** con `LANG=es_MX.UTF-8`:
  - Se armaron los dos idiomas: 2595 frases cada uno y 16 letras nuevas.
  - El aviso de autoguardado sale en español con acentos, y «○:Confirmar», que es una imagen redibujada con la fuente TTF, se ve bien.
- **Atajo (shortcut):** el orden de los pasos de `build_lang` y `build_lang_cpk` está repetido en `launcher.c` (con `wchar_t` y GDI) y en `divaex.c`. Las piezas comunes (`lang.c`, `cpk.c`, `font.c`, `image.c`) son compartidas.

## 2026-12-07: preparar y jugar en Linux desde la terminal (Fase F, F4) y paquete de Linux

- **`divaex` (`src/launcher/divaex.c`):** la orden de Linux, en C puro con rutas UTF-8.
  - `divaex prepare <iso>` hace los mismos 6 pasos que «Preparar juego» en Windows: SHA1 de la ISO, extracción, descifrado, reubicación, generación del C y compilación con Zig en paralelo.
  - `divaex play`, o `divaex` sin nada, abre el juego con el idioma de `settings.ini`, si está instalado, y deja su registro en `build/game/run.txt`.
  - Usa `sha1sum`, `sha256sum`, `curl` o `wget`, y `tar`. Los `.zip` los abre ella misma, con el `inflate` de `png.c`, que ahora también ofrece `raw_inflate`.
- **El EBOOT se descifra con pspdecrypt compilado en el equipo del jugador.** El binario oficial de Linux (1.0, de 2021) pide `libcrypto.so.1.1`, y las distribuciones actuales traen OpenSSL 3.
  - Se descarga el código del commit `c156627` (el mismo de `refs/`, zip de 121 KB con SHA256 fijo).
  - Con Zig se compila `PrxDecrypter.cpp` y `libkirk` junto con nuestro `scripts/prxdec/main.cpp`, que va en el paquete como `sdk/prxdec.cpp`. Es lo mismo que el `prxdec` del equipo de desarrollo, sin OpenSSL ni zlib.
  - Por eso Zig se descarga en el paso 3 y no en el 6.
- **El enlace en el equipo del jugador** toma `libSDL3.so.0` y `libGL.so.1` del sistema por su ruta completa: el `.so` sin número solo viene con los paquetes `-dev`. Si falta SDL3, `divaex` dice qué instalar.
- **La reubicación del EBOOT** se separó del launcher en `src/launcher/prxreloc.c`, compartido por Windows y Linux. El `reloc.elf` que sale en Linux es idéntico al de Windows, y el C generado también, salvo los saltos de línea.
- **Sin depuración:** con Zig para Linux se enlaza con `-s`, y el juego se compila con `-g0`. El ejecutable pasa de 246 MB a 54 MB, y los binarios no llevan rutas de esta máquina.
  - El RUNPATH a `tools/linux-lib` que añadía CMake desapareció al pasar la carpeta con `-L` (parche `0023`).
- **Paquete de Linux:** `package.ps1` arma también `build/package/DivaExtendRecomp-<versión>-linux.tar.gz` (2 MB). `scripts/tar_linux.py` le pone los permisos de Linux, que Windows no guarda.
  - Lleva `divaex`, `bin/allegrexrecomp`, `sdk/` (runtime, host, cabeceras, hooks y `prxdec.cpp`), `lang/`, `fonts/`, `LEEME.txt` (de `scripts/paquete/LEEME-linux.txt`), los avisos y las licencias.
  - Pasa las mismas comprobaciones que el de Windows: sin nombre de usuario ni archivos del juego.
- **Probado en WSL:**
  - Con el paquete descomprimido desde cero, `divaex prepare` terminó en 2 min 20 s, descargas de Zig y pspdecrypt incluidas.
  - `divaex play` abre el juego.
  - Si se vuelve a preparar, tarda 43 s: `allegrexrecomp` no reescribe el C que no cambia, así que no se recompila nada.
- **Atajos (shortcut):**
  - Los idiomas aún no se arman en Linux: las imágenes traducidas necesitan dibujar texto con una fuente TTF, y en Windows eso lo hace GDI. El juego sale en japonés.
  - Faltan los DLC, la huella de «ya preparado» (`prepared.txt`), volver a enlazar cuando cambia el runtime (`sdk.txt`) y el actualizador.
  - El texto de `divaex` solo está en español.

## 2026-12-07: el binario de Linux se compila desde Windows con Zig (Fase F, F3)

- **`cmake/zig-linux.cmake`:** toolchain de CMake que usa el Zig del toolchain (`zcc.cmd`) con destino `x86_64-linux-gnu.2.31`. Con glibc 2.31 el binario sirve en Ubuntu 20.04 y en cualquier distribución posterior, Steam Deck incluida.
- **Lo que no trae Zig** lo da la carpeta `tools/` (fuera de git), copiado de Ubuntu en WSL:
  - `tools/linux-include`: las cabeceras de SDL3 y de OpenGL (`GL/`, `KHR/`).
  - `tools/linux-lib`: `libSDL3.so` y `libGL.so`, **solo para enlazar**. El binario guarda sus SONAME (`libSDL3.so.0`, `libGL.so.1`) y usa las del sistema del jugador.
- **Runtime (parche `0023`):** si no encuentra SDL3 instalado, CMake acepta `PSPRECOMP_LINUX_INCLUDE` y `PSPRECOMP_LINUX_LIB`.
- **Proyecto:** con Zig se usa `-mcpu=x86_64_v2` (Zig no entiende `-march=x86-64-v2`); con gcc o clang, `-march`.
- **Compilar:**
  ```
  cmake -S . -B build/linux -G Ninja --toolchain cmake/zig-linux.cmake -DCMAKE_BUILD_TYPE=Release -DPSPRECOMP_LINUX_INCLUDE=<repo>/tools/linux-include -DPSPRECOMP_LINUX_LIB=<repo>/tools/linux-lib -DPSPRECOMP_FFMPEG_INCLUDE=<cabeceras de FFmpeg>
  ninja -C build/linux diva_extend allegrexrecomp
  ```
  Las cabeceras de FFmpeg son las mismas de Windows, porque las funciones se cargan con `dlopen`.
- **Resultado:**
  - `diva_extend` completo, con el C generado, se compila en 112 s.
  - En WSL arranca igual que el de gcc, y más fluido: 1044 flips en 40 s frente a 771.
  - Pide `libSDL3.so.0`, `libGL.so.1` y glibc ≤ 2.27. `allegrexrecomp` para Linux también funciona.
- **Pendiente:**
  - **Enlazar en la máquina del jugador.** El launcher de Linux (F4) compilará el C generado allí y necesitará enlazar contra `libSDL3.so.0` y `libGL.so.1` del sistema por su ruta, porque el `.so` sin número solo viene con los paquetes `-dev`.
  - **Quitar la información de depuración** a los binarios: Zig la deja aunque se pida `-g0`.
  - **El paquete de Linux** (`sdk/` con el runtime y el host para Linux) se arma cuando exista el launcher que lo use (F4).

## 2026-12-07: el juego arranca nativo en Linux (Fase F, hito F2)

- **Entorno:** WSL2 con Ubuntu 26.04 y WSLg (OpenGL 4.5 por llvmpipe, sonido por PulseAudio), con gcc, Ninja, `libsdl3-dev` 3.4.2 y las cabeceras de FFmpeg 8.0 (`avcodec 62`, la misma serie de DLL que en Windows).
- **Runtime (psprecomp, parche `0022`):**
  - `include/psprecomp/port.h`: en Windows solo incluye `windows.h`; en Linux da lo poco de Win32 que usa el runtime (tiempos, `Sleep`, atómicos, secciones críticas con pthread, `MoveFileExA`).
  - `window.c`: nueva rama `PSPRECOMP_SDL` con una ventana SDL3 en su propio hilo. El teclado se traduce de los códigos virtuales de Windows a SDL, así que `settings.ini` sirve igual. Mandos con `SDL_Gamepad`. F11 y Alt+Enter cambian a pantalla completa.
  - `render_gl.c`: contexto, `SwapBuffers`, VSync y funciones de GL con SDL3 en vez de WGL.
  - `mpeg.c`: FFmpeg con `dlopen` (`avcodec-62.dll` → `libavcodec.so.62`).
  - CMake: en Linux busca SDL3 y OpenGL y compila el renderizador GL. Los 21 tests del runtime pasan.
- **Host:**
  - `main.c`: sin Win32 en Linux. El arranque corre en un hilo con pila de 64 MB, porque en Linux la del hilo principal la fija `ulimit` (8 MB).
  - `audio_out.c`: en Linux sale por SDL3 (`SDL_OpenAudioDeviceStream` con un callback que mezcla), con bloques de 512 muestras.
  - `sampler.c`: el perfilador por muestreo solo existe en Windows.
- **Resultado:** con el C generado compilado por gcc, el juego arranca en WSL, pasa los logos y el aviso de autoguardado, y reproduce el vídeo de apertura con FFmpeg del sistema. El sonido sale sin cortes apreciables (8 subidas sin datos en 40 s). Con llvmpipe da ~19 flips/s; con una GPU real debería ir a 30.
- **Windows sigue igual:** compila y arranca con los mismos cambios.
- **Atajos pendientes:**
  - En Linux no hay turbo con Tab.
  - El renderizador por software no se muestra.
  - El mensaje de GDI del render GL es un stub.
  - SDL3 va enlazado, no cargado al vuelo.
- **Siguiente:** F3, compilar para `x86_64-linux-gnu` con Zig desde Windows y armar el paquete de Linux.

## 2026-12-07: los vídeos del juego se ven (FFmpeg), issue #3

- **Issue #3:** «pantalla negra en la intro» al dejar el juego quieto en el título. Es el vídeo de demostración (`media/movie/*.pmf`: `Opening`, `Bonus01` y `Bonus02`).
- **Causa:** el reproductor de psprecomp (`mpeg.c`, igual que el del port del primer DIVA) decodifica con FFmpeg, cuyas DLL carga al vuelo. Nuestra build se compilaba sin `PSPRECOMP_FFMPEG_INCLUDE`, así que `sceMpegInit` fallaba y el juego se quedaba en negro.
- **Con FFmpeg:** el vídeo de apertura se reproduce entero, con 3182 imágenes de 480×272 y sonido ATRAC3plus. Extend usa el camino RGB (`sceMpegAvcDecode`, ya implementado), así que las 5 funciones YCbCr que faltaban no hacen falta.
- **Qué FFmpeg:** la misma build que ProjectDivaRecomp: BtbN `ffmpeg-n8.1.3-9-g29e619e767-win64-lgpl-shared-8.1` (LGPL, 77 MB, SHA256 `3E47BDA1…811A`).
  - **Las cabeceras** están en `tools\` (fuera de git), y `package.ps1` compila el runtime con ellas.
  - **Las DLL no van en el paquete.** El launcher descarga el zip al preparar el juego (`fetch_ffmpeg`), comprueba su huella y extrae solo `avcodec`, `avutil`, `swresample`, `avformat` y la licencia en `build\game`. Después borra el zip.
  - **Instalaciones anteriores:** JUGAR las descarga una vez por sesión si faltan.
  - **Si falla la descarga:** no es un error. El juego funciona igual, con los vídeos en negro como antes.
- **Probado desde cero con el paquete 0.8:**
  - «Preparar juego» tardó 525 s, con las descargas de Zig y FFmpeg, y dejó las 4 DLL y `FFmpeg-LICENSE.txt`.
  - El juego en español, quieto en el título, reproduce el vídeo («movie opened», 3182 imágenes) y se ve en las capturas.
- **Sin probar:** la descarga desde JUGAR en una instalación ya preparada, y los vídeos `Bonus01/02`, que usan el mismo camino.
- **Riesgo:** BtbN borra sus autobuilds con el tiempo. Si esa URL desaparece, habrá que apuntar a otra build LGPL de la misma versión de las DLL (`avcodec-62`) y actualizar la huella.

## 2026-12-07: el actualizador ya no falla con SDL3.dll en uso

- **Síntoma:** al pulsar «Actualizar», el registro decía «ERROR: no se pudo copiar …» y «No se pudo actualizar». Al cerrar y abrir, el launcher ya era la versión nueva. Le pasó al usuario de la 0.5 a la 0.6 y de la 0.6 a la 0.7.
- **Causa:** desde la 0.5, el launcher carga `build\game\SDL3.dll` para leer el mando, y Windows no deja sobrescribir una DLL en uso. El exe ya se apartaba como `.old` antes de copiar; la DLL no.
- **Arreglo:**
  - `copy_tree`: si un archivo no se puede sobrescribir, lo renombra a `.old` y vuelve a copiar.
  - `delete_old`: al abrir el launcher, borra los `.old` de la carpeta del paquete y sus subcarpetas, salvo `game\`.
- **Probado** con un servidor local y `SDL3.dll` cargada por otro proceso:
  - `--update-install` termina con 0 y deja `DivaExtendRecomp.exe.old` y `build\game\SDL3.dll.old`.
  - Al abrir el launcher, se borran los dos.
- **Quien actualice desde la 0.7** aún verá el error una vez, porque lo que instala es el launcher viejo. Desde la versión que lleve este arreglo, ya no.

## 2026-12-07: CPK virtual: un idioma ocupa unos MB en vez de 514

- **Antes:** cada idioma incluido (`en`, `es-MX`) tenía su copia de `Diva2ExData.cpk` (514 MB, más los sustitutos) solo para cambiar la fuente y unas 60 imágenes.
- **Ahora:** en `game\lang\<código>\disc\` el CPK es un enlace duro al japonés y a su lado va `Diva2ExData.cpk.divaex`, de 12 MB (`en`) o 16 MB (`es-MX`). Lleva dos tramos: la tabla TOC nueva y lo que se añade tras el final original.
- **Quién lo lee:** el host. Registra el gancho `psp_io_set_open_hook`, que psprecomp ya tenía. Al abrir un archivo del disco para leer, si hay un `<archivo>.divaex` al lado, el juego ve el archivo con esos tramos cambiados (`src/host/overlay.c`). No hizo falta parchear el runtime.
- **Si no cuadra:** si el parche se hizo para otro original (otro tamaño), se ignora y el juego lee el japonés tal cual.
- **Lo escribe** `cpk_write_overlay` (`src/lang/cpk.c`), con la misma colocación que `cpk_replace`. Rehacer los dos idiomas tarda 1,5 s; antes había que copiar 1 GB.
- **Al actualizar:** JUGAR rehace los idiomas (el launcher es más nuevo que su `lang.ini`), borra la copia vieja y deja el parche, así que se recuperan ~1 GB solos. El juego se vuelve a enlazar porque cambió el host (`sdk.txt`).
- **Probado:**
  - Leído a través del parche, cada idioma es idéntico byte a byte a la copia completa que hacía la versión anterior (`test_png --overlay`: 525 989 888 y 529 557 504 bytes).
  - `test_png` prueba el lector con un original pequeño: todas las posiciones y largos, el tramo dentro del archivo y el que lo alarga, y un parche que no corresponde.
  - Con `PSPRECOMP_TRACE_IO=1`, el juego en español abre `Diva2ExData.cpk` como «provided» y arranca.
  - El usuario lo vio en el juego: los acentos y las imágenes traducidas se ven bien.
- **La traducción de terceros** (`Project_Diva_Extend__Spanish_v3`, de un xdelta) no cambia: sigue con su copia.

## 2026-12-07: «Preparar juego» no rehace nada si ya está al día

- **Antes:** cada clic repetía los 6 pasos. El paso 5 vuelve a escribir todo el C generado y, al tener fecha nueva, el paso 6 lo recompilaba entero: varios minutos para nada.
- **Huella:** al terminar se guarda `build\prepared.txt` con la ISO (ruta, tamaño y fecha; no el SHA1, que lee 1 GB), el SHA256 de la lista de hooks y el de `allegrexrecomp`. Son lo único que decide el C generado. El runtime no va aquí: si cambia, JUGAR vuelve a enlazar (`sdk.txt`).
- **Al pulsar «Preparar juego» con la huella igual y el juego listo:** un aviso dice que ya está al día y no hace nada. Ofrece rehacerlo desde cero (con «No» por defecto), por si una instalación quedó rota.
- **Modo de prueba:** `--prepared` devuelve 0 si está al día y 1 si no.

## 2026-12-07: diva_extend.exe sin argumentos abre el launcher

- Con doble clic, `diva_extend.exe` mostraba su uso en una terminal y se cerraba. Parecía roto.
- Ahora, si la terminal es solo suya (`GetConsoleProcessList` == 1), la esconde y abre el launcher: `..\..\DivaExtendRecomp.exe` en el paquete, o `diva_launcher.exe` al lado en desarrollo. Si no lo encuentra, un aviso en español e inglés dice que se abra `DivaExtendRecomp.exe`.
- Desde una terminal sigue escribiendo solo el uso.
- La terminal puede asomar un instante: el juego es de consola para que el launcher guarde su salida en `run.txt`.

## 2026-12-07: fondo del launcher con las pantallas de carga

- Nueva opción **Fondo** en el launcher: la portada (PIC1, como antes), una pantalla de carga al azar (se sortea cada vez que se abre) o una de las 32.
- Las pantallas son `load_00.png` a `load_31.png` de `Diva2ExData.cpk`: texturas indexadas de 512×512 con la pantalla de 480×272 en (16, 120).
- El launcher saca de tu copia la que se elige, a `game\data\launcher\fondos\` (fuera de git), y la recorta al dibujarla.
- Se guarda en `settings.ini` como `fondo` (0 portada, -1 al azar, 1..32). El juego ignora esa clave.
- El panel de opciones crece 34 px hacia arriba para la fila nueva. La opción se desactiva mientras no haya juego preparado.

## 2026-12-07: el launcher se maneja con el mando

- **Lectura del mando:**
  - Con `build\game\SDL3.dll` (PlayStation, Nintendo y otros), cargada por su ruta completa. Si no está, XInput.
  - Se lee 30 veces por segundo, en el temporizador de la ventana.
  - Con el juego (u otra ventana) delante no se lee nada y los mandos de SDL se cierran, para no pelear con el juego por el DualSense.
- **Foco:** un contorno rosa.
  - Cruceta o stick para moverse: al objetivo más cercano en esa dirección, con el desvío lateral penalizado ×3.
  - Izquierda/derecha sobre una lista, el volumen o un botón del mando de «Controles» cambian su valor.
  - A/Cruz elige, B/Círculo vuelve (cierra el panel o cancela la espera de tecla) y Start juega.
  - Una dirección mantenida se repite tras 0,4 s.
- **Paneles:** dentro de «Controles» y «DLC», el foco recorre sus casillas (`g_dh`) y los botones de arriba.
- **Diálogos de Windows** («¿Seguro?», elegir archivo): el mando se traduce a teclas (flechas, espacio, Esc) con `SendInput`.
- **Teclado:** las flechas, Intro, Espacio y Esc mueven el mismo foco. El ratón, al moverse, lo quita.
- **Pruebas:** capturas `--shot … foco` y `--shot … foco-controles`. No se probó con un mando real: aquí no hay ninguno conectado.

## 2026-12-07: versión y actualizador en el launcher

- **Versión:** `DIVAEX_VERSION` (caché de CMake, «dev» por defecto). `package.ps1 -Version X` la fija antes de compilar. Se ve arriba a la derecha del panel izquierdo («v0.4»).
- **Comprobación al abrir:**
  - Solo en el paquete y con versión distinta de «dev».
  - Un hilo pide `api.github.com/repos/abdiCobos/DivaExtendRecomp/releases/latest`, con `?t=` para saltarse la caché de WinINet.
  - Compara `tag_name` por números con la versión propia.
  - Solo ofrece la actualización si el Release trae un `.zip` de este repositorio con `digest` SHA256: la huella que GitHub calcula de cada asset.
  - Si hay una versión nueva, aparece el botón rosa **Actualizar a vX** y un aviso en el estado.
- **Instalación:**
  1. Confirmación. Si el juego está abierto, pide cerrarlo primero.
  2. Descarga a `build\update`, comprueba el SHA256 y descomprime con `tar.exe`.
  3. Renombra el exe en uso a `.old` (no se puede sobrescribir) y copia el paquete encima de la carpeta. El zip no trae `game\`, `build\obj` ni `settings.ini`, así que no se tocan.
  4. Abre el launcher nuevo y se cierra. El nuevo borra el `.old` al abrir.
  5. Al pulsar JUGAR, el reenlace por la huella de `sdk\` (abajo) y `lang_stale` rehacen lo que haga falta.
- **Pruebas:** `--update-check` y `--update-install` (sin reiniciar). `DIVAEX_UPDATE_API` cambia la dirección y quita la restricción al repositorio, para probar con un servidor local.
  - Contra GitHub real: una 0.2 ve la v0.3, y una 0.4 no ve nada.
  - Con un servidor local: la 0.2 se actualizó a 0.4. Con la huella alterada no instala y el exe queda igual.
- **Probado por el usuario (v0.6):** el botón «Actualizar» desde la ventana descarga, instala y reinicia en la versión nueva. La 0.3 no tiene actualizador: quien la tenga debe bajar la 0.4 a mano una vez.

## 2026-12-07: el launcher vuelve a enlazar solo tras una actualización

- Al enlazar, el launcher guarda en `build\game\sdk.txt` la huella SHA256 de `sdk\lib\libpsprecomp.a` y de cada archivo de `sdk\host`.
- Si al pulsar JUGAR la huella no coincide, o falta (paquetes 0.1 a 0.3), vuelve a enlazar en un hilo y luego lanza el juego. Solo se enlaza: los `.o` del juego siguen al día.
- No se usa la fecha de los archivos, porque al descomprimir el zip conservan la del paquete, que puede ser anterior a la del exe.
- Modo de prueba: `--relink`. Devuelve 2 si no hacía falta, 0 si enlazó bien y 1 si falló.
- Con esto, quien actualice ya no necesita pulsar «Preparar juego».

## 2026-12-06: issues de GitHub (cierre en Coffee Lake, mandos Sony, reasignar controles)

- **Issue 1, «se abre una ventana y se cierra» (Intel UHD 630):** `run.txt` muestra la excepción `0xC000001D` (instrucción ilegal) dentro del exe.
  - **Causa:** Zig compila por defecto para la CPU de quien compila. El runtime (`libpsprecomp.a`), los objetos del host y el launcher del paquete salieron de un Alder Lake, con GFNI, VAES, AVX-VNNI, MOVDIRI y SERIALIZE. Un Coffee Lake no tiene esas instrucciones.
  - **Arreglo:** `-mcpu=x86_64_v2` (SSE4.2, CPUs desde 2009) al compilar y enlazar en CMake. El C del juego lo sigue compilando el launcher en cada PC, para su CPU.
  - Quien ya tenga el juego preparado debe pulsar «Preparar juego» otra vez con el paquete nuevo, para volver a enlazar el exe.
- **Issue 2, mandos de PlayStation:**
  - El runtime ya lee cualquier mando con SDL3 si `SDL3.dll` está junto al exe, pero el paquete no la traía y solo funcionaba XInput.
  - Ahora `package.ps1` deja `build\game\SDL3.dll` (SDL 3.4.18 oficial, zlib) y su licencia en `licencias/`.
- **Reasignar controles:**
  - `settings.ini` tiene `teclas` y `mando`: 12 números cada uno, en el orden de `PSP_BIND_*`. El host los aplica con `psp_window_set_key` y `psp_window_set_pad`. Los valores por defecto están en `settings_reset_controls()`.
  - El launcher tiene un panel **Controles**:
    - **Teclado:** se hace clic y se pulsa la tecla.
    - **Mando:** se elige entre los botones físicos por posición (Cruz / A, L1 o L2…).
    - Si el botón elegido ya lo usaba otro, se intercambian. «Restablecer» vuelve a los de siempre.

## 2026-12-03: pendientes pequeños revisados

- **Ventanas de resultados en español** (`result_win_nm`, `result_win_edit`), hechas por un subagente. Según el criterio del glosario, sus etiquetas son interfaz:
  - NOTAS TOTALES, TASA DE ÉXITO, PUNTUACIÓN DE ETAPA, BONO DE COMBO y PUNTUACIÓN CHANCE TIME;
  - PUNTUACIÓN TOTAL, PUNTOS y PUNTOS TOTALES;
  - en los botones, OBJ. AYUDA, REPETIR y VOLVER;
  - en el título, JUGAR EDICIÓN;
  - siguen igual COMBO y los juicios;
  - 4 estilos nuevos (`res_*`).
- **El registro del launcher en inglés:** `logf_` pasa su formato por `T()`, y la tabla `UI_EN` tiene los 74 mensajes del registro. Probado con `--lang-update`, que ahora carga las opciones: «language es-MX… / font: 16 new letters… / 2 languages rebuilt.».

- **Miniatura gris del contenido extra:** es de diseño. Los `.EDAT` de canciones de DIVA 2nd (p. ej. `B/B010.EDAT`, 36 archivos) traen chart (`*.dsc`), audio (`*.aix`), modelos y animaciones (`*.igb`), letra y la tarjeta de inicio `901_start.png`, pero ninguna miniatura para la lista de canciones. El juego pone la predeterminada.
- **A3 (importar sin el menú del juego):** sigue en espera. Es un proyecto aparte, no un pendiente pequeño: la única vía segura es llamar a la rutina del juego (`0x0896291C`) sin su pantalla.
- **514 MB por idioma** (la copia de `Diva2ExData.cpk`): se podría evitar con un CPK «virtual». **Hecho el 2026-12-07**, sin tocar psprecomp (ver arriba).

## 2026-12-02: idiomas incluidos en el launcher (B3.6)

**Armado automático:**
- **Al preparar el juego,** el launcher arma todos los idiomas de `lang\` (cada `<código>.txt`; se saltan `letras.txt` y `*_imagenes.txt`) con `build_lang`.
- **Al pulsar JUGAR,** `build_builtin_langs(1)` rehace los que falten o estén desactualizados: si su `lang.ini` es más viejo que sus tablas, `letras.txt`, la fuente o el propio launcher. Así una actualización del port llega sola y las instalaciones preparadas con un launcher anterior también los reciben.
- **Probado con `--lang-update`** (nuevo, hace lo mismo que JUGAR): con el launcher recién compilado rehace los 2, sin cambios 0, y tras tocar `lang/en.txt` solo el inglés.

**El idioma de Windows por defecto:** en la primera preparación, y si no hay idioma elegido, se usa Español (México) si Windows está en español, English en cualquier otro, y japonés si Windows está en japonés.

**El launcher en inglés:**
- **Cómo:** `T(L"texto en español")` busca su traducción en la tabla `UI_EN` (62 textos: botones, opciones, estados, diálogos y el panel de DLC).
- **Qué idioma usa:** el del juego si es incluido (`en` o `es-*`); con el japonés o una traducción de terceros, el de Windows.
- **Cuándo cambia:** `load_options` y `save_options` la actualizan, así que cambia al momento con el selector.
- **Probado con `--shot`:** la ventana principal y el panel de DLC en inglés. Para la prueba se cambió y luego se restauró `settings.ini` del usuario.
- **El registro técnico** de la preparación sigue en español: es un atajo.

**Probado desde cero con el paquete 0.2** (2,6 MB, ahora con `lang\` y `fonts\`), descomprimido en una carpeta limpia:
- `--prepare` tardó 268 s, con las descargas de pspdecrypt y Zig, y armó `en` y `es-MX` (2 595 frases, la fuente y 54/64 archivos de imagen e índice).
- El juego arranca en español a 30 FPS.
- **Sin probar:** la elección del idioma de Windows. En modo `--prepare` no hay ventana que guarde `settings.ini`; en la ventana lo guarda `WM_APP_DONE`.

## 2026-11-30: imágenes restantes, índices de hojas y barra de ayuda (B3.5, 3.ª vuelta)

**Imágenes:** un subagente redibujó 18 imágenes más (32 en español y 27 en inglés), con 26 estilos nuevos en `image.c`.
- **Incluyen:** ayudas de controles (`menu_help_*`, 100 por idioma), perfil, resultados, títulos de sistema (`mtit_base_*`), modo Edición, objetos 【HELP】/【CHALLENGE】, la miniatura del tutorial y las etiquetas LOGRO, PERSONAJE PREDET., OBJETO, EQUIPAR y SIN IMAGEN.
- **Criterio (glosario):** dificultades, juicios y rangos en inglés.
- **Sin tocar:** la pantalla de título, los iconos EDIT/SAVE DATA y las ventanas de resultado (TOTAL NOTES…), todo en inglés en el original.

**La barra de ayuda del menú principal** («◇:移動 ○:選択…»):
- **Cómo se encontró:** volcando las texturas (`DIVAEX_TEXDUMP=<carpeta>`, nuevo en `main.c`). Se arma con piezas de `menu_help_01/02`, que ya estaban traducidas.
- **Por qué salía cortada** («Movi», «Eleg»): el juego recorta cada pieza al rectángulo de su hoja.

**Los índices de las hojas:**
- **Formato:** cada imagen tiene su `<imagen>_log.txt` (o `.txt`) con líneas `pieza x y ancho alto`. La 3.0 los editó a mano; son los 45 `.txt` que cambió.
- **`lang_layout_widen` (image.c, con prueba en `test_png`):** ensancha cada pieza que contiene el inicio de un texto nuevo hasta donde llega el texto, nunca más allá de lo borrado.
- **El launcher** mete el índice corregido en el CPK junto a su imagen.
- **Resultado en el juego:** «Mover / Elegir / Reiniciar personaje/cámara / Girar/Zoom» y «Move / Select / Reset Character/Camera / Rotate/Zoom», completas.

**«POINT» → «PTS»:** no es una pieza propia, sino parte de la franja de la cabecera, y el marcador de puntos se dibuja justo a su derecha y tapaba la «S» de «PUNTOS».

**Texturas por idioma:** el motor puede sustituir texturas que no salen de ningún archivo localizable (`psp_render_gl_set_language_dir`, `<huella>.rgba`). No hizo falta: `main.c` lo activaba y ya no (2026-12-28).

**Pendiente (duda del usuario, sin prioridad):** las canciones del contenido extra (DLC de 2nd) muestran la miniatura gris predeterminada. Falta ver si el `.EDAT` trae miniatura y si el port la carga.

## 2026-11-30: ayudas de botones y «POINT» (B3.5, 2.ª vuelta)

- **`menu_base_01`:** las ayudas de botones de los diálogos (○:決定 ×:戻る ○:はい ×:いいえ ○:再試行) pasan a «Aceptar / Volver / Sí / No / Repetir» y «OK / Back / Yes / No / Retry».
  - Estilo «boton»: degradado de `#F2FDFF` a `#909799` con borde `#3D3C48` de 1 px.
- **«POINT» → «PUNTOS»** en las 13 cabeceras (solo en español; en inglés ya lo estaba).
  - Estilo «mini»: letra de 5 px sin suavizado, con un nuevo campo `sharp` en el estilo que hace que GDI rasterice con `NONANTIALIASED_QUALITY`.
- **Si el texto no cabe en lo borrado**, se estrecha en horizontal (`lang_image_fit`), como «Aceptar».
- **Borrar** ya no deja transparente: rellena cada fila con el píxel de justo a la derecha del rectángulo. Así se conserva la franja de fondo de «POINT» y, donde no había nada, sigue quedando transparente.
- **La barra de ayuda del menú principal** («◇:移動 ○:選択 SELECT:キャラ/カメラ位置リセット…») no está como texto (Shift-JIS, UTF-8, UTF-16 ni EUC) en el EBOOT ni en ningún CPK. Tampoco en las hojas `*_base_*` ni en las que tocó la 3.0. Es una imagen sin localizar.
  - **Siguiente paso:** volcar las texturas en ese menú (`psp_render_gl_set_dump_dir`) y buscarla.
- **Pendiente, con el inventario ya hecho:**
  - en `home_base_01/02` y `menu_base_02`: DEFAULT CHARACTER, EASY/NORMAL/HARD/EXTREME, SET, ITEM, CLEAR!!, ACHIEVEMENT, los rangos (PERFECT…), NO IMAGE y «【HELP】…»;
  - ayudas `menu_help_*`, resultados (`result_win_*`, `menu_result`), `mtit_base_*`, `title.png`, `edit_*`/`system_*`.
  - **Decisión pendiente:** el usuario quiere las dificultades en español (FÁCIL/NORMAL/DIFÍCIL/EXTREMO). Para que el juego diga lo mismo en todas partes, hay que cambiarlas también en `lang/es-MX.txt`, donde el glosario las dejaba en inglés.

## 2026-11-30: imágenes con texto, primeras 13 (B3.5)

- **Fuente libre:** `fonts/MPLUSRounded1c-Bold.ttf`, de Google Fonts, descargada con permiso del usuario. Su licencia es la OFL 1.1 (`fonts/OFL.txt`, la de «The Rounded M+ Project Authors», copiada de ProjectDivaRecomp).
  - Su nombre de familia dentro del archivo es **«Rounded Mplus 1c»**, no «M PLUS Rounded 1c». Con el nombre equivocado, GDI ponía otra fuente sin avisar. Ahora el launcher lo comprueba con `GetTextFaceW`.
  - Se probó el ExtraBold, pero el Bold se parece más al trazo del juego.
- **El juego acepta un PNG RGBA de color real** en lugar de uno indexado. Probado con `menu_title_home.png` y un rectángulo rojo. Así el texto se escribe suavizado sin pelearse con paletas de 256 colores.
- **`src/lang/png.c`:**
  - `png_read_rgba`: lee indexados de 1–8 bits, RGB, RGBA y gris, con los filtros de varios bytes por píxel;
  - `png_write_rgba`: escribe RGBA sin comprimir;
  - prueba de ida y vuelta en `test_png`.
- **`src/lang/image.c` (nuevo, C puro):**
  - lee `lang/<código>_imagenes.txt` (`archivo | borrar x,y,ancho,alto | x,línea base | estilo | texto`);
  - tiene los estilos medidos en el juego;
  - borra un rectángulo (lo deja transparente);
  - compone el texto con degradado vertical y borde opcional.
- **Launcher:** rasteriza el texto con GDI y la fuente cargada como privada (`AddFontResourceExW`, suavizado en gris). Mete las imágenes en el mismo `Diva2ExData.cpk` que la fuente. Es un atajo: GDI solo existe en Windows, así que Android necesitará otro rasterizador.
- **Las 13 cabeceras** (`menu_title_*`), en los dos idiomas. Estilo «cabecera»: de `#DBFEFF` a `#9BB2B3`, sin borde, línea base en y = 39.
  - **En el juego:** «Inicio» y «Home» en la cabecera del menú principal.
- **El paquete** incluye `fonts\`.

## 2026-11-30: pruebas del usuario de la traducción (B3.4)

El usuario jugó en los dos idiomas: «se mira bien». Encontró dos fallos:
- **Launcher:** en el selector «Idioma», pasar del último idioma o del primero abría el explorador para instalar otra traducción. **Arreglado:** ahora da la vuelta. Para instalar una traducción de terceros se arrastra a la ventana, como dice el LEEME.
- **«チュートリアル» en japonés:** está en `0x08BFD16C`, justo después de un byte `01` de otro dato.
  - **Por qué faltaba:** el inventario la descartaba y el motor exigía un cero delante.
  - **Arreglo:** `lang.c` acepta frases precedidas por un byte < 0x20, que no se toca (con prueba), y `textinv.py` separa esos bytes.
  - **Resultado:** solo aparecieron 2 frases reales más, Tutorial y otro Extra. Total: 2 595 direcciones.

**Lo que sigue en japonés o en inglés son imágenes (B3.5).** La 3.0 cambió 81 PNG de `Diva2ExData.cpk`:
- **44 se dejan como están:** las tarjetas `pv_start_*` con el título de cada canción (sus rótulos se tradujeron el 2026-12-29).
- **Unas 37 con texto de interfaz:**
  - `menu_title_*` (las cabeceras «リズムゲーム», «ホーム» y «POINT»);
  - `menu_base_01` (la barra de botones ○:決定 ×:戻る ○:はい ×:いいえ ○:再試行);
  - `home_base_*` y `mtit_base_*` (EASY/NORMAL/HARD, ACHIEVEMENT, DEFAULT CHARACTER…);
  - las ayudas `menu_help_*`, resultados y `title.png`.
- **Copias** de las de la 3.0 y las japonesas, para comparar, en `build/lang_src/img/` (fuera de git).

## 2026-11-30: primera traducción completa al español de México y al inglés (B3.4)

**Qué se tradujo:** el texto de interfaz del EBOOT, en dos zonas: `0x08BED000–0x08C08000` y `0x08C38800–0x08C44000` (movimientos, escenarios y accesorios del modo Edición).
- **Fuera de la tabla:**
  - las letras de canciones (`0x08C54000–0x08C67000`);
  - las cadenas con kana de medio ancho, que son datos;
  - las frases cortas o sin texto.
- **Resultado:** 2 421 frases distintas en 2 668 direcciones, repartidas en 9 lotes de 300 en `build/lang_src/lotes/` (fuera de git; `indice.tsv` guarda id → direcciones).

**Cómo se hizo:**
- **Traducción:** 9 subagentes de Claude en paralelo, uno por lote. Cada uno hizo español e inglés a la vez con `docs/glosario.md` (nuevo).
- **`scripts/lotecheck.py` (nuevo):** comprueba cada traducción. Mira que use solo letras de la fuente (ASCII, `letras.txt` y los símbolos Shift-JIS de `lang.c`), que quepa en su hueco y que conserve los `%d`/`%s` y los `\n`. Los 9 lotes dan «bien».
- **Lo que se queda en japonés (62):** títulos de canciones, créditos de ilustradores y cadenas con basura. La 1138 (`,@『エディットモード』…`) empieza con bytes de otros datos: escribir encima los dañaría, así que se excluyó a mano.
- **`scripts/langmerge.py` (nuevo):** genera `lang/es-MX.txt` y `lang/en.txt`, con **2 593 direcciones cada uno**. `--lang-build` las aplica todas sin ningún aviso.

**En el juego:**
- El menú principal y su descripción salen traducidos: «Juego rítmico / Disfruta canciones en el Juego rítmico.» y «Rhythm Game / Play songs in the Rhythm Game.».
- Siguen en japonés el título de cada pantalla (imágenes, B3.5) y la barra de ayuda inferior («移動 / 選択 / キャラ/カメラ位置リセット»). Esa barra no está en las zonas traducidas: buscar si es imagen u otro archivo.

**Para revisar en pantalla** (señalado por los traductores):
- frases partidas en varias cadenas: descripciones de títulos y pasos de traspaso;
- abreviaturas forzadas por huecos de 7–11 bytes: direcciones de cámara, expresiones y objetos;
- la cadena de Memory Stick con un tabulador y un «1» (¿el ™?);
- y términos dudosos: ネギ «Puerro» (en México «poro»), nombres de trajes en inglés y juegos de palabras de los títulos.

## 2026-11-30: acentos en la fuente y CPK sustitutos (B3.2 y B3.3)

**La fuente** (`Diva2ExData.cpk`):
- **`font.txt`** lista los caracteres en el orden de las texturas, una línea por fila.
- **`font01.png`** (8×16 por carácter de medio ancho) y **`font12dot_01.png`** (6×12; la del menú) son PNG indexados de 4 bits, con 16 colores todos blancos o negros y su transparencia: letra blanca con borde oscuro suavizado.
- Fila 0: `!` a `` ` ``; fila 1: `a` a `~` y ｡｢｣､･; fila 2: los kana de medio ancho `A6–DF`. Ahí dibujó la 3.0 sus letras.
- **`lang/letras.txt` empieza en `A6`:** `A1–A5` son signos de puntuación en otra fila. Se quitaron « », que no tienen buena composición.

**`src/lang/font.c` (nuevo, prueba `test_font`)** compone cada letra con piezas de la propia fuente, así conserva su estilo:
- vocal + acento; la «i» pierde antes su punto;
- n + tilde (la de `~`); u + diéresis (dos `.`);
- `?` y `!` girados.
- **Mayúsculas:** se quitan filas repetidas del tramo recto para hacer sitio al acento.
- **Marcas dibujadas:** `` ` `` y `~` son rayas en estas fuentes, así que el acento (y en `font12dot`, también la tilde y la diéresis) se dibuja con los índices de cuerpo y borde de la paleta.
- Trabaja con índices de la paleta, sin colores nuevos.

**Cómo llega al juego:** la 3.0 sustituyó cada archivo por otro del mismo tamaño, rellenado al final. Es frágil: zlib al nivel 6 ya no cabe en `font12dot`. **Probado con `scripts/cpkpatch.py`:**
- El juego encuentra los archivos por la tabla **TOC**. Basta con añadir el sustituto al final del CPK (alineado a 2 048) y corregir su fila (`FileOffset`, `FileSize`, `ExtractSize`); el ITOC no se toca.
- Acepta PNG **sin comprimir** (bloques *stored* de zlib), así que no hace falta un compresor.

**En C, sin dependencias** (`src/lang/`, pruebas `test_png` y `test_font`):
- **`cpk.c`:** lee la cabecera y el TOC (con el XOR de CRI si está cifrado), busca por nombre, añade y reescribe el TOC.
- **`png.c`:** *inflate* propio, filtros PNG y escritor sin comprimir que conserva los fragmentos del original. Saca los dos PNG igual que `cpk.py` y los decodifica igual que PIL.
- **`--lang-build`** copia `Diva2ExData.cpk` al disco del idioma (borra el enlace duro, nunca el original) y añade las dos fuentes. Tarda 0,4 s y el CPK japonés conserva su SHA1. El CPK copiado ocupa 514 MB por idioma.
- **Probado en el juego** con un idioma de prueba: «áéíóú ÁÉÍÓÚ», «ñÑüÜ ¿Sí? ¡Ñandú!», «Pingüino» y «Árbol» en el menú principal.

## 2026-11-30: motor de textos de la traducción propia (B3.1)

- **`src/lang/lang.c` (nuevo, C puro, prueba `test_lang` en ctest):**
  - Lee `lang/<código>.txt` (`08BFD308 = Juego rítmico`, más `nombre = …`) y `lang/letras.txt`.
  - Pasa cada frase a los bytes del juego: ASCII tal cual, las letras de `letras.txt` por su byte de kana de medio ancho, y los símbolos (○ × △ □ ★ ♪ 「」…) en Shift-JIS, con una tabla generada con el codec cp932 de Python.
  - Escribe cada frase en su hueco y borra lo que sobre de la original. Informa y salta las líneas mal escritas, las direcciones que no empiezan una frase, las repetidas, las letras sin byte y las frases que no caben.
- **El hueco:** los bytes de la frase más los ceros que la siguen. La 3.0 usó ese relleno en 1 422 frases (más largas que el original, incluso pasada la alineación a 4) y el juego funciona con su EBOOT. Por eso aquí también se admite.
- **`lang/letras.txt`:** 18 letras desde `A1` (á é í ó ú Á É Í Ó Ú ñ Ñ ü Ü ¿ ¡ « »).
- **Launcher:** `--lang-build <código>` arma `game\lang\<código>\` (EBOOT con las frases, disco con enlaces duros y `lang.ini`), igual que una traducción instalada; el selector «Idioma» ya lo muestra. `package.ps1` incluye `lang\`.
- **Probado en el juego** con las 9 opciones del menú principal (`lang/es-MX.txt`): salen «Juego rítmico», «Elegir personaje», «Cuarto DIVA», «Tienda»… La «í» se ve como el kana ｨ, porque la fuente aún no tiene la letra en esa casilla (B3.2).

## 2026-11-30: inventario para la traducción propia (B3.0)

- **`scripts/textinv.py` (nuevo):** busca cadenas Shift-JIS en la imagen del EBOOT desde `0x08BE8DD0`, mide el hueco de cada una y marca las que cambió una traducción. La tabla completa va a `build/lang_src/` (es texto del juego, fuera de git).
  - **Resultado:** 5 568 cadenas candidatas. Quitando ruido (kana de medio ancho sueltos, datos), quedan 3 924 textos: unas **2 700 frases distintas de interfaz** (~32 000 caracteres) y ~980 líneas de 50 bytes que son **letras de canciones**.
  - La traducción 3.0 cambió 3 817 cadenas, y solo 127 llenan su hueco: el español cabe casi siempre en el sitio del japonés.
- **CPK que tocó la 3.0** (comparando archivo por archivo): en `Diva2ExData.cpk`, 135 de 2 952 archivos: 89 PNG (8 de la fuente: `font01–04` y `font12dot_01–04`; el resto, títulos, ayudas y resultados), 45 `.txt` de coordenadas y 1 IGB. En `Diva2ExStarting.cpk`, `wng_01.png`.
- **Acentos en la 3.0:** «Juego r\xA9tmico», es decir, cada letra acentuada ocupa un byte de kana de medio ancho (`A0–DF`) redibujado en la fuente. Es el mismo truco que `letters.txt` de ProjectDivaRecomp.
- **Plan B3 por fases** en `docs/plan.md`.

## 2026-11-30: Release v0.1 publicado

- **Release `v0.1`** en GitHub, sobre el commit `238fd63`. Lleva `DivaExtendRecomp-0.1.zip` (0,9 MB, SHA256 `6EC97AEB…2FD008`) y notas en inglés y español.
- **Insignia de descarga** en los dos README. Fue estática mientras el repositorio era privado (shields.io no ve los privados). Desde el 2026-12-02 el repositorio es **público** y la insignia es la dinámica (`/github/v/release/...`): sigue sola al último Release.

## 2026-11-30: contador de FPS sin cuadro negro (parche 0021)

A petición del usuario, el contador muestra solo los números.
- **Sin cuadro negro:** cada número lleva una sombra oscura fina (medio trazo), para leerse también sobre la pantalla de título, que es blanca. Comprobado con capturas de la ventana.
- **Color medido contra el ritmo que toca:** antes daba por hecho 60, así que el 30 normal del juego salía en rojo. Ahora `psp_render_gl_set_overlay` recibe 30 o 60 (el host le pasa el de la opción «60 FPS»): verde desde el 95 %, amarillo desde el 75 % y rojo por debajo. Un 1 se sigue leyendo como 60.

## 2026-11-30: paquete 0.1 sin rutas personales

Al revisar el zip para el primer Release, los objetos del host y `libpsprecomp.a` llevaban dentro las rutas de quien arma el paquete, con su usuario de Windows: las de la información de depuración y la línea de órdenes del compilador.
- **`CMakeLists.txt`:** compila todo con `-g0` y `-ffile-prefix-map=<proyecto>=.`. `DIVAEX_PROFILE` sigue añadiendo `-g`.
- **Lo que queda:** Zig guarda en cada objeto la ruta de su carpeta temporal (`AppData/Local/zig/tmp/...`), aunque se cambie la caché, y su `objcopy` no admite COFF. `package.ps1` tapa el usuario con «x» del mismo largo (COFF no lleva suma de control y en el `.a` no se mueve nada). Además, rechaza el paquete si aún aparece el usuario.
- **Probado en una carpeta limpia:** `--prepare` en 193 s con las dos descargas; el juego enlaza con esos objetos y va a 30 FPS. El zip mide 0,9 MB.

## 2026-11-28: compilar desde un clon nuevo (README completo)

Para que el README pueda decir «clona y compila», se probó en una carpeta limpia y aparecieron tres tropiezos, ya resueltos:
- **`scripts/setup.ps1` (nuevo):** clona Rhalekey/psprecomp en `4dd4242`, aplica `patches/` con `git am` (con identidad propia, así no hace falta tener git configurado) y llama a `build.ps1`.
- **`build.ps1`:** sin C generado compila el launcher y allegrexrecomp; con él, el juego. No recompila el launcher después, porque es quien lo llama y su `.exe` está en uso.
- **`regen.ps1`:** usa el allegrexrecomp que compila CMake (`build\game\psprecomp\...`), crea `build\generated` (allegrexrecomp no la crea) y devuelve su código de salida. Antes un fallo pasaba inadvertido y el launcher decía «Listo».
- **Launcher en modo desarrollo:** sin `build\prxdec\prxdec.exe`, descifra con pspdecrypt descargado y verificado, como el paquete.

**Resultado:** `setup.ps1` tardó 18 s (con el toolchain ya instalado) y `--prepare` 141 s. El juego compilado arranca y va a 30 FPS hasta el menú. El README tiene ahora «How to play / Cómo jugar» y «Building from source / Compilar desde el código».

## 2026-11-28: paquete para otros PC e ícono

**Paquete** (`scripts/package.ps1` → `build\package\DivaExtendRecomp-0.1.zip`, 1,1 MB; 2,5 MB descomprimido):
- **Contenido:** el launcher (`DivaExtendRecomp.exe`), `bin\allegrexrecomp.exe`, `bin\xdelta3.exe`, las cabeceras y `libpsprecomp.a` del runtime (`sdk\include`, `sdk\lib`), los objetos del host y el ícono (`sdk\host`), `sdk\hooks.txt`, y LEEME, AVISOS y licencias (`scripts\paquete`, `docs\licencias`).
- **Nada del juego:** el script se niega a empaquetar ISO, CPK, EDAT, ELF, PMF, xdelta, C generado o EBOOT. Y se comprobó que ni el launcher, ni el runtime, ni allegrexrecomp llevan la clave KIRK1.
- **Lo que no se distribuye se descarga al preparar el juego** (decidido con el usuario), desde su sitio oficial y comprobando su SHA256:
  - **pspdecrypt 1.0** (GPL-3, lleva las claves de PSP), del GitHub de John-K. Descifra igual que nuestro `prxdec`: mismo SHA1.
  - **Zig 0.17.1** (100 MB), de ziglang.org.

**El launcher en modo paquete** (lo reconoce porque existe `sdk\lib\libpsprecomp.a`). «Preparar juego» cambia tres pasos:
- **Descifrar** con pspdecrypt.
- **Generar el C** con allegrexrecomp y los hooks de `hooks.txt`. Ahora `scripts\regen.ps1` también los lee de `src\host\hooks.txt`: una sola lista.
- **Compilar** con Zig, un proceso por núcleo, saltando los `.o` al día, y **enlazar** con un archivo de respuesta (rutas con `/`, porque clang trata `\` como escape).
- El modo de desarrollo sigue con CMake.
- `DivaExtendRecomp --prepare <iso>` hace lo mismo sin ventana.

**Probado en una carpeta limpia:** «Preparar juego» completo en 3 min 10 s, con las dos descargas y los 373 archivos. Volver a prepararlo tarda 12 s. El juego compilado así va a 29,8 FPS hasta la lista de canciones, sin errores.
- La instalación ocupa unos 400 MB de Zig (`tools`) y unos 620 MB de C generado y objetos (`build`), además del juego extraído.

**Ícono** (pedido por el usuario): `scripts/icono.py` genera `assets/icono.ico` y `.png`.
- **Diseño original,** sin arte del juego ni de la personaje: cuadrado redondeado en degradado turquesa (#39C5BB), nota musical blanca con la bandera rosa (#E4007F) y destellos.
- **Lleva el ícono:** el launcher y el juego, como recurso de Windows (`src/recursos/icono.rc`, que compila `zig rc` desde CMake). En la ventana del juego lo pone el runtime (parche `0020`: `LoadIcon` del recurso 1). En el paquete va en `sdk\host\icono.res`.

## 2026-11-28: 60 FPS en la gráfica integrada y en el DIVA Room (C1 terminado)

| Prueba | 30 FPS | 60 FPS |
|---|---|---|
| Canción estándar, Intel Iris Xe (`diva_extend_igpu`, escala 2) | 29,8 FPS, CPU 19,5 % | **59,9 FPS**, CPU 26,6 % (GE 6,2 % → 9,8 %) |
| DIVA Room (menú, entrada y cuarto de Miku), RTX 3050, escala 2 | — | 59,2–60,2 FPS todo el tiempo |

La RAM no cambia (unos 218 MB). En la iGPU de este portátil, 60 FPS caben de sobra a escala 2. En equipos más modestos o en Android sigue siendo opcional (desactivado por defecto).

## 2026-11-28: la instrucción de la traducción 3.0 (B0)

- **Extra en español** (con el DLC importado del usuario) funciona: la lista, el panel «FÁCIL / NORMAL / DIFÍCIL», jugar *relations* y los resultados en español. La pantalla previa a una canción del DLC sale en japonés (ハイスコア, MAX コンボ…), igual con o sin la instrucción; seguramente esas imágenes vienen del propio `.EDAT`.
- **La instrucción** (`0x0891273C`: `slti a0,a0,37` → `ori t1,zero,37`) está en el caso 9 del `switch` de `FUN_08911780`.
  - Es una máquina de estados de más de 35 casos (con cámaras: `camera_%02dShape`), que parece el intérprete del guion de cada canción.
  - Solo corre durante la canción, y las pruebas automáticas pierden antes de llegar.
  - **Hipótesis:** limita algo a 37 (quizá líneas de letra) y la traducción lo quita.
- **Aplicada con un hook** (`SONG37_HOOK` en `0x08912740`): si el EBOOT cargado trae la instrucción de la traducción, el hook reproduce su efecto (`a0 = read32(v0 + 16)`, `t1 = 37`). Con el EBOOT japonés no hace nada.
  - La primera vez que actúa deja `[idioma] instrucción de la traducción … activa` en el registro.
  - Sin confirmar en una partida real.

## 2026-11-28: idiomas en el launcher (B1 y B2 del plan)

**Selector «Idioma»** (primera fila de Opciones): «Japonés (original)», las traducciones instaladas y, al final, «Instalar traducción…». También se instala arrastrando un `.xdelta` o una `.iso` traducida a la ventana.

**Cómo funciona** (`lang_thread` en `src/launcher/launcher.c`):
1. **Aplicar el parche:** un `.xdelta` se aplica a la ISO japonesa del usuario con `tools/xdelta3` y `-n`. La ruta de la ISO se recuerda en `game\data\launcher\iso.txt`. Una `.iso` ya traducida se usa tal cual.
2. **Verificar** (`xdelta_verify`): se leen las ventanas del parche (VCDIFF) y se compara la suma adler32 de cada una con lo que salió.
3. **Quedarse solo con lo que cambia:** cada archivo de la ISO resultante que difiere de `game\jp` se copia a `game\lang\<id>\disc\`, salvo `SYSDIR\UPDATE` (la actualización de firmware, que el port no usa).
   - Si un archivo cae en una ventana que no cuadra, se descarta y se deja el original.
   - Si el descartado es el EBOOT, la instalación se cancela con una explicación, y no queda nada a medias.
4. **El EBOOT:** se reubica con `relocate_prx` a `eboot.reloc.elf`.
5. **El resto del disco:** son enlaces duros a `game\jp`, que no ocupan espacio.
6. **Jugar con un idioma:** `play()` lanza el juego con `eboot.reloc.elf` y `disc\` del idioma. El juego no necesita saber nada; la opción es `idioma` en `settings.ini`.

**Probado:**
- **ISO española 3.0 completa:** se instala en 20 s con 7 archivos. El juego arranca entero en español y sin errores: créditos de la traducción, menús y lista de canciones.
- **Parche 3.01** con la ISO de PSN del usuario: 7 de 215 ventanas no cuadran.
  - Todas están en la zona del sistema: `UMD_DATA`, `OPNSSMP`, **`EBOOT.BIN`**, `UPDATE`, iconos y `BOOT.BIN`. Los CPK y vídeos cuadran.
  - El EBOOT 3.01 que sale así tiene 4 bytes en 0 que deberían ser 1. Uno está en la tabla de *inflate* de zlib (`0x08D38724`): el juego no puede descomprimir y llama a `exit()` al arrancar. Encontrado con un hook temporal en `exit()` (`0x089C5EC8`) y devolviendo esos bytes uno a uno.
  - El instalador ahora lo detecta y se niega.
  - La ISO base del parche («BAHAMUT», MD5 `4560397f…`) no es la de PSN con el EBOOT descifrado en `BOOT.BIN` ni en `EBOOT.BIN` (probado). La diferencia está en la zona del sistema y no se reconstruyó.
- **Otros cambios:**
  - El launcher recuerda la ISO elegida y muestra su nombre en dos líneas.
  - `diva_launcher --lang-install <parche o iso>` instala sin ventana, para pruebas.

## 2026-11-28: aviso de guardado e importación automática (descartada por ahora)

- **Aviso «Partida guardada».**
  - El usuario pulsó セーブ (Guardar) y creyó que no hacía nada: la música se corta y vuelve, porque la PSP muestra ahí sus propias pantallas y el port no las dibuja.
  - Ahora el host registra `psp_savedata_set_event_handler` y muestra «Partida guardada», «Partida borrada» o «No se pudo guardar / leer la partida» con `psp_render_gl_show_message`.
  - Comprobado con una captura real de la ventana: la captura de prueba del renderizador se toma antes de dibujar los mensajes, así que no los muestra.
- **¿Importar el DLC sin pasar por el menú del juego?** Comparando la partida del usuario antes (`6656bbbc`) y después de importar (`70afea8f`), en `SECURE.BIN` hay 119 tramos que cambian:
  - Canciones desde `0x000E4`: nombre en Shift-JIS y una ficha de floats; `0x43700000` = 240,0, el BPM de 初音ミクの消失.
  - Módulos desde `0x008B4`: una lista numerada con sus nombres.
  - Cuarto desde `0x02080`.
  - 4 bytes en `0x00080`: quizá una suma de verificación o un contador.
- **Conclusión:** la importación copia los datos del DLC a la partida.
  - Escribirlos desde el launcher es reimplementar la importación de cada categoría, con riesgo de estropear la partida.
  - Llamar a la rutina del juego (`0x0896291C`) sin su pantalla es la vía buena, pero es un proyecto aparte.
  - Por ahora se importa en el juego una vez después de cada cambio, y el launcher lo recuerda.

## 2026-11-28: pestaña de DLC en el launcher (A1 y A2 del plan)

**Botón «DLC»** (arriba, junto a «Registro») abre un panel con pestañas (Canciones, Módulos, Cuarto, Otros). Muestra cada paquete con sus elementos: nombre en japonés, interruptor y número (`C/040`).
- **Añadir:** «Añadir .zip…», «Añadir carpeta…» o arrastrar sobre la ventana. Si la carpeta trae zips dentro (así viene el paquete de la comunidad), también se abren.
- **Quitar:** «Quitar paquete» manda el paquete a la papelera.
- **Al pie,** el recordatorio de importar en el juego (Opciones → 追加データインポート).

**Cómo funciona:**
- **`src/dlc/dlc.c`** (sin Windows, con la prueba `test_dlc`):
  - Lee la cabecera y la tabla `TOC` del CPK (port mínimo de `scripts/cpk.py`) y saca categoría, número, nombre y la posición del número.
  - La tabla puede estar al final del archivo, como en el `011.EDAT` de 13 MB: por eso lee con una función de lectura, no del principio del archivo.
  - Las 124 `.EDAT` de `dlc/` se leen bien, incluidas B/003 y B/005, que tienen además una tabla `ITOC`.
- **`src/launcher/dlc_lib.c`** (biblioteca, sin dibujo):
  - Los paquetes viven en `game\data\dlc\<paquete>\`. Activar crea un enlace duro en `ms\PSP\GAME\ULJM05681\<cat>\<NNN>.EDAT` y desactivar lo borra (solo si es nuestro: se compara el índice del archivo).
  - El número solo tiene que ser único entre lo activo. Si al activar está ocupado o fuera del cupo, se reescribe al primero libre; una canción (B) y su audio (D) se mueven juntos.
  - Lo que ya había en la carpeta activa se adopta como «Instalado antes»: se mueve, no se copia.
  - Los repetidos (misma carpeta, nombre y tamaño) se omiten. Los zips se abren con el `tar.exe` de Windows. Solo se toman `.EDAT` que sean CPK válidos, de hasta 64 MB.
- **Probado** sobre una copia (`build/bench/dlcroot`, con `diva_launcher --dlc-list/--dlc-add/--dlc-set <raíz>`):
  - Se adoptan los 115 archivos de antes: 71 activos y 44 de C/051–094 desactivados, porque extend no los lee.
  - *Cyber Nation* (C/019, ocupado) se activa en C/000.
  - Un módulo de C/051 se activa movido a C/023, con su `00_attest` reescrito, y se desactiva sin tocar la biblioteca.
  - Volver a añadir el DLC oficial omite los 115 repetidos.
  - La carpeta entera de la comunidad: 280 archivos nuevos en 48 s y 54 activados. Las canciones quedan en B/010 en adelante; el resto no cabe en los cupos.
- **Probado después** (2026-12-29): los siete tipos renumerados (canción con su audio, módulo, tema y los tres objetos de cuarto) se importan en el juego.

## 2026-11-28: investigación A0/B0 del plan y 60 FPS

**A0. DLC** (ver `docs/plan.md`):
- **Números por carpeta.**
  - La función `0x0896272C(obj, categoría 0–11, número, búfer, tamaño)` arma `ms0:/PSP/GAME/ULJM05681/<letra>/<NNN>.EDAT`. Las letras salen de la tabla `0x08C66BE8` (A–L).
  - El número de archivos por categoría está en `0x08C03F46`:

    | A | B | C | D | E–H | I | J–L |
    |---|---|---|---|---|---|---|
    | 1 | 25 | 51 | 25 | 26 | 91 | 31 |

  - **El C/051–094 del DLC de 2nd nunca lo lee extend.** La importación de cada categoría es `0x0896291C`.
- **Archivo borrado tras importar:** la canción sigue en la lista de Extra, porque la lista sale de la partida. Al jugarla, el juego dice «追加データをロードできませんでした。楽曲選択に戻ります» y vuelve sin colgarse. Desactivar quitando el archivo es seguro.
- **Renumerar funciona.**
  - *Miku Cyber Nation* (comunidad, C/019), con su `00_attest` cambiado a C/040 y puesto en C/040, se importa y aparece al final de la lista, junto a la コンビニスタイル oficial de C/019.
  - Una copia de un módulo ya importado (アペンド en C/040) no sale dos veces: el juego descarta duplicados.
  - Sin probar: verlo en la selección de personaje.

**B0. Instrucciones de la traducción española:**
- **3.0, `0x0891273C`:** `a0 = (obj->16 < 37)` pasa a quedarse con `obj->16`. `obj` sale de `0x0899BA08()` y ese número indexa la tabla de canciones (`0x088F3B68`): parece que la traducción quita un límite de 37 canciones para las Extra.
  - Para reproducirla, un hook en `0x08912740` que haga `a0 = read32(v0 + 16)`. Se hará con el formato de paquete de idioma (B1).
- **3.01, las cuatro `addiu a1,…`:** mueven un puntero de texto de `0x08BF7430` («モジュールＡ», en español «Módulo A») a `0x08BF7233`. Están en el hueco de retardo de un `jal`; falta ver cómo emitir ahí un hook.
- **Los hooks pueden cambiar registros:** `allegrexrecomp` emite el hook justo antes de la instrucción, y los registros del C generado son `psp_cpu.r[]`.

**C0/C1. 60 FPS, implementado:** `DIVAEX_60FPS=1` activa un hook en `0x08ADC920` (`FPS60_HOOK`) que pone `a0 = 1`. Es lo mismo que el parche «60fps» de la comunidad (`0x08ADC91C`, `lw a0, 0x1F8(s0)` → `ori a0, zero, 1`).
- **Medido en la canción estándar** (ねこみみスイッチ): 58–60 FPS. La CPU total pasa del 16,6 % al 23,1 % de un núcleo.
- **Velocidad correcta:** con las mismas pulsaciones, del escenario a «NOT CLEAR» pasan 18 s a 30 y a 60 FPS. El juego cuenta tiempo real, no fotogramas.
- **Opción del launcher (C2):** interruptor «60 FPS» (`60fps = 1` en `settings.ini`), junto a uno nuevo de «VSync». El panel de opciones sube 40 px para la fila nueva. Comprobado: el juego lee la opción y los menús van a 60 FPS. Al usuario le gustó cómo se ve.
- **Falta:** el DIVA Room y la iGPU.

## 2026-11-28: la traducción española de la comunidad funciona en el port

**Lo que trajo el usuario:** dos parches `xdelta` de la versión 3.01 (normal y «60fps») de la traducción de Wyrdgirn / R1K4RD (Diva Fan Project, con Dark Kudoh). Están en `parcheEspañol/`, fuera de git (`.gitignore`: `/parche*/`, `*.xdelta`, `*.ppf`).
- **Cabecera** (`scripts/xdeltainfo.py`, nuevo): los dos transforman `Hatsune_Miku_Project_Diva_Extend_JPN_PSP-BAHAMUT.iso` en `Project_Diva_Extend_ESP_3.01.iso`, de 1 799 192 576 bytes las dos.
- **La ISO del usuario no es esa base.** Su MD5 es `2CF704D96A1B8D7FF7580C795ACF9E20`, y el blog pide `4560397fde6f5c6d468278b1eefe4457`. Miden lo mismo, así que la diferencia estará en el EBOOT o el BOOT.BIN (la del usuario es una conversión de PSN). Aplicarlos necesita xdelta3, una herramienta de terceros por aprobar, y puede fallar.

**Prueba con la ISO española 3.0, que ya estaba aquí:**
- **Disco de prueba** en `build/es_disc`: los archivos japoneses como enlaces duros, más los dos CPK que cambia la traducción (`Diva2ExData.cpk` y `Diva2ExStarting.cpk`), sacados con `scripts/isoget.py` (nuevo).
- **Con el EBOOT japonés:** salen en español el título, las cabeceras, las ayudas de botones y la pantalla previa a la canción. Las opciones de menú, los nombres de canciones y los diálogos siguen en japonés: esos textos están en el EBOOT.
- **EBOOT español frente al japonés** (`scripts/ebootdiff.py`, nuevo):
  - Misma estructura y el mismo código, salvo **una instrucción**: `0x0891273C`, `slti a0,a0,0x25` → `ori t1,zero,0x25`.
  - Todo lo demás son **119 KB de textos** reescritos en el mismo sitio, desde `0x08BE8DD0`. Ningún puntero cambia.
- **Con la imagen del EBOOT español** (`build/es_eboot/es.reloc.elf`, hecha con `prxreloc.py`) y **nuestro código recompilado sin regenerar**, todo sale en español: «Juego rítmico», «Elegir personaje», «Cuartos DIVA», «Tienda», «Juego libre», «Extras», «Cat Ears Switch», «¿Jugar canción? ○ Sí × No» y los resultados.
  - Sin errores ni llamadas sin implementar. Las letras durante la canción no se llegaron a ver.
- **Conclusión técnica:** en este port, un idioma es «otra imagen de EBOOT (solo textos) + CPK sustitutos», sin recompilar. Es la misma capa que necesitan nuestra traducción es-MX/en y los mods.
- **Pendiente:**
  - Qué hace la instrucción cambiada (Ghidra en `0x0891273C`; hoy corre la japonesa).
  - Las letras en canción.
  - Cómo cargar el idioma desde el launcher.
  - Los términos de uso: el blog no los da; hay que pedir permiso a los autores antes de cualquier uso fuera del equipo del usuario.

## 2026-11-28: el DLC de DIVA 2nd se importa

- **Archivos:** el usuario consiguió dos paquetes, en `dlc/` (fuera de git: `.gitignore` cubre `/dlc/` y `*.EDAT`).
  - **`dlc/ULJM05681-2/ULJM05681/{B..H}/NNN.EDAT`:** el DLC de *DIVA 2nd* con la estructura que busca el juego. Según su readme:
    - Canciones: GO MY WAY!!, relations y otras.
    - Módulos: uniformes de tiendas y Kasane Teto.
    - Cuarto e ítems: Idolm@ster.
  - **`dlc/HMPD2ndExtend-Custom-dlc/`:** DLC hecho por fans, en zips, con un PDF de instrucciones. Sin probar.
- **Los `.EDAT` no van cifrados:** empiezan con `CPK `, no con la cabecera `NPD`. Lo dice `scripts/edatinfo.py` (nuevo: solo lee las cabeceras).
- **Importación** (オプション → 追加データインポート → リズムゲーム・PV), con una copia en `build/bench/tour_dlc`:
  - El juego abre cada `B/NNN.EDAT` (flags `0x40004001`) y llama a `sceNpDrmEdataSetupKey`.
  - Termina con «追加データのインポートが完了しました» y lista 初音ミクの消失, StargazeR, GO MY WAY!!, relations, 金の聖夜霜雪に朽ちて, 右肩の蝶 -39's Giving Day Edition-, あなたの歌姫 y otras.
- **Parche `0019`:** `sceNpDrmEdataSetupKey` queda registrada y devuelve 0. Antes salía como «sin implementar», aunque el resultado era el mismo.
  - `shortcut:` un `.EDAT` cifrado de verdad se leería sin descifrar. Hará falta descifrado PGD/EDATA si aparece uno.
- **Instalado** en `game/data/ms/PSP/GAME/ULJM05681` (115 archivos, 289 MB), la tarjeta de memoria del usuario.
- **Sin verificar:** jugar una canción importada en Extra. La secuencia automática se atascó en Opciones; lo prueba el usuario.

## 2026-11-28: tutorial, Extra e importación de datos

- **Tutorial (チュートリアル):** funciona completo con la partida del usuario: la canción levan Polkka, la pantalla de título y la pizarra con △○×□, las flechas y las notas dobles.
- **Extra (エクストラ):** muestra «インポートデータをロードできませんでした» (no hay datos importados), lo correcto sin importación. No intenta leer nada.
- **Importar datos adicionales** (オプション → 追加データインポート):
  - Las categorías son ritmo/PV, módulos, temas e ítems del cuarto. Al confirmar, el juego busca el contenido descargable de *DIVA 2nd* con `getstat` en `ms0:/PSP/GAME/ULJM05681/B/000.EDAT` … `024.EDAT`.
  - Sin esos archivos dice «追加データが読み込めませんでした», el comportamiento normal.
  - **Hueco conocido:** con esos archivos, los `.EDAT` van cifrados y el juego usaría `sceNpDrmEdataSetupKey` y `sceIoIoctl` (descifrado al leer), que aún no existen en el runtime. Solo importa si alguien tiene ese contenido de DIVA 2nd.
- **Heurísticas del renderizador GL heredadas de DIVA 1** (velo de pausa, resultados, combo, pie de pantalla, notas de mods): inactivas aquí.
  - Dependen de `g_wide`, `g_dim_percent` o de carpetas de mods (`g_note_dir`, `pieces.txt`), y este host no activa ninguna.
  - La única que corre siempre es `screen_copy_drawn`, que sustituye una «copia de pantalla» de 512×512 en RAM que el GL nunca rellenó por el fotograma real. Es genérica y sirve igual en extend.
- `PSPRECOMP_TRACE_IO=1` registra cada operación de archivos del juego (`io: getstat/open …`): así se encontró la ruta de importación.

## 2026-11-28: resto de la auditoría

- **Herramientas de investigaciones cerradas, fuera.**
  - Se quitaron `DIVAEX_ADX` (volcado ADX), la lista `TRACE_HOOKS`, los contadores de consultas de entrada y los del servidor de streams. Las secciones antiguas de este documento que los citan son historial.
  - `scripts/regen.ps1` deja solo 4 hooks: juicio de notas (audio), mando (`DIVAEX_PADLOG`) y los dos informes de error de CRI.
  - **Para investigar una función:** añadirla a `regen.ps1` y ejecutar con `DIVAEX_HOOKS=1`. `trace_hook` imprime sus primeras 40 llamadas con los argumentos, sin lista que mantener; siguen `DIVAEX_HOOKS_FROM` y `DIVAEX_HOOK_STACK`.
  - También se quitaron `audio_out_waits` (sin uso) y `scripts/peekpages.py` (lo cubre `scripts/peekfields.py`).
- **Opciones en un solo sitio.** El launcher usa `src/host/settings.c`, el mismo lector que el juego, y su nuevo `settings_save`. Antes cada uno tenía su copia, y una opción olvidada en el launcher se borraba al pulsar Jugar (pasó con `vsync`). El archivo que crea el juego tiene el mismo formato que antes.
- **Pruebas nuevas:**
  - Parche `0018`: `test_raster` comprueba que cambiar una sola palabra de una textura de 512×512, en cualquier posición, cambia el hash. Es el fallo del panel.
  - `scripts/check_reloc.ps1`: la reubicación en C del launcher (`--reloc`) debe dar los mismos bytes que `scripts/prxreloc.py`. Coinciden, y también con el ELF que usa el juego.
- **Documentación:** README al día (el juego ya se juega en Windows) y `docs/launcher.md` sin caracteres de control.
- **Verificado:** las 21 pruebas del runtime pasan. En la prueba estándar con un tirón de 400 ms, el juego va a 29,8 FPS, el audio recorta y no hay errores. El launcher lee las opciones del usuario sin tocarlas.

## 2026-11-28: el audio vuelve a sincronizarse tras un tirón

**Fallo (lo encontró la auditoría):** el mezclador (`src/host/audio_out.c`, copiado de ProjectDivaRecomp) recorta de golpe el retraso que acumula la cola tras un tirón, pero solo mientras sabe que suena una canción (`audio_out_song_frame`). En este port nadie lo llamaba: el aviso venía de un hook de ProjectDivaRecomp que no se copió.
- Tras un tirón solo quedaba la corrección lenta, de 1 frame cada 512 (0,2 %): unos 140 s para quitar 300 ms de retraso.
- En un juego de ritmo, eso es oír las notas tarde casi toda la canción.

**Arreglo:** hook en `0x089BC2DC`, el juicio de notas (`SONG_FRAME_HOOK` en `main.c`, y en `scripts/regen.ps1`), que llama a `audio_out_song_frame()`.
- En el perfil de funciones se llama 213 veces en 10 s de canción, y en la lista ninguna.
- `SONG_GONE_MS` da 500 ms de margen entre llamadas.

**Verificado** con `scripts/tiron.ps1` (nuevo: congela el proceso del juego N ms con `NtSuspendProcess`, como un parón de Windows), en la prueba estándar:
- Al empezar la canción, el primer recorte baja la cola de 47–59 ms a unos 25 ms.
- Un tirón de 400 ms a los 165 s sube la cola a 80 ms, y un segundo después vuelve a 28 ms.
- Antes, el contador de recortes siempre estaba en 0.

La línea `[audio]` del modo de prueba ahora muestra la cola y los recortes.

## 2026-11-27: recorrido por todos los modos del menú

**Resultado: ningún fallo del port.** Con una copia de la partida del usuario (en `build/bench/tour_*`; el original de `game/data/ms` no se toca), cada modo se recorrió con capturas cada 2 s. En ninguno hubo cuelgues ni llamadas al sistema sin implementar.

| Modo | Qué se vio |
|---|---|
| リズムゲーム → フリープレイ | Lista, panel (ya corregido), dificultad, canción y resultados |
| キャラクターセレクト | Lista de personajes y sus modelos 3D |
| DIVAルーム | Cuarto de Miku en 3D, animaciones, cámara y reloj con la fecha real |
| ショップ | Categorías, ítems de ayuda con precio y diálogo de salida |
| プレイレコード | Estadísticas totales, información por canción y lista de amigos |
| エディット | Editor: modos de inicio y lista de música. エディットプレイ vuelve al menú sin datos de edición |
| オプション | Volúmenes, autoguardado, datos de instalación e importación |
| セーブ | Guarda al instante (modo 5 de `sceUtilitySavedata`, sin diálogo del sistema): 4 pulsaciones, 4 guardados |

- **△ PV鑑賞 en la lista no hace nada, y es lo correcto.**
  - El juego recibe el botón (gestor `+28 = 0x40`, id 6). El manejador `0x089847F0` mira el byte `+0x17` del registro de la canción (1 en las 36) y después el `+0x18` (0 en las 36: el PV no está desbloqueado).
  - Toca el sonido de error y no abre nada. Habrá que probarlo con una canción superada.
  - Registros de canción: arreglo de 36 × 0x24 bytes. En la lista, la entrada `+0x14` apunta a él; `+0x0C` es el id de la canción y `+0x12` dice si se puede jugar.
- **Sin probar:** アドホック (necesita red). Extra, el tutorial y el modo Edición se probaron el 2026-12-29.

**Herramientas nuevas:**
- **`DIVAEX_AUTO` con pasos de espera:**
  - `until:DIR=VAL` o `until:DIR!=VAL` detiene la secuencia hasta que esa palabra de memoria cumpla la condición.
  - Con `/botón` al final (`until:08D21698=6/circle`), pulsa ese botón cada 3 s mientras espera.
  - Así la prueba ya no depende del reloj, que se desviaba entre corridas.
  - `0x08D21698` (página 0 del objeto de menús, `+0x138`) vale 6 en el inicio *y* en la lista: sirve para esperar al inicio con la partida del usuario (unos 36 s pulsando ○).
- **Pulsación de 100 ms** (antes 200 ms): con 6 frames los menús a veces repetían la pulsación y un ↓ avanzaba dos posiciones.
- **`scripts/peekfields.py`** sigue campos de un volcado de `DIVAEX_PEEK`. **`scripts/hoja.py`** une las capturas de una prueba en una hoja con el segundo de cada una.

## ▶ Próxima sesión: dos fallos que encontró el usuario (los dos resueltos)

### 1. ✅ Lista de canciones: el panel (BPM y estrellas) no cambiaba (2026-11-24, parche `0017`)

**Causa: la caché de texturas del renderizador, no la lógica del juego.**
- El juego dibuja el BPM y las estrellas **dentro de una textura** con la CPU al cambiar de canción. Por eso esos números nunca aparecían en RAM como enteros, texto ni dígitos.
- Para saber si una textura cambió, los dos renderizadores (GL y software) hacían un hash de **4096 palabras de muestra**. Es código original del runtime, no de las optimizaciones de rendimiento.
  - En una textura grande, los pocos píxeles de los dígitos caían entre las muestras y se seguía mostrando la versión decodificada vieja.
  - Al entrar en la canción y volver se liberaban las texturas, y por eso entonces sí se corregía.
- **Pista que lo descartó como fallo del juego:** con Ghidra, el manejador del modo 6 (`0x0898AC88`) sí marca la entrada al moverse (`0x0897B314`: `+0x3F = 1`, temporizador `+0x40`). Quien lee esa marca (`0x0898C00C`, `0x0897FD6C`) solo anima el desplazamiento durante 0,4 s. Con un hash completo, el panel se actualiza al instante.

**Arreglo (parche `0017`):** `psp_render_hash_bytes` (en `render.c`, declarado en `render.h`) hace el hash de **todos los bytes** con 4 carriles de 64 bits independientes, así que va al ritmo de la memoria. Cualquier palabra cambiada cambia el resultado. Lo usan el GL y el software (`SW_HASH_SAMPLES 0`).

**Verificado** (capturas en `build/bench/panel_hash2`): con la secuencia entrar, ↓, ○, ×, ↓:
- Justo después del primer ↓, 孤独の果て ya muestra BPM 180, EASY ★★ y NORMAL ★★★★.
- En Palette, EASY cambia a ★.

**Costo** (`PSPRECOMP_TEX_STATS=1`):
- Lista: 0,15–0,17 ms por frame para unas 33 texturas. Con un FNV completo en serie eran 0,34–0,38 ms.
- Canción (`scripts/bench.ps1 -Tag hashfull`): 0,17 ms por frame, 29,8 FPS y CPU total del 22,2 %, igual que antes.

Las 21 pruebas del runtime pasan. Lo que sigue es el historial de la investigación.

#### Historial

**Título original:** el panel (BPM y estrellas) y la música de muestra no cambian.

**Confirmado por el usuario (2026-11-19):** al moverse por la lista, **la música de muestra tampoco cambia**; sigue la de la primera canción. Encaja con la hipótesis: el panel se actualiza cuando la muestra nueva arranca, y esa muestra nunca arranca.

**Lo que se sabe** (detalles en la sección «pruebas del usuario», más abajo):
- Al entrar en la lista, el juego sí abre y arranca la muestra:
  - `0x08B7C0A0` (stop), `0x08B7C448`, `0x08B81494` (abrir archivo), `0x08B82464`, `0x08B7C3D0` (stream start), `0x08B7DA4C` y `0x08B7D844` (preparar ADXT).
- En cada movimiento solo hace:
  - `0x08B7C0A0(stream 0x08D98180, 0)` y `0x08B7D844(ADXT 0x08D969F4)`, que lo deja en DECINFO.
  - `0x08B7D884` ×2, `0x08B7D8B8` y `0x08B7EEFC(ADXT, 1)`.
  - 0,65 s después, `0x08B7C0A0(stream, -1)`.
  - **No** abre ningún archivo ni arranca el stream.
- El archivo 5 se sigue leyendo en orden (`sceIoRead` de 0x2B000 cada ~3,5 s), es decir, la muestra anterior.

**Plan:**
1. **Quién decide abrir el archivo.** Encontrar la función del juego que llama a `0x08B81494` al entrar en la lista (con `DIVAEX_HOOKS=1 DIVAEX_HOOKS_FROM=100000`, mirar el `ra` de ese hook y subir por la pila).
   - Ver por qué no se llama al moverse: ¿espera un estado de ADXT (`0x08B7DB18(handle)`, como en el bug de NEW GAME), una bandera de CRI FS o el fin de la lectura anterior?
2. **Leer el estado del reproductor en cada frame tras un movimiento.** Usar `DIVAEX_PEEK=08D969F4,196` y `DIVAEX_PEEK` del stream `0x08D98180`, con `DIVAEX_SHOT_MS=500` para más muestras.
   - Comparar con lo que pasa al entrar en la lista.
3. **Comparar con PPSSPP** (el oráculo, `tools/ppsspp/Oraculo.bat`): con el registro de E/S, ¿se abre un archivo nuevo o se hace un `sceIoLseek` a otra posición al moverse? Lo ejecuta el usuario.
4. **Sospechosos por experiencia:** el cerrojo ligero (`LwMutex`, parche `0007`), los event flags de los hilos de CRI FS, o una llamada asíncrona (`sceIoReadAsync`/`sceIoWaitAsync`) con estado incorrecto.

**Cómo reproducirlo** (unos 2,5 min; con `DIVAEX_SHOT_MS=1000` y `DIVAEX_SCALE=1` para ver capturas):
```
DIVAEX_AUTO = "circle,none,none,start,up,circle,none,none" + ",circle,none"×12 + ",circle" + ",none,down"×4
```
La lista aparece hacia los 119 s y los ↓ caen a los 122, 128, 134 y 140 s.

**Avance (2026-11-24):**
- **Dos tipos de reproductor ADX:**
  - `0x08D969F4` y `0x08D96AB8` son los efectos de sonido del menú (el clic al moverse), y funcionan.
  - `0x08D96DC8` es la música, que solo se arranca al entrar en la lista. La pila del juego en ese momento es `0x088F21C0` → `0x088F3818` → `0x0880B41C` → `0x0880B534` → `0x0880DD2C` → CRI.
- **`0x088F3818(obj)` pone la música de la pantalla según `obj+8`:**
  - Tipo 1: la muestra de la canción `obj+12`, de la tabla `0x08C38A08`.
  - Tipo 2: las músicas genéricas `0x2C`/`0x2A`.
- **`0x088F21C0` solo la pone si no suena nada:** pide `0x0880BAAC(S) == 0` (lee `S+1172`/`S+1176`) y `0x0880C28C(S, 0) == 0` (`S+1052`), con el objeto de sonido `S = 0x08D20C60` (`0x0899BA2C()`).
- **En la lista suena la música genérica `0x2A`** (`S+1184 = S+1216 = 0x2A`). `S+1172 = 1` desde que se entra y nunca vuelve a 0.
  - Lo pone a 1 `0x0880DD40`. Lo bajan `0x0880E030` (detener música, llamado desde `0x0880B76C`/`0x0880B7D8(S, máscara 1)`) y `0x0880CAF0`.
  - **Prueba:** forzar `S+1172 = 0` con `DIVAEX_POKE=08D210F4,0,121000` **no** arranca la muestra ni corrige el panel. Hay otra condición, o la decisión se toma antes.
- **El panel se corrige al entrar en la canción y volver** (verificado con capturas): 孤独の果て pasa a BPM 180, EASY ★★, NORMAL ★★★★.
  - Ni el BPM 160→180 como entero de 32 bits ni como float aparecen en RAM, así que el panel guarda otra cosa (un índice o un puntero al registro de la canción).
  - Con el patrón 0,0,1 de «canción mostrada» salieron 11 candidatas. `0x0902C664` es memoria genérica (la escriben `memcpy`/`memset`), así que se descarta.
- **Problema práctico:** la navegación automática por tiempos se desvía a partir de cierto punto (una vez entró en «エクストラ» por un desfase de un paso). Para seguir conviene:
  - Hacer la secuencia más robusta, con pausas más largas y comprobando con capturas.
  - O que el usuario juegue mientras corre el registro: `DIVAEX_SNAP` con instantes elegidos a mano, o un futuro `DIVAEX_SNAP_KEY` que haga las fotos al pulsar una tecla.
- **Herramientas nuevas:**
  - `DIVAEX_POKE=<dir>,<valor>,<desde ms>`.
  - `DIVAEX_SNAP_PAT` admite `!v` («distinto de v»).
  - `DIVAEX_HOOK_STACK=<hook>` imprime las palabras de la pila del juego que parecen direcciones de retorno.
- **Sesión 2026-11-24 (tarde): lo que se descartó y lo que se sabe.**
  - Con `DIVAEX_SNAP`, en una secuencia que funciona (entrar en la lista, ↓, ○, ×, ↓; capturas en `build/bench/panel5`), el panel muestra la canción anterior a los 142–145 s.
    - El BPM no está en RAM como entero, float, texto ASCII/UTF-16 ni como dígitos sueltos (6→8), y las estrellas (3→4) tampoco. El panel debe de dibujarse a partir de un puntero, o rellenar un búfer de dibujo cuando se refresca.
    - `0x08CBAE94` sigue el patrón 0,0,1,1, pero es un color animado de un elemento 2D (lo escribe `0x089976E8`, el animador de interfaz sobre `G = 0x08CAD678`). Descartado.
  - **Perfil de funciones en tres ventanas** (build de traza; `build/bench/perfiles_panel.ps1`): entrada (refresca), vuelta (refresca) y movimiento (no refresca). Hay 35 funciones en las dos primeras y no en la tercera.
    - Entre ellas, `0x0897E000`, `0x0898004C` (botones), `0x08981F40`, `0x089824B8` y `0x08982618`.
    - `0x0897E000` es la página 0 del objeto `0x08D21560` (2 páginas de 368 bytes, estado en `+308`), en estado 2. Corre unos 11 frames en cada transición (109,2, 110,5 y 116,9 s) y no reacciona a los movimientos: parece la ventana de dificultad, no el panel. Se vuelcan sus campos con `scripts/peekfields.py`.
  - **Siguiente propuesta:** decompilar con Ghidra (en `tools/`, ya aprobado) las funciones `0x08981F40`, `0x089824B8` y `0x08982618`, y quien llama a `0x0897BED0` (cuyo resultado, `v0->16`, es el índice enfocado).
    - Así se vería qué decide refrescar el panel al cambiar de canción. Lo más probable es una comparación «canción enfocada ≠ canción mostrada» con un campo que no cambia, o una animación de desplazamiento que no termina.
    - Comparar después con PPSSPP: `DIVAEX_SNAP` no existe allí, pero su depurador de memoria sí.
- **Ghidra en modo headless funciona (2026-11-24):**
  - **Instalación:** la extensión Allegrex está descomprimida en `tools/ghidra_12.2_PUBLIC/Ghidra/Extensions/`. Java 25 (Temurin) ya estaba.
  - **Imagen:** `build/ghidra/eboot_08804000.bin` es el PT_LOAD del ELF reubicado. Se importa en bruto con `-loader BinaryLoader -loader-baseAddr 0x08804000 -processor Allegrex:LE:32:default`, para que no se reapliquen las reubicaciones; el proyecto queda en `build/ghidra/DivaExtend`.
  - **Decompilar:** `scripts/ghidra/Decompilar.java` decompila las direcciones que se le pasen a un `.c`.
    ```
    tools\ghidra_12.2_PUBLIC\support\analyzeHeadless.bat build\ghidra DivaExtend -process eboot_08804000.bin -noanalysis ^
        -scriptPath scripts\ghidra -postScript Decompilar.java build\ghidra\salida.c 089847F0 0898C4F0
    ```
    La salida es código derivado del juego: se queda en `build/`, nunca va a git.
  - **Lo que salió:**
    - `0x0897BED0(obj, página, i)` devuelve la entrada `i` de la lista de la página: `*(obj + pág*0x170 + 0x11C) + i*4`. Su `+0x10` es el índice de la canción.
    - `0x089847F0` es el manejador de botones de acción de la lista: ○ (7), × (8), □ (9), △ (6), 0/1, 10/11. Pone un código de acción en `obj + pág*0x170 + 0xF4` y no maneja ↑/↓.
    - `0x08981500`/`0x0898C4F0`/`0x0898C134` son un widget de texto genérico con transición (estado `+0x70`: 2 fundido de 0,3 s, 3 desplazamiento, 4/5…), usado en muchas pantallas.
    - `0x08981F40`/`0x089824B8`/`0x08982618` colocan y colorean los sprites de ese widget (capa 10, tabla de posiciones `0x08C67F1C`, 0x1C bytes por entrada).
  - **Siguiente:** preparar el proyecto completo, para tener referencias cruzadas:
    - Importar como funciones todas las entradas que conoce psprecomp (las 162 485 de `build/generated`, por ejemplo con un script que cree cada función).
    - Ejecutar el análisis automático una vez.
    - Después, buscar quién llama a `0x0897BED0` o lee `obj+0x11C` y quién maneja ↑/↓ en la lista, para llegar a la rutina que debería refrescar el panel.
  - **Hecho (2026-11-24): proyecto completo con referencias cruzadas.**
    - `scripts/ghidra/CrearFunciones.java` crea las 23 729 funciones de la lista de psprecomp (`build/ghidra/funciones.txt`). Después se ejecuta el análisis automático una vez (unos 274 s, con `GHIDRA_MAXMEM=6G`).
    - `scripts/ghidra/QuitarNoReturn.java` quita la marca «no retorna» que el análisis puso por error a 14 funciones, como `0x0880ED9C` (efecto de sonido), que cortaba la decompilación.
    - `scripts/ghidra/Referencias.java` lista quién referencia cada dirección.
    - Para solo leer, se añade `-readOnly` a `analyzeHeadless`.
- **Confirmado en PPSSPP (2026-11-24): en el original suena una sola música en todo ese menú.** Que la muestra no cambie es **normal**, y la hipótesis de que el panel espera a la música queda descartada (forzar `S+1172 = 0` tampoco lo corregía). El fallo real es solo el panel (BPM y estrellas).

### 2. ✅ Cruceta y stick del mando: funcionan (2026-11-24)

**Resuelto, sin cambios en el código:**
- Con `PruebaMando.bat`, el registro del usuario muestra que todas las direcciones llegan al juego, solas y combinadas (↓ + × `0x4040`, → + ○ `0x2020`).
- El gestor de entrada las traduce bien (↑ id 2, → id 3, ↓ id 4).
- **El usuario confirma** que en esa partida las flechas contaron en notas normales, en notas dobles y en los menús.
- Lo más probable es que el primer reporte se mezclara con el fallo del turbo (imagen congelada al soltar Tab), arreglado en el parche `0016`.
- Lo que sigue es el historial de la investigación.

#### Historial

**Avance (2026-11-24):**
- **Lectura del mando:** el juego solo importa `sceCtrlPeekBufferPositive` y `sceCtrlSetSamplingMode`. El mando se lee por SDL3 («Xbox One Controller» en `run.txt`).
  - La cruceta de SDL (botones 11-14) va a `B_UP` 0x10, `B_DOWN` 0x40, `B_LEFT` 0x80 y `B_RIGHT` 0x20, todo correcto. El runtime no filtra nada.
- **En los menús las flechas sí funcionan:**
  - En la pantalla previa a la canción, ◄ ► cambian «ボタン音».
  - En resultados, ← mueve el cursor a HELP ITEM.
  - Con `DIVAEX_AUTO`, ↓ mueve la lista.
- **En la canción no:** con `DIVAEX_AUTO` pulsando solo ↑ → ↓ ← durante toda la canción, los resultados dan COOL, FINE, SAFE y SAD a 0 (13 WORST).
  - Pulsando ○ al mismo ritmo, en otras pruebas siempre salía alguna nota acertada.
- **Confirmado en PPSSPP (2026-11-24): en el original las flechas valen como notas**, y hay notas dobles (○ + →).
- **La lógica del juego acepta las flechas** (`0x089BC2DC`, el juicio de notas):
  - En el gestor de entrada, los ids son ↑ 2, → 3, ↓ 4, ← 5, △ 6, ○ 7, × 8 y □ 9. La máscara de pulsados está en `+28` y la devuelve `0x0896383C`.
  - Para una nota normal se usa una máscara combinada (`0x44` △/↑, `0x88` ○/→, `0x110` ×/↓, `0x220` □/←) y se comprueba `pulsado & máscara`.
  - Para las dobles (tipos 8 a 11), `0x089BE2E0` recibe la flecha y el botón por separado.
  - Con `DIVAEX_PADLOG`, ↑ automático pone `+28 = 0x0004` y → pone `0x0008`: la entrada llega bien.
- **La prueba automática no era concluyente:** pulsa a ciegas cada 3 s, y con ○ también solo acertaba 1 o 2 notas por casualidad.
- **Hipótesis actual:** el fallo está en el camino del mando físico (SDL3), que el modo automático se salta (`psp_ctrl_force`).
  - Para comprobarlo está `PruebaMando.bat` (activa `DIVAEX_PADLOG` y escribe `build\game\mando.txt`): si al pulsar la cruceta no aparecen líneas `[pad] … botones 00000010/20/40/80`, el problema está en `sdl_pad`/`pad()`/`psp_ctrl_set`.
- Antes se pensaba: confirmar en PPSSPP si en el original una flecha vale por su botón (↑ = △, etc.) en notas normales.
  - Si vale, buscar dónde juzga la canción las pulsaciones: el gestor `0x08CC5D18` y los ids de botón que consulta, comparados con los del menú (ids 2-5 para direcciones en `0x08971D6C`).

**Reporte del usuario (2026-11-19):** «las teclas (izquierda, derecha, arriba, abajo) del control no aceptan las entradas; usé el joystick y los botones direccionales y no agarró ninguno».

**Por confirmar con el usuario:** si pasa en los menús, en la canción (en DIVA las flechas también valen como notas: ↑ △, → ○, ↓ ×, ← □) o en ambos. Y si las flechas del teclado sí funcionan.

**Lo que se sabe:**
- En el runtime (`refs/.../src/window.c`), la cruceta de XInput (bits 11-14) va a `B_UP`, `B_RIGHT`, `B_DOWN` y `B_LEFT` (`DEFAULT_PAD_LIST`), y el stick también genera flechas (`g_stick_raw`).
- El modo automático (`psp_ctrl_force`) mueve la lista con `down` sin problema, así que el juego sí reconoce las flechas.
- El fallo estaría entre XInput/SDL y `psp_ctrl_set`.

**Plan:**
1. **Ver si los bits llegan al juego:** `DIVAEX_PADLOG=1`. El hook del lector del mando en `0x08A9C870` anota cada cambio de botones (`[pad] … botones XXXXXXXX`).
   - Pulsar la cruceta: si no aparece nada, el problema está en el host o en el runtime; si aparece, en el juego.
2. **Si no llegan:**
   - Revisar `xinput_pad` y `sdl_pad`. Con `SDL3.dll` junto al exe se usa SDL, que tiene otra correspondencia de botones.
   - Revisar `pad()`/`from_stick` y el estado de `g_pads`. El launcher no reasigna nada, pero conviene comprobar `psp_window_set_pad`.
   - Ver si el sondeo cada 4 ms (cambiado hoy) afecta a algo. No debería: los botones se leen igual.
3. **Si llegan pero el juego no reacciona en la canción:** puede que el juego distinga entre «solo flechas» y «botones». Mirar `0x089637B8` (bits pulsados del gestor `0x08CC5D18+28`) y qué ids de botón consulta la canción.

## 2026-11-19: pruebas del usuario

**✅ Turbo (Tab): la imagen se congelaba al soltarlo.** Lo introdujo el parche `0010`.
- Para no entregar dos veces la interrupción de un vblank, se guardaba su *número*. Con turbo los vblanks son 4 veces más cortos y el número crecía 4 veces más deprisa.
- Al soltar Tab, los números volvían a ser más pequeños que el último entregado y ya no se entregaba ninguna interrupción. El flip ocurre en el manejador de vblank del juego, así que la imagen se congelaba.
- Ahora se compara el *instante* en que tocaba cada vblank (parche `0016`).
- Verificado con `DIVAEX_TURBO_AT=20000,30000` (turbo solo en ese intervalo): después vuelve a 60 vblanks y 30 imágenes por segundo.
- Además, Tab solo cuenta con la ventana del juego en primer plano. `GetAsyncKeyState` es de todo el sistema, y un Tab en otra aplicación aceleraba el juego.

**🐞 → ✅ Lista de canciones: el panel (BPM y estrellas) no cambia al moverse** (resuelto el 2026-11-24 con el parche `0017`: hash de textura completo). Lo notó el usuario y está reproducido: siempre muestra BPM 160, EASY ★ y NORMAL ★★★.
- Ya pasaba antes del trabajo de rendimiento, y también con el renderizador por software, así que es lógica del juego.
- El índice de la canción enfocada sí se actualiza. Está en `0x08D22D1C+20`; lo escribe `0x0897DF10` en cada frame (tras `0x0897BED0`). Se encontró con la herramienta nueva `DIVAEX_SNAP` + `DIVAEX_SNAP_PAT`, que fotografía la RAM y busca valores que sigan una secuencia.
- En cada movimiento el juego prepara de nuevo el reproductor ADX `0x08D969F4` (`0x08B7D844` lo deja en DECINFO) y detiene el stream `0x08D98180`. Pero no abre el archivo de la nueva muestra (`0x08B81494`, `0x08B82464`) ni arranca el stream (`0x08B7C3D0`), como sí hace al entrar en la lista.
- Al parecer, la música de muestra tampoco cambia: el archivo se sigue leyendo en orden.
- Hipótesis: el panel se actualiza cuando la muestra nueva empieza a sonar. Es la misma familia que el antiguo bug de la pantalla negra (CRI/ADX).
- Herramientas para seguir:
  - `DIVAEX_HOOKS=1` con `DIVAEX_HOOKS_FROM=<ms>` (el rastreo de CRI desde un momento dado).
  - `DIVAEX_WATCH` en el build de traza, que ahora vuelca los últimos escritores al final de la prueba.

## 2026-11-19: rendimiento para equipos modestos (y pensando en Android)

**Medición repetible:** `scripts/bench.ps1`.
- Crea una partida nueva en `build\bench` (no toca las tuyas) y juega «ねこみみスイッチ».
- Mide los FPS de la canción y la CPU de cada hilo por su nombre (`DIVAEX_CPU_FROM`), además de la RAM máxima.
- Opciones:
  - `-Affinity 100` limita el juego a ciertos procesadores (aquí, un núcleo de eficiencia).
  - `-Exe build\game\diva_extend_igpu.exe` usa la variante que no pide la GPU dedicada.
  - `-Renderer software`, `-Scale N` y `-Shots` (capturas para comparar la imagen).

| Paso | CPU total en la canción (% de un núcleo) |
|---|---|
| Inicio del día | 117 % |
| Sin esperas activas | 39 % |
| Hash de la paleta por CLOAD | 37 % |
| Sombra del estado GL | 30 % |
| Búfer de vértices en flujo | 27 % |
| Agrupar dibujos | **25 %** |

1. **Esperas activas.** Todo retardo de más de 2 ms giraba sus últimos 2 ms con `SwitchToThread`. Lo hacían los hilos de CRI y la salida de audio bloqueante: con bloques de 5,8 ms, un tercio de núcleo por hilo sin trabajar.
   - Ahora solo el ritmo del vblank pide precisión (`psp_threadman_sleep_precise_us`), y la consigue con un temporizador de alta resolución de Windows (`CREATE_WAITABLE_TIMER_HIGH_RESOLUTION`) en vez de girar.
   - El audio no empeoró (mismos bloques sin datos, casi todos del arranque).
2. **Paleta (CLUT):** se calculaba su hash en cada dibujo (unos 3500 por frame, ~1 ms). Ahora se calcula una vez por `CLOAD` (`psp_draw_state.clut_hash`).
3. **Sombra del estado GL** (`render_gl.c`):
   - Cada dibujo volvía a fijar unas 25 cosas (enable, scissor, blend, depth, uniforms).
   - Unas macros desvían *todas* esas llamadas del archivo a una copia del estado, que solo llama a GL si algo cambia: de ~64 000 llamadas por frame a ~70.
   - Hay un solo programa de shaders, así que las uniforms se identifican por su ubicación.
4. **Búfer de vértices en flujo:** antes había un `glBufferData` por dibujo. Ahora un almacén de 4 MB se llena con `glBufferSubData` y solo se renueva al llenarse.
5. **Agrupar dibujos:**
   - Los triángulos de dibujos seguidos con el mismo estado se dibujan juntos. Tiras y abanicos se convierten a listas conservando la orientación y el último vértice (el que da el color plano).
   - El lote se vacía ante cualquier cambio real de estado y antes de toda llamada que dependa del orden: texturas, framebuffers, clear, blit, lecturas y los dibujos propios de los efectos.
   - Resultado: **3500 dibujos por frame en ~80 llamadas**. Clave para Android, donde cada llamada de dibujo es cara.
6. **Entrada:** se consulta cada 4 ms en vez de cada 1 ms; el juego la lee una vez por frame.
7. **Renderizador por software:** decodifica cada textura una sola vez y lee los téxeles directamente (la GE pasa de 62 % a 54 % de un núcleo).
8. **Nombres de hilo** del host (GE, audio, ventana, entrada, vblank), visibles en el informe de CPU.
9. **CMake:**
   - El código generado es ahora una biblioteca de objetos (`divaex_gen`) compartida por `diva_extend` y la variante de pruebas `diva_extend_igpu`, que no pide la GPU dedicada.
   - La variante solo se compila si se pide.

**Resultados (canción, 30 FPS = el ritmo de la PSP):**

| Configuración | FPS | CPU total | RAM máx. |
|---|---|---|---|
| i5-12500H + RTX 3050 | 30,0 | 25 % de un núcleo | 183 MB |
| Gráfica integrada Iris Xe | 29,8 | 25 % | 252 MB |
| 2 núcleos de eficiencia (E-core) | 29,9 | 34 % de un E-core | — |
| 1 núcleo de eficiencia | 29,8 | 25 % | — |
| Integrada + 1 núcleo de eficiencia | 29,8 | 24 % | 241 MB |
| Software, sin GPU (núcleo rápido) | 29,0 | 76 % (la GE, 54 %) | — |

**Pruebas de psprecomp** (`build/psprecomp-tests`: el runtime como proyecto principal con `-DPSPRECOMP_REAL_THREADS=ON`, y luego `ctest`): **pasan las 21**.
- Antes de hoy ya fallaban 2, por cambios intencionados de parches anteriores. Ahora sus expectativas están actualizadas:
  - `emit`: el *delay slot* de una llamada que pertenece a otra función se ejecuta antes de la llamada (parche `0003`).
  - `hle`: el contador de vblank cuenta tiempo, no esperas (parche `0006`).
- Mis cambios de hoy rompieron 2 y ya están corregidos:
  - `raster`: la caché de texturas por software ahora también compara un hash rápido en cada dibujo.
  - `hle`: dos NID informativos cuyo nombre real no se conoce se registran sin nombre, como pide psprecomp.
- Arreglo real que salió de una prueba: el contador de vblank (`sceDisplayGetVcount`) y las esperas de vblank contaban desde orígenes distintos. Ahora comparten origen, así que el contador cambia justo cuando despiertan los que esperan.

**Regularidad del ritmo** (`PSPRECOMP_TRACE_GE_TIME`): 330 flips seguidos en la canción, todos entre 32,0 y 34,5 ms (mediana 33,38 ms).

**Cargas:** entre confirmar la canción y que empiece (~15 s), el juego no lee ningún archivo. Va frame a frame descomprimiendo datos que ya tiene en memoria mientras muestra la animación, así que la duración la marca el propio juego. Para acortarla está el turbo (mantener Tab).

**Prueba de resistencia** (`scripts/soak.ps1`: partida nueva y ○ cada 3 s durante 15 min):
- El juego repite canción → resultados → RETRY durante 15 min (unas 5 partidas).
- RAM estable en 156 MB, sin fugas; entre 29,8 y 29,9 FPS en todos los tramos; ninguna caída.

**Falsa alarma: «la segunda pantalla de resultados no acepta botones».** Era la herramienta de prueba, no el juego.
- `DIVAEX_AUTO` guardaba como mucho 64 pasos (y cortaba el texto a 512 caracteres), así que la secuencia se acababa a los 212 s y repetía su último paso, que era «nada».
- Ahora admite 4096 pasos y anuncia cuántos leyó (`[host] DIVAEX_AUTO: N pasos`).
- Por el camino quedaron herramientas útiles para el futuro:
  - `DIVAEX_PEEK=<dir>,<bytes>` vuelca memoria del juego cada 5 s.
  - Un hook en `0x08A9C870`, el lector del mando del motor Alchemy, anota cada cambio de botones.
- Lo que se aprendió del juego:
  - El menú de resultados (`0x08971D6C`) es una máquina de estados en `obj+112`, con la tabla en `0x08C04198`.
  - El gestor de entrada está en `0x08CC5D18`; los botones pulsados, en `+28`.
  - La entrada se bloquea mientras dura un fundido de pantalla, con su alfa en `0x08CAD678+1072`.

**Pendiente:**
- **Renderizador por software:** para equipos sin OpenGL 3.3 hay que rehacer su bucle por píxel (recorrer por tramos, atributos incrementales, sin comprobaciones repetidas).
- **Perfilador:** en el último build con símbolos, DbgHelp no carga el `.pdb` (error 487); falta averiguar por qué.

## 2026-11-18: 🎵 ¡primera canción jugada!

Con `-Keys "circle,none,none,start,up,circle,none,none" + ",circle,none"×50` (borrando antes la partida), en 200 s y **sin caídas**:
NEW GAME → traspaso de datos de 2nd → ajuste de instalación (OFF) → autoguardado (crea `NPJH50465MAIN00`, 285 KB) → menú **リズムゲーム** (Tutorial / Free Play / Extra, con Miku en 3D) → **«ねこみみスイッチ» NORMAL** → **la canción se reproduce con su PV en 3D, el HUD y la barra de vida**.

**Último bug corregido (parche `0008`)**: tras el autoguardado se caía con una escritura en `0x152`.
- Método: `last label` por hilo en el informe del acceso inválido → `0x089AC6F0 sw $zero, 0($a1)`, con `a1` leído de `sp+120`. Vigilancia de escrituras (`DIVAEX_WATCH=09FBF8E8`, un anillo de los últimos 32 escritores que se vuelca en el fallo) → lo pisaba `0x088DC444` con su tabla local, porque su `sp` estaba **dentro** del marco del llamador. La auditoría de pila del runtime dio la pista: `sp NOT RESTORED by callee 0x08959544: -16`.
- Causa: `0x08959544` es un `switch` con tabla de saltos que reserva 16 bytes. Su caso 3 (`0x08959704`) termina en `jalr` y sigue en el bloque siguiente hasta el epílogo común. El emisor contaba **`jalr` como terminal** (`in.is_indirect`), igual que `jr`, así que no generaba la continuación: la función volvía sin liberar la pila.
- Arreglo: `last_terminal = in.is_return || (in.is_indirect && !in.is_call) || (in.is_jump && !in.is_call)`. Es un bug general de psprecomp.
- Los avisos `sp UNBALANCED in …` de los saltos de cola (un fragmento con epílogo al que se salta y luego `return`) son esperables. Los que importan son los de `sp NOT RESTORED by callee`.

**Prueba del usuario (2026-11-18, Jugar.bat con mando)**: jugó *Palette* (EASY) con **sonido**. Funcionan las notas, la puntuación, la letra y el menú de pausa (RESUME/RETRY/RETURN). La canción termina y aparece la **pantalla de resultados** («リザルト»).
- Las estadísticas `[audio]` del host (cada 5 s: bloques, pico y volumen) confirman que el juego entrega PCM real (picos de ~27 000).

**✅ Resuelto (parche `0009`): la aguja de los objetivos no giraba.** El emisor pasaba a `psp_vcst` el campo `vs` (bits 8–14) en lugar del índice de la constante (bits 16–20). Todo `vcst` cargaba la constante 0 (0.0) en vez de, por ejemplo, 2/π (índice 5, en `0x08AF54B4`/`0x08AF54E0`), y el ángulo de la aguja salía siempre 0. Ahora se emite `psp_vcst(vd, (raw >> 16) & 0x1F, size)` y las agujas giran. Además, `ge.c` avisa si descarta primitivas con *morphing* (no aparece ninguna en una canción).

Historial del diagnóstico: **la aguja de los objetivos no gira.** En el original, cada objetivo tiene una aguja de reloj que gira hasta el momento de pulsar; aquí sale siempre apuntando arriba.
- Pasa igual con `DIVAEX_RENDERER=software`, así que no es el renderizador GL: es la lógica del juego o el intérprete de la GE, que comparten los dos.
- `vsin`/`vcos` de la VFPU están bien implementados, y solo aparece un uso de cada uno y ningún `vrot`.
- Sospechosos: primitivas con *morphing* (`ge.c` las descarta: `VT_MORPHS > 1 → return 0`), alguna matriz o algún comando de la GE ignorado, o la conversión de ángulo en código del juego.
- `PSPRECOMP_TRACE_GE=<vblank>` no registró el frame pedido; hay que revisar esa herramienta.

**Pendiente**: comprobar que las notas aparecen y responden a los botones (en la prueba solo se pulsa ○ cada 3 s); que la canción termina y llega a la pantalla de resultados; y el rendimiento (FPS) en el PV.

### ✅ RESUELTO: la pantalla negra y la falta de audio eran un mutex ligero injusto (parche `0007`)

**Método**: traza HLE por hilo (`PSPRECOMP_TRACE_HLE_MS=<ms>`, que escribe `hle_trace.txt` con búfer; `PSPRECOMP_TRACE_HLE_ENTER=1` también registra entradas en `hle_enter.txt`; `PSPRECOMP_TRACE_HLE_ALL=1` no filtra nada). La compara con el log de PPSSPP `scripts/hlediff.py <traza> <ppsspplog> --thread "<hilo>"`, que junta las rachas de cerrojos.
- `user_main` coincide con PPSSPP en miles de llamadas.
- **`CRI ADX Audio`**: en PPSSPP llama a `sceDisplayWaitVblankStart` en bucle todo el tiempo; en el port se para tras 2 vblanks. Su última llamada, **`sceKernelLockLwMutex(0x08DA0504)`, no volvía nunca**. Mientras tanto, `CRI Wave out` hacía Lock/Unlock de ese mismo mutex en bucle.
- **Bug 1**: `Lock` esperaba cediendo la CPU y volviendo a mirar, y `Unlock` solo ponía el contador a cero, así que el hilo que hacía Unlock/Lock en bucle lo recuperaba siempre (inanición). En la PSP, Unlock pasa el mutex al primer hilo en espera. **Arreglo**: una cola FIFO de espera por cada work area.
- **Bug 2**: `Unlock` no comprobaba el dueño. `CRI Wave out` hace miles de Unlock de un mutex que no tiene (PPSSPP: `SCE_LWMUTEX_ERROR_NOT_LOCKED`), y aquí liberaban el mutex de otro hilo. **Arreglo**: si el hilo no es el dueño, se devuelve `0x800201CC` sin tocar nada; si hay *underflow*, `0x800201CD`.
- **Resultado**: los reproductores ADXT terminan (estado 0) y **NEW GAME avanza a la pantalla «前作データの引継ぎ»** (traspaso de datos de Project DIVA 2nd, ○ para seguir). **Audio confirmado por el usuario** con Jugar.bat: se oye el «SEGA» con la voz de Miku y los sonidos del menú.
- También en `0007`: un perfil de funciones limitado a un hilo (`PSPRECOMP_PROF_THREAD=<nombre>`) y `psp_threadman_current_name()`.

### Causa de la pantalla negra: el audio ADX de CRI no lee sus archivos (2026-11-17)

**Oráculo PPSSPP**: `tools/ppsspp/` (v1.20.4, SHA256 verificado). `Oraculo.bat` abre la ISO JP con log de depuración en `tools/ppsspp/ppsspplog.txt`. Lo ejecuta el usuario: el modo automático no deja a Claude lanzarlo.
- En el juego real hay lecturas **después** del arranque. En el menú (17:44), varias pequeñas de `Diva2ExData.cpk`. Tras NEW GAME (17:48–17:49), unos 0,5 MB de `Diva2ExData.cpk` y 6 KB + 350 KB de `Diva2ExSound.cpk`. En el port no ocurre ninguna.
- Tras NEW GAME, el juego real llama a `sceRtcGetTime64_t`, `sceRtcGetCurrentClockLocalTime` y `sceWlanGetEtherAddr` (crea el ID de jugador). En el port no llega ahí.
- `sceKernelWaitSemaCB` suma 33 779 llamadas en ambos: no es una diferencia.

**Bug de psprecomp corregido** (parche `0006`): `sceDisplayGetVcount` contaba *esperas* de vblank. Con 4–5 hilos esperando cada vblank, corría unas 3,7 veces más rápido (unos 220/s). Ahora se calcula con el tiempo transcurrido y es acumulativo, así que no retrocede al soltar el turbo. Tras el cambio va a ~59,4/s. No era la causa del negro.

**Perfil menú frente a NEW GAME** (`psp_prof_dump(…, 0)` vuelca todas las funciones): tras NEW GAME se ejecuta cada frame el estado `0x089557D0`.
- Ese estado espera a `0x0880BD94(0x08D20C60)`, que comprueba una lista de 5 recursos.
- Cada recurso se da por listo solo si `0x08B7DB18(handle)` —el estado de un reproductor **ADXT** (CRI ADXT/PSP Ver.11.07b)— **no** es 1–4.

**`DIVAEX_ADX=1`** (host) imprime cada 5 s el estado de esos 5 reproductores (byte `handle+1`):
- En el título, el reproductor 0 oscila entre 0 y 1 sin llegar a sonar.
- Tras NEW GAME, los reproductores 0–3 se quedan en **estado 1 (DECINFO: esperando la cabecera)** para siempre.
- **Conclusión:** ADXT pide leer la cabecera ADX y esa lectura nunca llega a `sceIoRead`. Eso explica el **silencio** (que el usuario confirmó a mano con el mando: no hay sonido) y la **pantalla negra**, porque la escena espera a que terminen esos sonidos.

**Seguimiento con hooks** (`scripts/regen.ps1` pasa `--hook` a `emit`; el host los recibe en `psp_game_hook`):
- `0x08B93CFC` es el informe de errores de CRI (mensaje, argumento). **No se emite ningún error.**
- **Servidor de streams ADX** (`0x08B7C5FC`): el *try-lock* `0x08B8FBE4` sobre la bandera `0x08D731DC` siempre tiene éxito (no hay callback de cerrojo en `0x08D7DF9C`). Recorre 40 streams de 104 bytes desde `0x08D98180` y llama a `adxstmf_stat_exec` (`0x08B7B88C`) para cada stream activo, unas 7 veces por vuelta.
  - Nota: el perfil de funciones no lo mostraba, pero los hooks sí. Los conteos del perfil no son fiables para estas funciones.
- **El reproductor ADXT 0** (`0x08D969F4`, 0xC4 bytes): bytes `01 01 02 02` (en uso, estado 1 = DECINFO). Usa el stream 0 (`+8 = 0x08D98180`) y el búfer `0x08DA1040`; los búferes de `+0x20` y `+0x2C` están a cero.
- **El stream 0**: `01 00 01 01…`, en uso y en **estado 1 (inactivo)**, con `+8` (lector o archivo) = 0. `adxstmf_stat_exec` solo actúa cuando el estado es 2 (empezar). **Nunca recibió archivo ni orden de empezar.**

**Más hooks** (2026-11-17, `TRACE_HOOKS` en el host; `scripts/regen.ps1` pasa la lista):
- Los 4 reproductores de la lista de NEW GAME (`0x08D969F4`, `…6AB8`, `…6B7C`, `…6C40`) **se arrancan durante el arranque y el título** (7,7 / 14 / 15 / 17 s). Lo hace `0x08B7D844` (preparación de ADXT, pone el estado 1), llamada desde `ra = 0x08B7E8D4`. Nunca salen de DECINFO; tras NEW GAME la escena solo espera a que terminen.
- `0x08B7D844` llama a un método virtual del origen (vtable `0x08D3AA48`, método `0x08B8D3B0` → `0x08B8CEF4`), que solo reinicia los contadores de un **búfer circular** (CRI «SJ», stream joint). Alguien tiene que meter ahí los datos.
- La capa de streams ADX: los 7 streams se crean al arrancar (`0x08B7C7BC`); `0x08B7C0A0` (stop, estado 1) se llama en cada intento; **`0x08B7C3D0` (estado 2, start) no se llama nunca**. El stream asociado (ADXT+8) sigue sin archivo.
- El despachador de servidores de CRI (`0x08B8F72C`, hilo `CRI ADX File`) solo tiene registrado `0x08B79488` (el servidor de ADXT), en la tabla de `0x08D7DE34`.
- CRI llama a `sceIoRead` mediante punteros a los stubs (tabla de dispositivo), no con `jal` directos: ninguna de las 5 funciones del juego que llaman a `sceIoRead` corre durante el arranque.
- **Ningún error de CRI** por ninguno de sus dos canales (`0x08B93CFC` y `0x08B93C7C`).

**Conclusión provisional**: ADXT se puso en DECINFO, pero la apertura del archivo de audio (capa CRI File System ADX / binder de CPK → loader de CRI FS) no llega a completarse o ni se pide. Por eso el stream no arranca y nunca hay `sceIoRead`.

**Siguiente (enfoque sistemático)**: comparar, hilo a hilo, la secuencia de llamadas HLE del port con el log de PPSSPP durante los primeros ~20 s (cuando se arrancan los reproductores). Hay que añadir al runtime una traza de cada llamada HLE con el nombre del hilo y un límite de tiempo. El primer punto en que `user_main` o un hilo de CRI se desvía señalará la función HLE que responde distinto (lo más probable: event flags, semáforos, callbacks o tiempo).

### Perfil de funciones (parche `0005`)

- `cmake -DDIVAEX_TRACE=ON` compila el C generado con `PSPRECOMP_TRACE` en un build aparte (`build/game-trace`).
- El runtime cuenta las entradas en cada función: `psp_prof_reset` y `psp_prof_dump`.
- El host empieza a contar en `DIVAEX_PROF_AT=<ms>` y vuelca el resultado al final con `DIVAEX_DUMP=1`.

**Hallazgos sobre la pantalla negra tras NEW GAME**
- Casi todas las funciones activas son las mismas que en el título: el bucle del motor Alchemy, la GE y el audio de CRI.
- Aparece una función **nueva**, `0x08B33004`, unas 3900 llamadas/s. Es un auxiliar de estado gráfico que compara 4 parámetros con valores en caché en `0x08D35C50..5C5C`, como un viewport o un scissor. El juego **dibuja** cada frame, seguramente un fundido a negro que no termina.
- **Cero lecturas de archivo después del arranque**: `sceIoRead` = 69 y `sceIoOpen` = 15, todas al iniciar; ni `ReadAsync` ni streaming. NEW GAME no pide ningún recurso.
- `sceKernelWaitSemaCB` (33 779 llamadas) solo aparece durante la carga inicial.
- El audio sale con normalidad: unas 170 llamadas/s a `sceAudioOutputPannedBlocking`.
- El EBOOT contiene `ms0:/PSP/SAVEDATA/NPJH50465INSTALL/DATA1.DNS` (y `ULJM07777INSTALL`): la ruta de los datos instalados. Hay que comprobar si NEW GAME los necesita.

**Siguiente**
1. Pantalla negra tras NEW GAME:
   - En Ghidra, buscar quién llama a `0x08B33004` y la lógica que decide cuándo termina el fundido.
   - Probar a crear los datos instalados (`ms0:/PSP/SAVEDATA/NPJH50465INSTALL/`), copiando `INSDIR/DATA1.DNS`, por si NEW GAME los requiere.
   - Revisar el ritmo de vblank (unos 220/s contra 60) y el reloj (`GetSystemTimeWide`).
2. Escuchar el audio con `-Sound`.
3. Ritmo: hay unos 220 vblanks/s contados contra 60 esperados. Revisarlo.
2. Primer `emit` a `build/generated/` y un host mínimo que cargue el módulo.
3. Stubs para los 42 NIDs que faltan, delegando los triviales (scePower, sceRtc) a Command Code.
4. Documentar el formato `.dsc` de extend (`docs/formats/dsc.md`).

## 2026-12-09: SDL3 dentro del paquete de Linux, y arreglos de la auditoría

- **Por qué:** un usuario aceptó probar la versión de Linux en CachyOS y en SteamOS (Steam Deck). En SteamOS el sistema es de solo lectura, y Ubuntu 24.04 y Debian 12 no traen SDL3 (comprobado en Docker), así que ahí `prepare` se detenía con «falta SDL3».
- **`scripts/linux-sdl3.sh`:** compila SDL 3.4.18 (la misma versión que la `SDL3.dll` de Windows) en un contenedor `ubuntu:22.04`. Comprueba su SHA256 `9c75cf16…34a3` y deja `tools/linux-sdl3/libSDL3.so.0` (3,7 MB, solo necesita `libc` y `libm`, glibc 2.34). X11, Wayland y el audio los abre SDL al vuelo. `package.ps1` la mete en `sdk/lib/` y su licencia en `licencias/`.
- **`divaex`:** usa la SDL3 del sistema si la hay. Si no, copia la del paquete a `build/game/`, donde el juego la encuentra por `LD_LIBRARY_PATH`, como a FFmpeg. Enlaza con `-Wl,--allow-shlib-undefined`, porque Zig apunta a glibc 2.31 y la SDL3 pide funciones de la 2.34. Esas funciones las resuelve el sistema al arrancar.
- **Probado en Docker con Ubuntu 24.04 limpio, sin SDL3:** `prepare` completo («SDL3: el sistema no la trae; se usa la del paquete»). `ldd` encuentra `build/game/libSDL3.so.0`, y con Xvfb el juego arranca (`module_start` 0, GL 4.5 llvmpipe).
- **Requisito nuevo:** glibc 2.34 o posterior (Ubuntu 22.04, Debian 12, Fedora 35 y posteriores). Lo dice el LEEME.
- **Auditoría (commit `488b447`):**
  - el id de una traducción instalada ya no admite puntos («...xdelta» daba `game\lang\..` y al fallar se borraba `game\`);
  - JUGAR no abre un segundo juego;
  - `divaex` compila sin `-mcpu=native`. Es el mismo tipo de cierre que el issue #1 en Windows.
- **El repositorio es público** desde el 2026-12-02. El aviso de Linux pide abrir un issue con los registros.

## 2026-12-09: pantalla ancha, «ITEM» en su sitio (parche 0027)

- **El fallo:** en la lista de canciones, con pantalla ancha, todo el panel de la derecha se iba al borde menos las rayas (la de «ITEM» y la de encima de la puntuación). Así «ITEM» quedaba a la derecha de sus rayas, cuando en la PSP va a la izquierda.
- **Cómo se encontró:** con `DIVAEX_TRACE_MS=<ms>` (nuevo en `src/host/main.c`), el renderizador GL anota cada dibujo de un frame: caja, `w`, hoja y coordenadas de textura (`psp_render_gl_trace_frame`). `PSPRECOMP_TRACE_GE` no servía, porque compara con un número de vblank exacto y el contador salta de dos en dos o más.
  - En la PSP, «ITEM» va en x 302–330 y sus rayas en 330–432 (hoja `09280400`, 512×256, filas 244–256 contadas desde abajo, es decir, 0–12 desde arriba).
- **Causa:** `place_flat_piece` deja en su sitio lo que esté en las filas 0–17, 57–71 y 77–92 de cualquier hoja de 512×256. Es la hoja del combo del primer DIVA, que tiene que seguir a las notas. Las rayas de Extend caían ahí.
- **Arreglo (`0027`):** esa regla solo vale con `g_song_frames > 0`, como la del combo de 256×128. Dentro de las canciones no cambia nada.
- **Comprobado:** con una ventana de 21:9 y una partida nueva hasta la lista de canciones, «ITEM — — — — —» queda como en la PSP y las rayas de arriba van con la puntuación. Los 27 parches aplicados sobre `4dd4242` dan el mismo árbol que el fork.
- **Visto de paso:** en los avisos de la primera partida (traspaso de datos, autoguardado) la barra del título de arriba no llega al borde derecho de la ventana. Pendiente para G3.
- **Sin comprobar:** la pantalla de resultados. Si mostrara algo de esa hoja y en esas filas fuera de `g_song_frames`, ahora se movería con su lado de la pantalla.

## 2026-12-09: actualizaciones más seguras (auditoría 2, 3 y 6)

- **Versiones de prueba (6):** `version_cmp` pasa a `src/launcher/version.h` y tiene prueba (`test_version`, en ctest). Con los mismos números, una versión con sufijo es anterior: quien tenga `0.9-prueba` recibe el aviso de `v0.9`, y quien tenga `0.9` no lo recibe de una de prueba. Antes las dos eran iguales.
- **Cabeceras del runtime (2):** si una actualización cambia `sdk/include/psprecomp`, el C generado se compila entero otra vez (en Windows solo en el paquete; fuera de él lo hace CMake). La huella va en `build/game/sdk_inc.txt`. Sin ese archivo (paquetes hasta 0.9) no se recompila, porque hasta ahí las cabeceras no cambiaron. Las cabeceras también cuentan en `sdk.txt`, así que fuerzan un nuevo enlace.
- **Objetos viejos (3):**
  - **Windows:** el actualizador borra `sdk\` antes de copiar el nuevo, porque viene entero en el zip.
  - **Linux:** el host va en `sdk/lib/libhost.a`. Si alguien descomprime el paquete nuevo encima del viejo, los `.o` sueltos de `sdk/host` ya no se enlazan.

## 2026-12-09: auditoría 7 y 8 (prueba de xdelta, settings.ini a salvo)

- **`settings.ini` (8):** se escribe en `settings.ini.tmp` y luego reemplaza al anterior (`MoveFileExA` en Windows, `rename` en Linux). Si se llena el disco o se cierra el programa a medias, queda el archivo anterior entero en vez de uno cortado que vuelve a los valores por defecto.
- **xdelta (7):** la verificación de parches pasa de `launcher.c` a `src/launcher/xdelta.c` y tiene prueba (`test_xdelta`, en ctest; solo Windows). Usa parches VCDIFF hechos a mano con tres ventanas y comprueba:
  - todo cuadra;
  - una ventana con otros bytes, y que se marca solo su tramo;
  - un resultado cortado;
  - un archivo que no es un parche.
- **Fallo encontrado de paso:** las pruebas se compilan en Release con `-DNDEBUG`, así que sus `assert` no comprobaban nada. Eso incluía `test_version` del commit anterior. Ahora `test_version` y `test_xdelta` hacen `#undef NDEBUG`. Comprobado con una prueba rota a propósito: falla aunque se compile con `-DNDEBUG`. Las otras pruebas (`test_dlc`, `test_lang`, `test_font`, `test_png`, `test_ttf`) no usan `assert`.

## 2026-12-09: ensayo de la 0.9 (actualizar desde la v0.8 e instalación limpia)

- **Actualizar desde la v0.8 real** (el zip del Release, SHA256 `76bb9cc9…ab98`):
  - La v0.8 se preparó con la ISO en una carpeta aparte y luego se le pusieron opciones propias (volumen 37, español) y una partida de prueba.
  - Su launcher (`--update-install`, con `DIVAEX_UPDATE_API` hacia un servidor local que sirve el zip 0.9 y su huella) descargó, comprobó la huella e instaló la 0.9.
  - **Se conservan:** opciones y partida. El launcher nuevo ya no ve nada más nuevo (`--update-check` → 2). `--relink` volvió a enlazar con el runtime nuevo.
  - El juego actualizado arrancó en español con volumen 37 (`module_start` 0).
- **Instalación limpia de la 0.9:** `--prepare` con la ISO funciona (descarga Zig, compila y deja los idiomas incluidos). Deja `sdk_inc.txt`.
- **Fallo encontrado (ya en la v0.8 y antes):** instalar una traducción `.xdelta` desde un paquete fallaba siempre con «falta xdelta3». El paquete lo trae en `bin\xdelta3.exe` y el launcher lo buscaba solo en `tools\xdelta3\...`, que existe en la carpeta de desarrollo. Ahora en modo paquete usa `bin\`.
  - **Comprobado:** el parche español 3.01 con la ISO de PSN da lo mismo que en la prueba original. 7 ventanas no cuadran, todas en la zona del sistema, y el instalador se niega por el EBOOT dañado. La verificación movida a `xdelta.c` se comporta igual.
  - **Sin repetir:** la vía de la ISO traducida completa, porque aquí no está el archivo `.iso` español.
- **Revisión del launcher (capturas con `--shot`):** inicio, foco en el volumen, registro, controles y DLC se ven bien.
- **Fallo encontrado (desde `fbe5b96`, no está en la v0.8):** con Texturas, Anisotrópico y Pantalla ancha la pantalla llegó a 20 controles, justo el tamaño de `g_w`. El botón «Actualizar a…» era el 21 y escribía fuera del array, así que el launcher 0.9 se habría cerrado al abrirse en cuanto saliera una versión más nueva. Lo descubrió `--shot … actualizar`, que se cerraba con un acceso inválido. Ahora `g_w` tiene 32 sitios y `add_widget` ignora uno de más. La v0.8 tiene 18 controles con el botón, así que sí puede avisar de la 0.9.

## 2026-12-09: pantalla ancha en menús y DIVA Room (G3, parche 0028)

- **Revisados en 21:9** (copia de una partida, `DIVAEX_AUTO`): título, aviso de autoguardado, menú principal, juego rítmico, lista de canciones, DIVA Room, habitación de Miku, diálogos de confirmación y de partida nueva, pantallas de carga.
- **Barra de los avisos:** detrás del aviso de autoguardado el juego dibuja una imagen que ocupa toda la pantalla, sin alfa todavía (aparecerá con un fundido). El renderizador la tomaba por el fondo de la pantalla y dejaba todo en 16:9: la barra no llegaba a los bordes y «○:確認» no iba a la derecha. Ahora una imagen así, invisible, no cuenta.
- **«GAME DATA INSTALL»** del título empieza en el borde izquierdo, pero su centro pasa de `BOTTOM_LEFT_END`, así que iba a la derecha, encima del copyright. Ahora lo que empieza en el borde izquierdo abajo se queda a la izquierda, como en la PSP (comprobado con la pantalla ancha apagada).
- **Se quedan como estaban:** las pantallas con un fondo de imagen entera (diálogos de partida nueva, cargas) siguen en 16:9 con los lados difuminados; ya era así antes del cambio. El destello blanco al entrar en la habitación de Miku también sale sin pantalla ancha: es del juego.
- **`DIVAEX_TRACE_MS`** acepta varios momentos separados por comas, y cada traza abarca dos *flips*, porque el título se dibuja en dos.

## 2026-12-09: más de 60 FPS en las canciones (C3, prototipo `DIVAEX_HZ`)

- **Origen:** en el issue 2 un usuario contó que con Tab (avance rápido) ve 144 FPS en las canciones sin que cambie el ritmo. **Comprobado:** con el turbo la canción va a su velocidad (mismas notas en los mismos segundos y se pierde a la vez) y el juego dibuja 240 imágenes por segundo. Las canciones siguen el reloj real; los menús, los logos y las cargas, los fotogramas.
- **Prototipo:** `DIVAEX_HZ=<n>` (solo con 60 FPS) sube el refresco a n Hz mientras suena una canción. La canción se reconoce por el juicio de notas llamado desde `0x08902F0C` (dirección de retorno `0x08902F14`). El mismo juicio sigue corriendo al perder y en los resultados, pero desde `0x08902564`; la primera versión contaba las dos llamadas y los resultados contaban 2,4 veces más rápido.
- **Medido a 144 Hz** (*ねこみみスイッチ* NORMAL, sin pulsar): 144 imágenes por segundo en la canción, notas en su sitio, vuelve a 59,94 al pausar (el juicio no se llama en la pausa) y al perder.
- **Dato de paso:** en Extend nadie llama a `psp_render_gl_song_frame`, así que `g_song_frames` del renderizador siempre vale 0. Las reglas de pantalla ancha "solo en una canción" del port del primer DIVA nunca se aplican aquí.
- **Falta:** el juicio jugando de verdad, acabar una canción, el Chance Time y la opción en el launcher con la frecuencia del monitor.

## 2026-12-12: FPS del monitor en las canciones (C3, opción)

- **`60fps = 2`** en `settings.ini` (`DIVAEX_60FPS=2` en las pruebas): 60 FPS en los menús y, al empezar cada canción, los Hz del monitor que tiene la ventana. Windows los lee con `EnumDisplaySettings`; Linux, con `SDL_GetCurrentDisplayMode`. Un monitor de 60 Hz no cambia nada. `DIVAEX_HZ` sigue fijando un valor para las pruebas.
- **Launcher:** un selector «FPS» sustituye al interruptor «60 FPS»: «30 (como la PSP)», «60» y «60 · 144 en canciones» (los Hz de su monitor; solo con más de 60 Hz). Primero fue un tercer paso del mismo interruptor, pero marcar varias veces la misma casilla confundía. Para que quepa, las filas del panel pasan de 36 a 34 px y el panel crece 16 px.
- **Compatibilidad:** un juego o launcher anterior lee `60fps = 2` como 60 FPS.
- **Probado** en un monitor de 144 Hz, con VSync y el contador: 144 en la canción, 60 en la selección y al perder; ~144 imágenes por segundo. `ctest` pasa (7 pruebas) y la versión de Linux compila. El usuario lo probó jugando *ねこみみスイッチ*: marca 144 y se nota.

## 2026-12-12: «¿Qué hay de nuevo?» en el launcher

- **Qué hace:** la primera vez que se abre una versión nueva del launcher, aparece en la barra de arriba un botón turquesa «¿Qué hay de nuevo?» («What's new?»). Lleva a la página de esa versión en GitHub (`releases/tag/v<versión>`). Se va solo a los 30 segundos (no mientras el ratón esté encima) o al pulsarlo. Si también hay una actualización pendiente, va a la izquierda de «Actualizar a…».
- **Cómo sabe que es nueva:** `game\data\launcher\version.txt` guarda la última versión abierta. Si no existe (la primera versión que lo trae), cuenta como actualización solo si el juego ya estaba preparado; en una instalación nueva no sale. La carpeta de desarrollo (`dev`) no lo usa.
- **Probado** con `--shot … novedades` y `novedades-actualizar`. La decisión por `version.txt` solo actúa en un paquete, así que no se ha probado aún con uno real.

## 2026-12-12: portugués de Brasil (pt-BR)

- **Tablas:** `lang/pt-BR.txt` (las 2595 direcciones de `lang/en.txt`, `nombre = Português (Brasil)`) y `lang/pt-BR_imagenes.txt` (las 251 líneas del español, con PONTOS, CONQUISTA, PERSONAGEM PADRÃO…; los textos alineados a la derecha o centrados con su x recalculada). Glosario con columna pt-BR.
- **Cómo se tradujo:** desde el japonés y el inglés, con el español de guía, por lotes de 100 con Command Code (`qwen3.7-plus`). Claude revisó la salida: 12 frases no cabían, llevaban `%` suelto (riesgo de formato de `printf`: se usa `％`) o vinieron cortadas, y se corrigieron a mano. Ojo: `docs/plan.md` (B3) decía que la traducción no se delega porque envía texto del juego fuera del equipo; aquí sí se envió (frases sueltas de interfaz, a un modelo de pago).
- **Fuente:** 14 letras nuevas en `lang/letras.txt` (B6–C3: à â ê ô ã õ ç À Â Ê Ô Ã Õ Ç). `src/lang/font.c` añade el acento grave y el circunflejo dibujados, la tilde sobre vocales y la cedilla, pegada bajo la última fila de cuerpo (la letra sube si no cabe). Revisado ampliado en font01 y font12dot_01. Como cambia `letras.txt`, el español y el inglés se rehacen solos al pulsar JUGAR.
- **Launcher:** el idioma se descubre solo (`lang\*.txt`), así que `--prepare` ya lo arma. La primera vez, Windows en portugués elige pt-BR (en Linux, `LANG=pt*`); `divaex lang pt-BR` y `idioma = pt-BR` en `settings.ini` funcionan sin cambios en el host.
- **Probado:** `--lang-build pt-BR` (2595 frases, 30 letras, 68 imágenes, sin avisos) y el juego con `DIVAEX_AUTO` sobre una copia de la partida: aviso de autoguardado, título, Jogo de Ritmo, Jogo Livre y selección de canción en portugués, con «Não», «Padrão» y «mídia» bien dibujadas. `ctest` pasa. Falta la revisión pantalla por pantalla (B3.7) y compilar `divaex` en Linux.

## 2026-12-12: el launcher en japonés y en portugués

- **Qué cambia:** la interfaz del launcher sigue al idioma elegido para el juego: el japonés original la pone en japonés; el español, el inglés y el portugués de Brasil, en el suyo. Con una traducción de terceros se usa el idioma de Windows (y si no es ninguno de los cuatro, inglés). Antes solo había español e inglés.
- **Dónde:** las tablas pasan de `launcher.c` a `src/launcher/ui_textos.h` (inglés) más `ui_ja.inc` y `ui_pt.inc`. Las 196 frases se tradujeron con Command Code (`qwen3.7-plus`) y se revisaron a mano. Si a un idioma le falta una frase, sale en inglés.
- **Test nuevo `ui` (ctest):** comprueba que cada traducción conserva los `%s`, `%d`… y los saltos de línea de su clave (uno de más rompería el `printf`), y que el japonés y el portugués traducen todas las claves.
- **Revisado con capturas** de la pantalla principal y del panel de controles en los dos idiomas nuevos. «Tela de carregamento aleatória» no cabía y se acortó a «Carregamento aleatório».

## 2026-12-12: paquete 0.10

- **Arreglo antes de publicar:** al abrir el launcher (con el juego preparado), los idiomas incluidos que falten o hayan cambiado se rehacen en segundo plano (`langs_thread`). Antes solo se rehacían al pulsar JUGAR, así que quien actualizara de la 0.9 no veía «Português (Brasil)» en «Idioma» hasta jugar una vez.
- **Probado desde cero con el paquete 0.10:** `--prepare` con la ISO tardó 215 s y armó en, es-MX y pt-BR (2595 frases cada uno, fuente con 30 letras nuevas).
- **Actualización simulada de 0.9 a 0.10** (sin `game\lang\pt-BR` ni `version.txt`, con el launcher nuevo): al abrirlo, pt-BR se armó solo en unos segundos y `version.txt` quedó en `0.10`, así que se muestra «¿Qué hay de nuevo?».

## 2026-12-12: 0.10.1, arreglos al actualizar una carpeta sin juego preparado

- **Lo vio el usuario** al actualizar de 0.9 a 0.10 una carpeta que nunca preparó el juego: no salió «¿Qué hay de nuevo?», la interfaz quedó en japonés y en «Idioma» solo estaba el japonés.
- **Causas y arreglos:**
  - **Novedades:** sin `version.txt` solo contaba como actualización con el juego preparado. Ahora también cuenta si ya había `settings.ini`.
  - **Interfaz en japonés:** `idioma` vacío significa «japonés elegido» solo con el juego preparado. Sin preparar, el launcher usa el idioma de Windows (lo que antes hacía «Preparar juego» la primera vez, que se quita para respetar una elección hecha antes).
  - **«Idioma»:** también lista los idiomas incluidos aún sin armar (`lang\*.txt`, con su «nombre =»). «Preparar juego» o JUGAR los arman.
- **Probado** con una copia de esa carpeta y el paquete 0.10.1: aparece «¿QUÉ HAY DE NUEVO?», la interfaz sale en español y se puede elegir «Português (Brasil)» antes de preparar.
- **Confirmado por el usuario (2026-12-12):** actualizó su carpeta real de 0.10 a 0.10.1 desde el launcher y todo salió bien (novedades, interfaz en español, idiomas elegibles).

## 2026-12-12: C3 probado con autoplay

- **`DIVAEX_AUTOPLAY=1` (solo pruebas, `src/host/main.c`):** dentro del juicio de notas (`0x089BC2DC`, a0 = objeto de la partida) pulsa cada nota a su tiempo. Lo que se averiguó con Ghidra (`build/ghidra/juicio.c`):
  - `*(a0+0x84)` es la nota actual (un anillo de 5); su `+0xEB0` es el tipo (0-3 normal, 4-7 doble: botón y flecha, máscaras `0x44/0x88/0x110/0x220` en `0x08C0585A`), `+0xE30` el botón (6 △, 7 ○, 8 ×, 9 □) y `+0xE48` los segundos que faltan.
  - `a0+0xDE70` vale 0,13: la ventana del juicio, no el reloj.
  - La pulsación llega al juego en el fotograma siguiente, así que se pulsa cuando falta menos de un fotograma, con uno suelto entre notas.
- **Resultados con *ねこみみスイッチ* NORMAL:**
  - **60 FPS:** PERFECT, 440 COOL, Chance Time 130 000.
  - **144 Hz:** PERFECT, 437 COOL y 3 FINE, el mismo Chance Time, 144 vblanks/s en la canción y vuelta a 59,94 al acabar (los resultados cuentan a velocidad normal). Los FINE caen junto a dos tirones de la PC.
- **Arreglo:** con un tirón, el juicio dejaba de llamarse más de 200 ms y el refresco bajaba a 59,94 durante 0,14 s. `SONG_GONE_MS` pasa a 500.

## 2026-12-12: exploración de Android

- Informe completo en `docs/android.md`.
- **Compila para arm64:** con `cmake/zig-arm64.cmake` (Zig, `aarch64-linux-gnu`), 444 de 444 objetos sin errores, incluido el C del juego. `CMakeLists.txt` ya no pide `-mcpu=x86_64_v2` en `aarch64`.
- **Sin NDK en el PC:** `zcc -target aarch64-linux-android -shared -nostdlib` enlaza los 371 objetos del juego en un `libdivagame.so` de AArch64 (66 MB) en 4 s. Falta ver que Android lo cargue.
- **Renderizador:** para OpenGL ES 3 cambian los shaders (`300 es`), el contexto, `GL_BGRA` (2 sitios), `GL_DEPTH_CLAMP` (imitarlo en el shader, lo único delicado), `glClearDepth` y `gl_PointSize`.

## 2026-12-12 (tarde): Android sin teléfono, An2 y An5

- **An2 (parche `0029`):** `render_gl.c` y `window.c` compilan para OpenGL ES 3.0 con `PSPRECOMP_GLES`. El depth clamp se hace en el shader (`gl_FragDepth`), y con `PSPRECOMP_GL_DEPTH_EMU=1` se prueba en el PC: una canción con autoplay se ve igual con y sin él.
- **An5:** `diva_launcher.exe --export-android <carpeta>` compila el juego para arm64 (373 archivos, 3,5 min) y junta `lib/libdivagame.so`, los datos, los idiomas y las partidas.
  - El `.so` solo pide 50 símbolos `psp_*` (nada de la biblioteca de C) y apunta a `libdivart.so`, el runtime de la APK.
  - El bucle de compilación del launcher pasó a `compile_dir()`, compartido con `compile_game()`.
- **Linux:** `divaex export-android <carpeta>` hace lo mismo (comparte `compile_dir()` con `compile_game()`). Compila, pero falta probarlo en un paquete preparado.
- **Renderizador Direct3D 11:** lo empezó una sesión aparte en un worktree del fork (rama `d3d11`, `refs/psprecomp-d3d`).

## 2026-12-12 (noche): los idiomas ya no duplican el juego (issue 4)

- **Queja:** «the iso duplicates of every language (sizing 8GB in total)».
- **Causa:** el disco de cada idioma (`game\lang\<código>\disc`) tenía los 28 archivos de `game\jp` como enlaces duros (`link_tree`).
  - **En NTFS no ocupaban:** en este PC los tres idiomas incluidos suman 63 MB reales.
  - **El Explorador sí los cuenta:** suma cada enlace como un archivo entero, unos 1,75 GB por idioma. Con `game\jp`, 1,7 + 3 × 1,75 ≈ 7 GB, y con `build\` se llega a los 8 GB del usuario.
  - **En exFAT o FAT32 sí ocupaban:** si `CreateHardLinkW` fallaba, se copiaba el archivo sin avisar. Es lo normal en un disco externo o una tarjeta SD. Simulado en una copia de prueba: pt-BR pasó a ocupar 1,73 GB reales.
- **Arreglo:** ya no se enlaza nada.
  - **Host (`src/host/main.c`):** si el disco que recibe es `game\lang\<código>\disc`, usa `game\jp` como disco. Encima pone lo del idioma:
    - el parche `X.divaex` del idioma, sobre la `X` de `game\jp`;
    - o el archivo `X` del idioma, si lo trae (traducciones de terceros, con `overlay_open_at(path, NULL)`).
  - **La línea de órdenes no cambia:** el launcher, `divaex` y Android siguen pasando lo mismo.
  - **Launcher y `divaex`:** `build_lang` e `install_lang` ya no llaman a `link_tree`, que solo queda para `export-android`.
  - **Limpieza al actualizar:** `prune_langs()` corre al empezar `build_builtin_langs`, es decir, al abrir el launcher, al jugar y al preparar. Borra del disco de cada idioma lo que sea igual a su archivo de `game\jp` (el mismo archivo o los mismos bytes) y las carpetas que quedan vacías. Lo traducido se queda. Escribe en el registro cuántos archivos borró y cuántos MB liberó.
- **Prueba:**
  - **Preparación:** en una copia del paquete 0.10.2 (`build\test_espacio`), con los enlaces de pt-BR cambiados por copias, el launcher nuevo con `--prepare` dejó cada idioma en 18–22 MB y liberó 1729 MB en pt-BR. El Explorador ahora cuenta igual.
  - **Juego:** en español con autoplay (ねこみみスイッチ), 300 s sin errores. Se ven textos con acentos y todo COOL. `PSPRECOMP_TRACE_IO` muestra los CPK leídos de `game\jp` y `Diva2ExData.cpk` servido con el parche.
  - **Terceros:** Spanish v3 con solo sus 7 archivos propios (504 MB) arranca con sus textos.

## 2026-12-12 (noche): Direct3D 11 con toda la lógica de OpenGL (parche `0030`)

- **Capa común:** todas las llamadas de `render_gl.c` a OpenGL pasan ahora por una tabla de funciones (`gpu_api.h`, ~65 funciones). Con OpenGL son las de siempre; con Direct3D 11 son las de `gpu_d3d11.c`, que hace lo mismo con el significado de GL (filas desde abajo, profundidad -1..1, color plano del último vértice, `glClear` y `glBlitFramebuffer` con tijera y máscara).
- **Resultado:** `DIVAEX_RENDERER=d3d11` dibuja todo lo que dibuja GL: lienzo ancho, pie de pantalla, notas, texturas de archivos y de idioma, copias de pantalla, desenfoque. Sustituye al backend independiente de la sesión de D3D11, al que le faltaba todo eso.
- **Sin dependencias nuevas:** se compila siempre en Windows y carga `d3d11.dll` y `d3dcompiler_47.dll` solo al elegirlo.
- **Prueba (`c3.ps1`, pantalla ancha, autoplay):** aviso y pantalla de datos idénticos píxel a píxel a GL; título, menú con Miku en 3D, selección y ねこみみスイッチ iguales salvo el instante capturado. La capa de depuración de Direct3D no dio mensajes. Falta probar un idioma, el contador de FPS, los mensajes en pantalla y el rendimiento.
- **Detalle en `docs/render_d3d_vulkan.md`.**

## 2026-12-12 (noche): sin `.pdb` y prueba de la actualización a 0.10.3

- **Sin `diva_extend.pdb`:** el launcher enlaza el juego con `-s` y borra el `.pdb` de versiones anteriores. Eran 155 MB de símbolos que el jugador no usa (solo los lee el perfilador de desarrollo, `sampler.c`). El exe ocupa lo mismo (52 MB).
- **Prueba de la actualización como la haría un jugador:**
  - **Estado de partida:** la copia `build\test_espacio` con el zip de la 0.10.2 encima, los idiomas con todo `game\jp` (enlaces duros en en y es-MX, copias en pt-BR como en exFAT) y el `.pdb`.
  - **Actualización:** con un servidor local (`DIVAEX_UPDATE_API`) y el paquete 0.10.3, `--update-check` y `--update-install` dan 0.
  - **Primer JUGAR (`--relink` y `--lang-update`):** el runtime cambió de cabeceras, así que compila los 373 archivos otra vez (unos minutos). Después, sin `.pdb`, y cada idioma pasa de 29 archivos a 1 (19–22 MB). Se liberaron 1,96 GB reales.
  - **Partida en español con el exe reenlazado:** 100 s con autoplay, de los menús a ねこみみスイッチ, sin errores. Los textos salen con acentos.

## 2026-12-14: Direct3D 11 como opción del launcher (beta)

- **Opción:** «Gráficos» da la vuelta entre OpenGL 3.3, Direct3D 11 (beta) y software. En `settings.ini`, `renderizador = gl|d3d11|software` (nuevo campo `d3d11` en `settings.h`). Texturas, anisotrópico y pantalla ancha valen para los dos renderizadores de GPU.
- **Si Direct3D 11 no arranca** (sin dispositivo o sin `d3dcompiler_47.dll`), el juego dibuja con OpenGL (parche `0031`).
- **Medida de tirones:** con `PSPRECOMP_TEX_STATS=1`, las líneas `[frames]` dan el peor tiempo entre imágenes y cuántas pasan de 25 y 50 ms.
- **Rendimiento (2 + 2 ejecuciones de `bench.ps1`):** mismos FPS; el controlador gasta 1,4–2,1 % con D3D11 frente a 4,2–5,6 % con GL, y el hilo del GE 13,7–15 % frente a 12,5 %. RAM 156 frente a 182 MB. Los tirones no cambian: casi ninguno en la canción y unos 40–50 en las cargas con los dos.
- **Pruebas con D3D11:** partida nueva en español con pantalla ancha, contador de FPS, la ventana cambiada de tamaño dos veces y el mensaje «Partida guardada»: igual que con GL. El launcher dibuja «Direct3D 11 (beta)» con `renderizador = d3d11`.
- **Detalle:** `docs/render_d3d_vulkan.md`.

## 2026-12-14: An1, el juego arranca en un teléfono Android

- **Redmi Note 12 (Android 15, Mali-G57, OpenGL ES 3.2):** la APK carga `libdivagame.so` (exportada por el launcher del PC), crea el contexto ES y llega al aviso de autoguardado a 43–58 FPS, apaisado.
- **Piezas:** SDL3 3.4.18 compilado con el NDK, `libdivart.so` (runtime y host; parche `0032` para la compilación de Android), `src/android/` (manifiesto y `DivaActivity`) y `scripts/android-apk.ps1` (APK sin Gradle).
- **Detalle, y cómo copiar los datos al teléfono:** `docs/android.md`.

## 2026-12-14: An4, controles táctiles en Android

- Cruceta, △○×□, L, R, Select y Start en pantalla, semitransparentes y encendidos al tocarlos; varios dedos a la vez (parche `0033`, `src/touch.c` del fork).
- Probado en el teléfono: con ○ se pasa al título. Dibujarlos no cambia los FPS (A/B). La pantalla de título va a ~30 FPS en ese teléfono: queda para An6.

## 2026-12-14: An6, la canción a 60 FPS en el teléfono

- De 5–13 a **59,8 FPS** en «ねこみみスイッチ» (Helio G96, Mali-G57, escala 2). Dos cambios: en OpenGL ES los vértices van a almacenamiento nuevo en cada dibujo (Mali copiaba los 4 MB del búfer en cada escritura; parche `0034`), y el juego se queda en los núcleos rápidos del teléfono.
- `scripts\bench-android.ps1` mide en el teléfono como `bench.ps1` en el PC; `env.txt` pasa las variables de prueba. Detalle en `docs/android.md`.

## 2026-12-14: An3, la carpeta del juego, los ajustes y salir de la app en Android

- **La carpeta:** el juego exportado va en `DivaExtendRecomp` de la memoria del teléfono; la app pide «Acceso a todos los archivos» y, sin el juego, avisa. El registro queda en esa carpeta.
- **Idioma y ajustes** de `settings.ini`: probado en español (es-MX). En Android siempre en pantalla completa y con escala 3 como máximo (escala 4 da 49 FPS en la canción; escala 3, 60).
- **La exportación** limpia antes los idiomas: en el teléfono eran copias enteras del disco, 1,8 GB cada uno; ahora 19–22 MB.
- **Salir y volver:** el GE suelta el contexto GL y espera mientras la app está en segundo plano; al volver toma la superficie nueva (parche `0035`). Imagen, sonido y controles vuelven.
- **Falta:** los videos (FFmpeg para Android; el de demostración se ve negro) y el botón «atrás». Ver `docs/android.md`.

## 2026-12-14: control, FPS y videos en Android

- Con un control (Switch Pro por Bluetooth) los botones táctiles se esconden; vuelven al tocar la pantalla.
- El registro anota los FPS cada 10 s. En 10 min de partida: 59,2 de media, con 2–5 cuadros dobles cada 10 s (pequeños tirones; probablemente el reloj de 59,94 Hz contra la pantalla de 60 Hz; pendiente).
- Los videos ya se ven en Android: FFmpeg 8.1.3 compilado para arm64 (`scripts/ffmpeg-android.sh`), 3,3 MB en la APK.

## 2026-12-14: el reloj del juego, al ritmo de la pantalla en Android

- Los vblanks del juego siguen ahora los refrescos de la pantalla (Choreographer de Android, parche `0037`). En la misma canción: 59,2 → 59,8 FPS, y 69 → 47 imágenes dobles.
- Los tirones que quedan son del propio juego, que pierde imágenes en los momentos pesados: falta optimizar (An6).
- `bench-android.ps1` vuelve a medir de verdad: estaba roto desde que el juego se movió a `DivaExtendRecomp`.

## 2026-12-16: una ISO traducida en «Preparar juego»

- **El aviso:** un jugador probó «Preparar juego» con la ISO inglesa de fans (English v2.0 rev3) y el launcher la rechazó: «esta ISO no es NPJH50465 v1.01». Tiene el mismo Title ID, pero el SHA1 es otro, y el port solo recompila el EBOOT japonés original: una ISO traducida no sirve de base.
- **Arreglo:** cuando el SHA1 no cuadra, el registro explica en líneas cortas (el registro corta cada línea a 332 px) qué hacer con una ISO traducida o modificada: preparar con la japonesa original y después arrastrar la traducida a la ventana, que la instala como idioma (`lang_thread`, como la española 3.0). También recuerda que el inglés, el español y el portugués ya vienen incluidos. En las cuatro lenguas de la interfaz. `divaex` (Linux) da el mismo consejo, sin lo de arrastrar: allí aún no se instalan traducciones de terceros.
- **Probado con los archivos del usuario** (fuera de git, en `Hatsune Miku - Project Diva Extend English/`):
  - **La ISO «ENG» que trajo no está traducida:** es la japonesa «BAHAMUT» (MD5 `4560397f…`, SHA1 `02DE8C0E…`). Mismos CPK, y su EBOOT (cifrado, `~PSP`) descifrado con `prxdec` es idéntico al de PSN (`C140ECD7…`). Solo cambian `PARAM.SFO` (firmware 6.39), `OPNSSMP.BIN` y `UPDATE`. «Preparar juego» la rechaza y sale el aviso nuevo.
  - **Los parches** `PDEx_English_v2.0_rev3.xdelta` y la variante `60fps` (Wyrdgirn) están hechos sobre esa BAHAMUT, y se aplican exactos. La ISO inglesa que sale (SHA1 `4FCA8A75…`) cambia el EBOOT (ELF sin cifrar), `Diva2ExData.cpk` y `Diva2ExStarting.cpk`, como la española 3.01.
  - **Arrastrada como idioma, se instala:** 5 archivos y su EBOOT reubicado. El juego arranca en inglés con `diva_extend.exe` (70 s en modo de prueba): pantalla de instalación y lista de canciones en inglés.
  - **Código cambiado:** las mismas 5 instrucciones que la española 3.01. La de `0x0891273C` ya la reproduce `SONG37_HOOK`; las cuatro `addiu a1` (el texto de «Módulo A») siguen pendientes (B0).
- **«Preparar juego» acepta también la BAHAMUT** (`BAHAMUT_SHA1` en `launcher.c` y `divaex.c`): así basta con la ISO de la que salen los parches de fans. Probado en una carpeta aparte hasta el paso 4: el EBOOT descifrado con `prxdec` da `C140ECD7…` y el `NPJH50465_EBOOT.reloc.elf` sale idéntico al de la ISO de PSN; lo que viene después solo depende de ese archivo. Sin probar con `pspdecrypt` (el del paquete), aunque el EBOOT usa el mismo tag `0xD91613F0`.
  - **Sin probar:** una canción entera, la variante `60fps` («solo emulador») y el `.ppf` de videos en inglés (el launcher no aplica `.ppf`; habría que aplicarlo a la ISO antes de arrastrarla).

## 2026-12-16: idiomas de fans más limpios y «Exportar registro»

- **La ISO base arrastrada como idioma** (la de PSN o la BAHAMUT) ya no se instala como una traducción falsa: el launcher la reconoce por su SHA1 y dice que se usa en «Elegir ISO» y «Preparar juego». Probado con las dos.
- **Los idiomas de fans ya no guardan archivos de sistema** que el juego no usa (`LANG_SKIP` en `launcher.c`: `PARAM.SFO`, iconos, `OPNSSMP.BIN`, `UMD_DATA.BIN`), ni el `EBOOT.BIN` cifrado una vez reubicado en `eboot.reloc.elf`. Al abrir el launcher, `prune_system()` los borra de los idiomas ya instalados: 505 → 498 MB cada uno. Una ISO que solo cambia esos archivos no cuenta como traducción.
- **Probado:** la ISO inglesa (BAHAMUT + `PDEx_English_v2.0_rev3.xdelta`) arrastrada se instala con solo sus dos CPK y su EBOOT reubicado, y el juego arranca en inglés. El `.xdelta` sobre la ISO de PSN sale con el EBOOT dañado (el parche es para la BAHAMUT) y el launcher no instala nada, como antes.
- **Pendiente:** los ~500 MB de cada idioma de fans son su `Diva2ExData.cpk` entero; se podría guardar solo lo que cambian dentro.
- **«Exportar registro»**, en el panel Registro: guarda en el Escritorio un `.txt` para adjuntar a un issue, con la versión, Windows, la gráfica, `settings.ini`, el registro del launcher y las dos últimas partidas (`run.txt` y `run.prev.txt`, de 256 KB como máximo cada uno). La carpeta del usuario sale como `%USERPROFILE%`. Al jugar, el `run.txt` anterior pasa a `run.prev.txt`. Modo de prueba: `diva_launcher --export-log`.
- **Visto al exportar para Android:** dos veces, unos procesos de `zig cc` se quedaron colgados sin CPU al salir (su `.o` ya estaba hecho, sacado de la caché de Zig) y el launcher esperaba para siempre. Pasa cuando casi todo sale de la caché. Sin investigar; también podría pasar al preparar en la PC de un usuario.

## 2026-12-16: «Preparar juego» con una ISO ya traducida

- **Pedido:** que un jugador con solo la ISO inglesa de fans pueda preparar el juego sin la japonesa.
- **Por qué se puede:** el EBOOT de la traducción inglesa v2.0 rev3 y el de la española 3.01, reubicados, tienen el mismo código que el japonés salvo 5 instrucciones: 4 `addiu a1, a1, 0x7430 → 0x73fa` (direcciones de texto, en `0x0887AC14`, `0x0887C120`, `0x0887D2A0` y `0x089C2DB0`) y la de `0x0891273C` (`SONG37_HOOK`). Ningún salto cambia, así que el C generado de su EBOOT es el japonés con esas 5 constantes. Lo demás que cambia son datos (textos) y los CPK.
- **El launcher** (`modded_iso()` en `launcher.c` y `divaex.c`), antes de tocar `game\jp`: si el SHA1 no es uno de los dos conocidos, busca `NPJH50465` en su `PARAM.SFO` y, si el EBOOT viene descifrado, lo reubica y compara el SHA256 del código (los 4 078 480 bytes desde `0x08804000`, con esas 5 palabras a cero) con el japonés (`CODE_SHA256`). Si cuadra, prepara con ella: usa su EBOOT tal cual (sin pspdecrypt) y vuelve a comprobar el código tras reubicarlo. Si no, error claro y `game\jp` queda como estaba.
- **Idiomas:** el nombre del archivo de la ISO queda en `game\data\launcher\base.txt` (Linux: `game/data/base.txt`) y sustituye a «Japonés (original)»; la interfaz sigue al idioma de Windows. Los idiomas incluidos no se arman y se borran: traducen el texto japonés y sobre el inglés salían a medias (1 734 de 2 595 frases). Al preparar otra vez con la japonesa, vuelven.
- **Probado en Windows** con una copia del paquete 0.10.4 y el launcher nuevo, en una carpeta aparte: prepara desde la ISO inglesa (dos veces; la segunda casi todo sale de la caché de Zig y no se colgó) y el juego sale entero en inglés durante 165 s (avisos, menús, lista de canciones, la canción y el resultado). Una ISO con una instrucción de código cambiada se rechaza sin tocar `game\jp`.
- **Probado en Linux** (WSL) hasta generar el C; sin compilar ni jugar, porque habría que bajar Zig para Linux. La prueba encontró que, con el EBOOT ya descifrado, `divaex` no bajaba Zig (lo hacía en el paso 3): ahora lo baja al compilar.
- **Sin probar:** la española 3.01 de principio a fin (solo su código, por el hash) y la variante `60fps` inglesa.
- **Encontrado de paso:** los valores por defecto de `settings.c` estaban corridos un campo desde que se añadió `d3d11` (0.10.4): una instalación nueva salía con Direct3D 11, escala 0 (que al leerla queda en 1), volumen 1 % y sin VSync. Arreglado con nombres de campo. Los `settings.ini` ya creados así se reparan al leerlos (`repair_0104()` en `settings.c`): se reconocen por `mostrar_fps = 100` (el launcher solo guarda 0 o 1), lo que aún tiene el valor del fallo vuelve al bueno (OpenGL, escala 2, ventana, suavizado, sin contador de FPS, volumen 100, VSync), lo que el jugador cambió después se queda, y se guarda. Prueba: `test_settings` (archivo roto, roto y luego editado, y sano).

## 2026-12-16: Zig desde sus espejos y el avance de las descargas

Un usuario de la 0.10.5 vio el launcher «atorado» más de 10 minutos en «descargando https://ziglang.org/…»: el sitio servía a ~0,24 MB/s (GitHub, a ~6 MB/s desde la misma conexión) y el registro no mostraba avance.

- **Espejos de Zig.** Zig pide a las herramientas automáticas bajar de sus espejos comunitarios (`https://ziglang.org/download/community-mirrors.txt`, con `?source=` en la URL). El launcher y divaex leen esa lista, prueban hasta 4 espejos al azar y dejan ziglang.org al final. La huella SHA256 fija hace igual de seguro cualquier espejo. Medidos 16 espejos: la mayoría entre 1 y 10 MB/s; dos no respondieron y uno dio error 500.
- **Un espejo lento se deja:** si tras 20 s va a menos de 150 KB/s se pasa al siguiente (Windows: `E_ABORT` desde `OnProgress`; Linux: `curl --speed-limit 150000 --speed-time 20`). ziglang.org, el último, nunca se corta. Un servidor que conecta pero no manda nada no se detecta en Windows (`OnProgress` no llega); `curl` sí lo corta.
- **Avance en el registro (Windows):** las descargas de 10 MB o más muestran «descargando... 40 % (38 de 95 MB)» cada 10 %, también la de las actualizaciones. En Linux ya lo mostraban `curl` y `wget`.
- Probado: preparación completa en Windows (Zig de `zig-mirror.tsimnet.eu`, 4 min 38 s en total) y en WSL (Zig de `zig.mirror.mschae23.de`). El paso a otro servidor tras un fallo no se probó con un fallo real.

## 2026-12-16: auditoría: ISO y parches de fans que no pueden escribir fuera, y una actualización que se deshace si falla

Desde la 0.10.5 el launcher acepta ISO de fans, que pueden venir dañadas o hechas a mala fe. Una auditoría de todo el repo encontró cuatro fallos graves:

- **Nombres de la ISO (launcher de Windows):** `iso_walk` e `iso_walk_changed` unían el nombre de cada entrada a la carpeta sin revisarlo. Una entrada `..\..\build\game\diva_extend.exe` reemplazaba el juego. Ahora `iso_name_ok` rechaza la ISO si un nombre está vacío, es `.` o `..`, o tiene `\`, `/` o `:`, como ya hacía divaex. `iso_walk` también rechaza un registro que no cabe en su directorio.
- **`prx_relocate`** (Windows y Linux, también con el EBOOT de una ISO de fans): cada tabla, segmento y reubicación se compara con el tamaño del archivo y de la imagen, con un tope de 64 MB por imagen, y se comprueba cada reserva de memoria. Un valor que no cabe hace que devuelva NULL. Las reubicaciones que se saltan quedan en 0 (antes, basura). La del EBOOT real no cambia: `scripts/check_reloc.ps1` sigue dando lo mismo que `prxreloc.py`.
- **`cpk.c`:** `utf_row` solo pasa valores que caben enteros en la tabla. `utf_str` exige que la cadena empiece y termine dentro. `utf_parse` rechaza filas que salen de la tabla, lo que también evita un bucle de miles de millones de vueltas con un `nrows` absurdo. La lectura del `Diva2ExData.cpk` real da los mismos bytes que antes.
- **Actualización:** `sdk\` se aparta como `sdk.prev` en vez de borrarse. Si la copia falla, vuelven `sdk\` y el launcher de antes. `copy_tree` devuelve el archivo `.old` si no pudo copiar el nuevo; antes lo borraba `delete_old`.
  - Probado con `--update-install` y `DIVAEX_UPDATE_API` apuntando a un JSON local. Con `bin\allegrexrecomp.exe` bloqueado, falla y todo vuelve. Sin bloqueo, se instala la 0.10.5.
  - Queda sin cubrir un corte de luz a mitad de la copia: `sdk.prev` se queda y nadie lo devuelve.
- **Prueba nueva `test_reloc`** (Windows y Linux): un ELF mínimo se reubica bien, y se rechazan cinco ELF rotos y un TOC de CPK con filas fuera de la tabla. Preparar con la ISO japonesa sigue funcionando (28 archivos en `game\jp`).

## 2026-12-16: el resto de la auditoría (sin la APK)

- **Lector ISO compartido** (`src/launcher/extend_iso.c`): `iso_record` valida cada registro de directorio (que quepa en su bloque, que el nombre quepa en el registro, sin nombres vacíos, `.`, `..`, ni con `/`, `\` o `:`). Lo usan los 3 recorridos del launcher y los 2 de divaex. Antes, cada copia validaba cosas distintas; de ahí salió el agujero de los nombres. También van ahí los SHA1 de las ISO admitidas (`extend_known_sha1`, sin distinguir mayúsculas) y la máscara de las 5 instrucciones de los parches de fans (`extend_code_mask`).
- **Idiomas de fans en una carpeta aparte:** se arman en `game\lang\.tmp-<id>` y solo al acabar bien sustituyen a la instalación anterior. Antes se mezclaban versiones y, si fallaba, se borraba la que funcionaba. Un parche llamado como un idioma incluido (`en.xdelta`) va a `en_fan`.
- **xdelta:** con más de 256 ventanas que no cuadran, la última anotada se alarga hasta el final de lo verificado. Todo lo de después se trata como dudoso; antes, desde la ventana 257 se instalaba dañado.
- **Preparar:** `build\prepared.txt` se borra al empezar a extraer, así que una preparación cortada ya no se da por buena. Si una ISO «modificada» resulta cambiar el código después de extraerse, se borra el EBOOT reubicado: JUGAR no arranca el juego anterior con los datos nuevos (Windows y divaex).
- **Espejos de Zig:** `srand` en `zig_urls`. `rand()` lleva una semilla por hilo y el de preparar empezaba siempre igual.
- **`divaex export-android`:** escribía 31 bytes de un comentario de 33 (la «í» ocupa 2) y Zig no compilaba.
- **`package.ps1`:** en un clon limpio configura `build\game` como `build.ps1` (Ninja, Release, Zig) y falla si faltan objetos del host. Antes salía un zip con `sdk\host` vacío.
- **`scripts/ffmpeg-android.sh`:** sin la ruta con el nombre de usuario (ya estaba en el historial).
- **`settings.c`:** un número con basura (`volumen = alto`) se ignora y avisa, en vez de dar 0. Un idioma demasiado largo, también.
- **Código quitado:** `cpk_replace` y `cpk_write_toc` (sin llamadas desde `cpk_write_overlay`). En `main.c`, los modos de investigación de noviembre `DIVAEX_SNAP`, `POKE`, `TURBO_AT`, `HOOK_STACK`, `PROF_AT`, `WATCH` y `VBTRACE`. Siguen `PEEK` (lo usa `scripts/peekfields.py`), `PADLOG` (`hooks.txt`) y los de pruebas.
- **Pruebas:** `test_settings` comprueba los valores por defecto sin `settings.ini` (el fallo de la 0.10.4), que guardar y leer devuelve cada campo, y la basura. `test_reloc` comprueba `iso_record` con 11 registros buenos y malos, y los SHA1.
- Probado:
  - preparar con la ISO japonesa: 28 archivos;
  - instalar dos veces la ISO inglesa como idioma: va a `en_fan`, sin carpetas temporales sueltas;
  - 40 s de juego;
  - `package.ps1`;
  - en Linux, `prepare`, `export-android` y las pruebas.
- No probado con un caso real: el rechazo de una ISO que cambia el código tras extraerla, y un parche con más de 256 ventanas malas.

## 2026-12-16: APK lista para publicar (punto 13 de la auditoría)

- **Firma propia:** `android-apk.ps1 -Keystore <jks>` arma una APK no depurable firmada con la clave del proyecto (`divaextend.jks`, fuera del repo). Sin opciones sigue saliendo la de pruebas.
- **Sin el nombre de usuario:** `libSDL3.so` lo llevaba 196 veces en sus símbolos y rutas, y cada `.so` de FFmpeg una vez en `--prefix`. Ahora todas las `.so` se quitan los símbolos, FFmpeg se compila con `--prefix=/ffmpeg` (`make install DESTDIR=...`) y el script comprueba que ninguna lleve el nombre. La APK baja de 5,3 a 2,6 MB.
- **Versión:** sale de la última etiqueta de git, en vez de quedarse en 0.10.4. El `versionCode` crece con ella (era siempre 1).
- **Errores:** el script comprueba también `llvm-strip` y el empaquetado con Python.
- Probado en el Redmi: la APK firmada 0.10.6 (1006) se instala, no es depurable, pide el permiso de archivos, lee `/sdcard/DivaExtendRecomp` y el juego va a 60 FPS.
- Ojo con Xiaomi: si en el aviso de «Instalar vía USB» se marca «recordar» y se niega, rechaza toda instalación por adb (`INSTALL_FAILED_USER_RESTRICTED`) sin preguntar. Se arregla borrando los datos del «Instalador de paquetes» y desactivando y activando «Instalar vía USB» en Opciones de desarrollador.

## 2026-12-16: botón «Android» en el launcher

- Tercer botón en la fila de «Elegir ISO» y «Partidas». Pregunta antes, con los pasos: copiar la carpeta junto a `Download`, instalar la APK del Release y dar el permiso de archivos. Exporta a `Android\DivaExtendRecomp` junto al launcher, borrando antes la exportación anterior, y abre la carpeta. Textos en es/en/ja/pt; `/Android/` en `.gitignore` (en modo desarrollo cae dentro del repo).
- Probado: la fila cabe en español, japonés y portugués. Pulsado de verdad en la ventana, el `libdivagame.so` exportado es idéntico al que corre en el teléfono con la APK firmada 0.10.6.
- Pendiente: con traducciones de fans instaladas la carpeta pesa más de 2 GB (aquí `game/lang` 1,1 GB: los idiomas de fans no se recortan como los incluidos).

## 2026-12-22: ícono de la APK, exportación sin idiomas de fans y la variante «60fps» del inglés

- **Ícono de la APK:** `android-apk.ps1` compila `assets/icono.png` (el del launcher) con `aapt2` como `mipmap/ic_launcher` y el manifiesto lo declara. En HyperOS se ve como los demás. La APK del Release 0.10.7 se reemplazó por esta (misma versión y firma).
- **«Android» ya no exporta los idiomas de fans:** solo los incluidos (`lang/<código>.txt`, ~20 MB cada uno) y, de los de fans (~500 MB), el que esté elegido en `settings.ini`; si no está, la app arranca en japonés. Igual en `divaex export-android`, que ahora también limpia los idiomas antes (`prune_langs`). Aquí `game/lang` exportado bajó de 1,1 GB a 63 MB. Probado con un idioma incluido y con uno de fans elegido.
- **Aviso de un jugador de Linux:** «no admite» su ISO inglesa de Wyrdgirn v2.0 rev3. La normal ya se admite desde la 0.10.5; la variante `Diva_extend_ENG_v2.0rev3_60fps` («EmulatorOnly») cambia además una instrucción, `0x08ADC91C` (`lw a0, 0x1F8(s0)` → `li a0, 1`), y el código no cuadraba. Ahora, al reubicar, `extend_undo_60fps` (`extend_iso.c`) la devuelve a la japonesa (el port tiene su propio modo de 60 FPS): reubicada, la 60fps queda idéntica byte a byte a la normal. Prueba en `test_reloc`.
  - Sin saber todavía si la ISO del jugador es esa variante: se le pidió la salida de `divaex prepare`.

## 2026-12-22: probado el tar.gz de Linux de la 0.10.8, y C viejo que se enlazaba duplicado

- **El tar.gz del Release 0.10.8** (SHA256 igual al publicado) en WSL: prepara con la ISO japonesa en 3 min 20 s, sin bibliotecas que falten, y el juego corre (demo de una canción, guarda la partida).
- **Fallo encontrado:** preparar con la ISO inglesa «60fps» en la misma carpeta, después de la japonesa, fallaba al enlazar («duplicate symbol: psp_func_08D27450…»). Su EBOOT da menos archivos de C (`divaex_funcs_000..366.c`; el japonés, `000..370`), y los que sobraban de la preparación anterior seguían en `build/generated` y se enlazaban también. Pasaba igual en Windows y con cualquier ISO de fans preparada después de la japonesa; en una carpeta nueva no.
- **Arreglo:** `emit_c` (launcher y divaex) vacía `build/generated` antes de generar. Lo que ya compiló Zig sale de su caché.
- **Probado** con paquetes nuevos, japonesa y luego inglesa «60fps» en la misma carpeta: Linux (179 s y 157 s; el juego arranca con el menú en inglés) y Windows (257 s y 154 s).

## 2026-12-27: instalar desde Quiver Launcher

- **Aviso de un jugador de Linux:** Quiver rechazaba su ISO inglesa v2.0 rev3, que `divaex prepare` sí acepta. La ficha de Quiver solo tenía el SHA-1 de la japonesa de PSN. Se corrige en su portal, quitando la ISO de `setupFiles`: la comprobación buena es la nuestra (el portal no admite `accepted` vacío sin un destino). Enviado a revisión de Quiver el 2026-12-27. Añadir huellas no basta: la de ese jugador no es la de ninguno de los dos parches sobre la BAHAMUT.
- **El tar.gz de Linux** lleva `recomplauncher.json` (`scripts/paquete/recomplauncher-linux.json`): Quiver pide la ISO al pulsar Play, ejecuta `divaex prepare` y abre el juego. En el repo no puede estar en la raíz con ese nombre: Quiver lo usaría también en Windows.
- **Probado** en WSL imitando ese paso (sin terminal, carpeta con espacios, paquete 0.10.9 e ISO inglesa v2.0 rev3): 189 s, código 0. **Sin probar** en el propio Quiver.
- **Límite:** tras cada versión nueva, Quiver repite `prepare` entero (unos 3 minutos) y necesita que la ISO siga en su sitio.

## 2026-12-27: microcortes de audio, «atrás» y registro anterior en Android

- **Microcortes:** en las canciones, la cola de una voz se vaciaba 0,4–0,7 veces por segundo y cada vez callaba 10–25 ms. Pasaba desde antes, a 30 y a 60 FPS. Ahora la cola espera a tener 1536 muestras (antes 1024) y, si a un búfer le falta menos de la mitad, se estira lo que hay en vez de callar (`audio_out.c`).
- **Medido:** unos 70 s de canción, de ~30 huecos a 3. En una partida real en Windows 11 (Direct3D 11, 144 FPS, con sonido), 2 huecos en 265 s, los dos al arrancar, y sin cortes al oído. **Sin comprobar** si resuelve el issue 6.
- **Android:** «atrás» ya no cierra el juego (`SDL_HINT_ANDROID_TRAP_BACK_BUTTON`), y el registro de la partida anterior se conserva en `log-prev.txt`.

## 2026-12-27: ajustes en la app de Android y pantalla ancha

- **Pantalla de ajustes** (issue 6): «atrás» la abre y para el juego. Gráficos (OpenGL ES o Vulkan), resolución, FPS, volumen, opacidad de los botones, idioma y pantalla ancha, con «Guardar y reiniciar», «Volver al juego» y «Salir». Cambia solo sus claves de `settings.ini`. Detalles en `docs/android.md`.
- **Pantalla ancha:** se enciende desde ahí; sigue apagada por defecto.
- **Opacidad de los botones táctiles:** de 10 a 100 % mientras no se tocan, 50 % por defecto, con la pantalla ancha y sin ella (antes, 50 % fijo y solo con ella). Probada en el emulador y en el Redmi, con OpenGL ES y Vulkan.
- Probado en el emulador de Android 16 y en el Redmi Note 12, con OpenGL ES y Vulkan. Ahí se vio que «Salir» volvía a abrir el juego; está corregido y probado en el teléfono con la 0.11.0 final, igual que la cola de audio al volver, que antes se quedaba en casi 1 s en los menús.

## 2026-12-27: divaex en el idioma del sistema

- **Aviso de un jugador:** `divaex` (Linux) escribía todo en español aunque jugara en inglés. Ahora sus mensajes, errores y ayuda salen en español, inglés, portugués o japonés, según `LC_ALL`, `LC_MESSAGES` y `LANG`; con otro idioma o sin ninguno, en inglés. Las órdenes, las opciones y los códigos de salida no cambian.
- **Las mismas tablas del launcher** (`ui_textos.h`, `ui_pt.inc`, `ui_ja.inc`): `T()` en `divaex.c` busca la clave en español y pasa la traducción a UTF-8. Los textos solo de Linux están al final de cada tabla. Nueve de ellos (exportar para Android y el aviso del parche de 60 FPS) los usa también el launcher de Windows, que hasta ahora los dejaba en español en su registro.
- **`settings.c`:** sus avisos se traducen solo en `divaex` (`settings_text`). El registro del juego (`run.txt`) sigue en español.
- **`prxdec`** (se compila en el PC del jugador) ya no escribe frases: el error lo da `divaex` en su idioma.
- **Prueba:** `test_ui` lee `divaex.c` y `settings.c` y falla si un mensaje no pasa por `say()` o `T()`, o si le falta la traducción. `divaex_idioma` (solo Linux) ejecuta `divaex` en japonés.
- **Nada leía esa salida:** en `scripts/` no hay nada que la use, y `recomplauncher.json` señala el final con el archivo `build/game/diva_extend`.
- **Probado** en WSL con el paquete 0.10.10 y este `divaex`, con `LANG` en inglés, español, portugués, japonés y vacío: ayuda, orden desconocida, ISO que no existe, sin preparar, `lang` y un `settings.ini` con errores. Dos `prepare` completos de la ISO japonesa, en inglés (369 s, con un espejo de Zig caído) y en japonés, y `export-android` en portugués, los tres con código 0. Con una ISO de fans, solo hasta la mitad de la compilación. `play` se probó con un programa vacío en lugar del juego.
- **Siguen en español:** los comentarios de `settings.ini` y de `lang.ini`.

## 2026-12-27: Vulkan, etapa 1 (Windows)

- **Nuevo motor gráfico** `gpu_vk.c` en el fork (parche `0038`), con las mismas llamadas de `gpu_api.h` que Direct3D 11; `render_gl.c` solo cambia para elegirlo. Se prueba con `DIVAEX_RENDERER=vulkan`. OpenGL sigue siendo el normal, y es lo que se usa si Vulkan no arranca. Sin descargas: cabeceras de SDL3 y `glslc` del NDK.
- **Mismas pantallas que OpenGL** en la RTX 3050 y en la Iris Xe, también en español, con contador de FPS, ventana que cambia de tamaño y minimizada.
- **Medido** (cuatro ejecuciones de cada uno): mismos FPS (~101), el hilo del GE no gasta menos CPU (12–13 % frente a 9–13 %), el del controlador baja de ~7 a ~2 %, y la RAM sube unos 85 MB.
- **Pendiente entonces**, hecho en la etapa 4: Android, la RAM y la capa de validación.
- **Detalle:** `docs/render_d3d_vulkan.md`, sección 4.

## 2026-12-27: Vulkan, etapa 2 (ajustes, launcher y divaex)

- **`settings.ini`:** `renderizador = vulkan`. Los dos campos de antes (`software` y `d3d11`) son ahora uno, `g_settings.renderer`, y los nombres están en un solo sitio (`settings_renderer`). Un nombre desconocido sigue siendo OpenGL.
- **Launcher:** OpenGL 3.3 → Vulkan (beta) → Direct3D 11 (beta) → Software, en los dos sentidos. El rótulo es el mismo en todos los idiomas, como el de Direct3D 11.
- **`divaex graphics gl|vulkan|software`** (nuevo): lo mismo en Linux, que no tiene launcher gráfico.
- **`package.ps1`** se detiene si el juego se compiló sin Vulkan (faltan sus cabeceras), porque el launcher lo ofrece.
- **Probado:** `test_settings` y `test_ui`; el juego con Vulkan elegido desde `settings.ini`, y su vuelta a OpenGL; el botón del launcher pulsado en español, inglés y portugués; `divaex graphics` en WSL. **Sin probar:** el launcher en japonés y un paquete completo.

## 2026-12-27: Vulkan, etapa 3 (Linux)

- **`window.c` (parche `0038`):** SDL crea la ventana para OpenGL o para Vulkan. `psp_window_for_vulkan` la rehace del tipo que haga falta, también al volver a OpenGL.
- **Compilación:** Vulkan entra también en Linux, con las mismas cabeceras. `package.ps1` se detiene si falta.
- **Probado en WSL** (Vulkan por CPU): la secuencia completa hasta la canción, tamaños de ventana, pantalla completa, y la vuelta a OpenGL sin GPU válida y sin `libvulkan`. Windows, repasado, sigue igual.
- **Sin probar:** un Linux real con GPU. **Visto de paso:** en WSL, OpenGL sobre D3D12 con la Iris Xe no dibuja a Miku; ya pasaba antes.
- **Detalle:** `docs/render_d3d_vulkan.md`, sección 4.

## 2026-12-27: Vulkan, etapa 4 (Android) y validación

- **Android:** el juego se compila con Vulkan (las cabeceras vienen en el NDK) y se elige con `renderizador = vulkan` en `settings.ini`. Al salir de la app se suelta la superficie y al volver se hace otra. La imagen se dibuja ya girada: si no, Android la gira con la GPU y se pierden cuadros.
- **Medido en el Redmi Note 12** (escala 3): mismos FPS y mismo tiempo de GPU que OpenGL ES. En los menús, ~7 % menos CPU en total; en la canción ~9 % de media, con mucha variación. Misma memoria. No arregla los tirones.
- **Capa de validación**, con sincronización, en Windows con la RTX 3050 y la Iris Xe, de los avisos a la canción: ningún aviso. Se comprobó que avisa si se rompe una barrera a propósito.
- **Los ~85 MB de más en Windows** son casi todos de los controladores de Vulkan; no crecen durante la partida.
- **Repasado:** Windows y Linux (WSL) dibujan igual que OpenGL con este código.
- **Pendiente:** probar otros teléfonos, gráficas AMD y un Linux real con GPU.
- **Detalle:** `docs/render_d3d_vulkan.md`, sección 4.

## 2026-12-27: los idiomas incluidos se rehacen con cada launcher nuevo

- **El fallo:** `lang_stale` miraba si el launcher (o `divaex`) era más nuevo que el idioma ya armado. Al actualizar, el programa conserva la fecha del paquete, así que quien abrió la versión anterior después de esa fecha se quedaba con los idiomas viejos (y sin las imágenes con paleta).
- **Ahora:** `lang.ini` guarda la fecha del programa que lo armó y se rehace si no es la misma, sin mirar cuál es mayor. Un `lang.ini` de la 0.10.10, sin esa línea, también se rehace.
- **`divaex export-android`** rehace los idiomas antes de copiarlos; antes solo lo hacía al jugar.
- **Probado** en Windows (`--lang-update`) y en WSL (`divaex play` con un juego simulado): se rehacen con un programa más viejo que los idiomas y no se rehacen al repetir. Sin probar: la exportación para Android en Linux y la actualización completa desde la 0.10.10.

## 2026-12-28: arreglos para la 0.11.1

- **Botones de los resultados:** el resaltado lleva su texto aparte, en azul oscuro (`rslt_head_*` de `menu_result.png`), y seguía en inglés encima del traducido. Ahora se redibuja en español y portugués, justo sobre el blanco de `result_win_nm.png`. «OBJ. AYUDA» e «ITEM AJUDA» no cabían y se estrechaban hasta no leerse: ahora dicen «OBJETO» e «ITEM», como en la lista de canciones.
- **Resultados con pantalla ancha** (parche `0041`): los números, las estrellas y la dificultad salían a los lados del panel hasta que aparecía la calificación (unos 8 s con la cuenta entera). El renderizador solo tomaba el panel por una ventana al ver esa palabra; ahora le basta el panel (512×256, de casi toda la pantalla).
- **Chispas de los menús con un cuadro negro** (parche `0041`), vistas en el Redmi y no en el PC. Son lo único del menú que se dibuja con dos factores fijos (`FIX` y `FIX`, los dos `FFFFFF`), y en el teléfono el fondo desaparecía, como si el segundo fuera 0. Con `FFFFFF` se pide ahora `GL_ONE`, que es lo mismo sin el color constante. `DIVAEX_TRACE_MS` escribe también esos factores.
- **Frases que pisan datos del juego:** `lang_apply` contaba como hueco libre todos los ceros tras la frase, y algunos son datos que valen 0. Ahora mira antes qué direcciones usa el juego (punteros y `lui` + `addiu`/`lw`/`sw`), corta ahí el hueco y avisa con el mismo «no cabe». Tarda unos 8 ms. Encontró una frase en español y otra en portugués que cambiaban un poco una constante (`08BF601C`); están acortadas.
- **Probado en Windows:** los resultados de una canción acabada y de una perdida, en español con OpenGL y pantalla ancha y en portugués con Vulkan y pantalla normal, con los tres botones resaltados; las chispas, iguales con OpenGL, Vulkan y Direct3D 11. Las 10 pruebas en Windows y las de idiomas en Linux (WSL). Los 41 parches, aplicados desde cero, dan el motor en uso.
- **Probado en el Redmi** (la 0.11.1 publicada, 2026-12-29, con OpenGL ES y pantalla ancha): las chispas son un brillo redondo, sin cuadro negro; en los resultados de una canción perdida, los números y las estrellas salen en su sitio desde el principio, y los tres botones resaltados dicen OBJETO, REPETIR y VOLVER.

### Auditoría del código (también en la 0.11.1)

Revisión de todo el repositorio: 20 fallos, todos arreglados.

**Datos del usuario**
- **Guardar podía perder la partida** (parche `0042`): se borraba la vieja y después se ponía la nueva. Si un antivirus o una copia de seguridad tenía abierto el archivo, se perdían las dos. Ahora se cambia en un solo paso, y si no se puede, queda la vieja.
- **DLC en discos sin enlaces duros** (exFAT, FAT32): el panel movía los `.EDAT` instalados a mano a la biblioteca y no podía devolverlos. Ahora se quedan donde están y el aviso dice que hace falta NTFS.
- **La exportación para Android decía «Listo» con archivos cortados o viejos:** si el archivo ya existía, no se miraba. Ahora se compara tamaño y fecha, y un archivo que no se puede copiar es un error. Igual en `divaex`.

**Instalar y actualizar**
- **Carpetas con letras de otro idioma** (`C:\初音ミク`): ni el launcher ni el juego funcionaban ahí. `src/recursos/utf8.manifest` pone sus rutas en UTF-8 (Windows 10 1903 y después), y a `allegrexrecomp`, `pspdecrypt` y `tar`, que no lo llevan, se les pasan rutas relativas.
- **Actualizar compilaba el juego entero sin hacer falta:** el paquete llevaba las 13 cabeceras del runtime y contaba el cambio de cualquiera. `package.ps1` mete solo las 7 que incluye el C generado, y el launcher las compara una a una.
- **Una actualización que cambiara `hooks.txt` o `allegrexrecomp` no llegaba al juego:** pedía pulsar «Preparar juego», sin decirlo. Ahora JUGAR genera el C otra vez (7 s) y compila solo lo que cambia. `allegrexrecomp` quita los archivos que sobran de una pasada anterior más larga (parche `0043`).
- **Una ISO soltada en la ventana sin haber preparado el juego** se tomaba por una traducción. Ahora es la ISO del juego.
- **Sobre una ISO ya traducida**, el launcher ofrecía los idiomas incluidos y luego los quitaba. Ya no los ofrece.
- **Acentos como kana sin arreglo:** si fallaba la fuente al armar un idioma, se daba por hecho y no se volvía a intentar.
- **`setup.ps1`** avisa si el motor descargado no lleva los parches del repo, y `build.ps1` pide el mismo Zig que descarga el launcher.

**Android:** la APK pide **Android 11**. En el 10 se cerraba al abrirla: el permiso «Acceso a todos los archivos» no existe ahí.

**Más ligero**
- **Launcher en reposo:** pintaba la ventana entera 30 veces por segundo (5,8 % de un núcleo). Ahora solo si algo cambia (0,2 %).
- **Panel de DLC:** abría cada archivo dos veces; con 397 elementos, de 1,8 s a 0,3 s.
- **Al abrir** ya no recorre `tools` (los miles de archivos de Zig) buscando restos de una actualización.

**Textos y código**
- Los avisos del guardado salen en el idioma del launcher (`DIVAEX_UI`), no siempre en español.
- Tres errores del launcher sin traducir. `test_ui` revisa ahora también `launcher.c` y `dlc_lib.c`.
- Los README decían que Android y Linux vendrían después; ahora llevan los pasos para Android.
- `ppm2png.py` perdía píxeles si la imagen empezaba con bytes que parecen espacios.
- Fuera código repetido: `dlc.c` lee los `.EDAT` con `cpk.c`, un solo lector de archivos por programa y un solo inicio para los trabajos largos del launcher.
- Pruebas nuevas: guardado con el archivo ocupado, restos de `allegrexrecomp`, biblioteca de DLC sin enlaces duros y copia para Android (`test_divaex`).

**Probado** (0.11.1, publicada el 2026-12-28)
- Pruebas automáticas: 10 en Windows, 21 del motor y 11 en Linux (WSL). Los 43 parches, sobre un clon limpio, dan el motor en uso.
- **Actualizar desde la 0.11.0 preparada:** 7,6 s y ningún archivo recompilado; la segunda vez no hace nada. Con un hook más se recompila un archivo (8,7 s). Con una cabecera distinta se compila todo, y si se corta sigue donde iba.
- **En una carpeta `初音ミク`:** preparar desde cero, idioma de fans (`.xdelta`), DLC con un zip de nombre japonés, exportar para Android, y jugar con partida nueva, vídeo de apertura y guardado.
- **Exportar encima de una copia dañada:** repone un archivo cortado y otro viejo (0,9 s), y da error si no puede escribir uno.
- **Linux (WSL):** preparar desde cero con el paquete (3 min), jugar con sonido, y una actualización simulada que cambia los hooks recompila un solo archivo (2 s). Con otra cabecera, igual que en Windows.
- **Los cuatro motores gráficos** abren el juego: OpenGL en japonés, Vulkan y Direct3D 11 en español y software en inglés (este deja líneas finas entre piezas; no viene de estos cambios).
- **Actualizar desde GitHub, con la versión ya publicada:** una 0.11.0 preparada se actualiza (2,6 s), JUGAR tarda 7,4 s sin recompilar nada, y se conservan la partida, el idioma y el volumen.
- **La APK** firmada lleva la misma clave que la 0.11.0 y declara Android 11. En el Redmi Note 12 (2026-12-29), instalada encima de la 0.11.0, conserva los datos y abre en español a 58–60 FPS.

**Sin probar:** un Android 10 (debe rechazar la APK) y un disco exFAT real (se simuló el fallo de los enlaces).

## 2026-12-29: con el juego abierto, y la opacidad sin reiniciar

- **Trabajos del launcher con el juego abierto:** reinstalar el idioma de fans en uso lo dejaba a medio borrar, y «Preparar juego» podía fallar. Ahora el launcher pide antes «Cierra el juego antes de seguir.» y no toca nada. Se mira en `start_job`, por donde pasan los cuatro trabajos: idioma, preparar, actualizar y exportar para Android.
- **La barra de progreso** se quedaba pintada a medias al terminar de instalar un idioma.
- **La opacidad de los botones en Android** se aplica al volver al juego, sin «Guardar y reiniciar» (parche `0044`; detalles en `docs/android.md`).
- **Probado:**
  - 10 pruebas en Windows, 21 del motor y 11 en Linux (WSL). Los 44 parches, sobre un clon limpio, dan el motor en uso.
  - El launcher, con un juego simulado: con su ventana abierta y arrancando todavía sin ventana, los tres trabajos (idioma, preparar y Android) avisan y no tocan ningún archivo; con el juego cerrado, empiezan.
  - La opacidad, en el Redmi Note 12 (`docs/android.md`).
- **Ajustes ocupados por otro programa:** la prueba `settings` falló una vez en más de 40 porque otro programa (seguramente el antivirus o el indexador de Windows) tenía abierto su `settings.ini` al reemplazarlo. Ahora, en Windows, se reintenta durante 0,2 s antes de darlo por fallido (con prueba).

## 2026-12-29: el launcher, rediseñado

- **Qué cambia:** texto nítido con cualquier escala de Windows (antes se veía borroso si no era 100 %), el arte a la vista, las opciones en su propia pestaña por grupos, un resumen de los ajustes bajo JUGAR y las demás acciones con icono. DLC, Controles y Registro usan el mismo panel y ya no tapan el título. «Preparar juego» se llama ahora «Preparar». Cómo está hecho, en `docs/launcher.md`.
- **De paso:**
  - La ventana se abre centrada, con la barra de título oscura, y se reajusta sola al llevarla a un monitor con otra escala.
  - El registro muestra 22 líneas en vez de 11, y su cabecera («Última partida…») ya sale en el idioma del launcher.
  - Ya no se saca `ICON0.PNG` de la ISO: no se usa.
- **Probado** en una ventana de verdad a 125 %, sobre una carpeta de mentira:
  - Todas las listas (con las dos flechas), los interruptores, el volumen, una tecla y un botón de Controles, «Restablecer», y las flechas, Intro y Esc del teclado.
  - Cambiar la escala con el launcher abierto a 100, 150 y 200 % (con el mensaje de Windows simulado): los clics caen en su sitio. Tras 60 cambios de escala y 34 de fondo no queda memoria ni objetos sin liberar.
  - Soltar una ISO, un `.zip` y un `.xdelta`; los avisos de «Cierra el juego antes de seguir.»; una preparación que falla.
  - En español, inglés, portugués y japonés, ningún texto cortado (se acortaron nueve). Los 23 mensajes de estado caben en sus dos líneas.
  - Las 32 pantallas de carga y la portada, una por una.
  - JUGAR con el juego de verdad: abre, y al cerrarlo el registro muestra la partida.
  - Las traducciones (textos e imágenes) salen idénticas byte a byte a las del launcher anterior.
  - Consumo: 0 % de un núcleo en reposo y 3–4 ms por fotograma, como antes. Tarda 0,18 s en abrir (antes 0,10 s).
  - 10 pruebas en Windows y 11 en Linux (WSL).
- **Sin probar:** un mando físico (sí uno simulado, abajo), dos monitores con escalas distintas y Windows 10.

## 2026-12-29: repaso antes de la 0.12.0

- **Modo Edición: cada edición nueva pisaba la anterior.** El fallo más serio, presente en todas las versiones publicadas.
  - **Por qué:** el juego le pide a la PSP la lista de ediciones (90 espacios, `EDIT00` a `EDIT89`) y el teclado, y el port no mostraba ninguno de los dos: «Guardar» iba siempre a `EDIT00`, «Cargar» abría siempre la primera, «Borrar datos» no hacía nada y los nombres no se podían cambiar.
  - **Ahora** (`src/host/dialogos.c`) sale una lista con el nombre y la fecha de cada edición. «Guardar» ofrece una edición nueva y pregunta antes de reemplazar; «Borrar datos» pregunta antes de borrar; «Canción» y «Nombre edición» se escriben con el teclado, también con acentos si el juego está traducido. Los botones pulsados en el cuadro no le llegan al juego.
  - En Windows es un cuadro del sistema; en Android, otro (`DivaActivity.preguntar`), que no se cierra si se toca fuera y abre el teclado solo; en Linux, el de SDL, y para escribir hace falta `zenity` o `kdialog`.
  - Un segundo toque seguido (menos de medio segundo) no cuenta como «Sí» al reemplazar o borrar. En Linux, el cuadro de SDL se caía al pulsar Tab o una flecha: ya no.
- **Tu propia música no se podía usar.** El modo Edición decía «No se puede reproducir.» con cualquier MP3: el juego pregunta la versión de MPEG (`sceMp3GetMPEGVersion`), el motor no tenía esa llamada y el juego solo acepta MPEG-1 (parche 0045).
  - Los archivos van en `game/data/ms/MUSIC` o `game/data/ms/PSP/MUSIC`, en MP3, M4A, OGG, FLAC, WAV u Opus. Sirven en el modo Edición y en la caja musical y el despertador del Cuarto DIVA.
  - Como en la PSP, un MP3 de 22 kHz no se acepta y los acentos del nombre del archivo se ven como «？».
- **El despertador del Cuarto DIVA no sonaba nunca.** El juego calcula su hora con `sceRtcGetCurrentTick`, que tampoco estaba (parche 0046). Con el motor anterior llega la hora y no pasa nada; con el nuevo, a esa hora empieza la canción elegida. El juego tiene que estar abierto: en la PSP, el despertador también enciende la consola.
- **El perfil** (Récords → Editar perfil) ya deja escribir el nombre y el comentario, y la caja musical, el nombre de una lista: usan el mismo teclado que las ediciones.
- **Traducciones (español, inglés y portugués).** Vistos en el juego:
  - **El pizarrón del tutorial** seguía en japonés: son 17 láminas dentro de un modelo 3D (`pve_97.igb`). Se redibujan como las demás imágenes (`lang_board_read` en `src/lang/image.c`).
  - **La pantalla previa a cada canción** (récord, combo máximo, veces superada, sonido, rangos) y a las ediciones, también. Son 38 hojas (`pv_start_*`) iguales salvo el título, así que en `lang/<código>_imagenes.txt` un `*` vale por el número de la canción. Los títulos se quedan como están, y las canciones de DLC siguen en japonés: su pantalla viene en su `.EDAT`.
  - **Las imágenes traducidas se guardan comprimidas** (antes, sin comprimir): las 36 de antes pasan de 4,1 a 1,1 MB, y el juego las carga enteras en su memoria, que es poca. Los puntos son los mismos.
  - **Ayudas con el final cambiado.** El juego usa una misma frase como última línea de varias ayudas, y la traducción solo valía para una: en Opciones se leía «El volumen de los SE de los personajes.» y en Traspaso de datos, «Traspasa datos previos. con otros jugadores.». Reescritas las que comparten línea en Inicio, Opciones, Ad hoc y Editar, al salir del editor y en el aviso «No se pudo cargar contenido adicional. Impórtalo en la pantalla de Opciones.». De paso, unas pocas que no casaban entre sus líneas.
  - **Unas 75 frases seguían en japonés.** `textinv.py` se saltaba los textos pegados a otro dato, y `lang_apply` rechazaba su dirección. Ahora una frase también puede empezar donde el juego la usa por su dirección, o tras un `FF`, que nunca es texto (con prueba en `test_lang`). Entre ellas: la primera categoría al importar DLC, la primera línea del aviso de DLC que falta, el aviso de entrada al editor, 34 objetos «(mano izq.)», 5 efectos y 12 rótulos de un solo kanji, donde caben tres letras («Arr», «Izq», «Rjo»).
  - Quedan 2 670 frases por idioma (2 669 en inglés). En japonés siguen, a propósito, los títulos, artistas y letras de las canciones, y los nombres que trae cada DLC.
- **Launcher:**
  - **JUGAR con el juego ya abierto** avisa «El juego ya está en marcha.» en vez de abrir otro que comparte la partida. Otro port hecho con el mismo motor ya no cuenta como el juego.
  - **La lista de DLC** avanza con las flechas y el mando más allá de las diez filas visibles, y con los pasos cortos de un panel táctil.
  - Si la escala de Windows cambia con la ventana minimizada, al volver se ajusta. Sin memoria para dibujar, lo dice y se cierra.
- **Probado:**
  - **En el juego, con capturas:** todas las ayudas de Inicio y Opciones y la entrada al editor en los tres idiomas; en español, además, el editor hasta la línea de tiempo (objetos, fondos, efectos, sonido y BPM).
  - **DLC renumerado:** con el 001 ocupado, `--dlc-set` pasa los siete tipos al 000 (la canción y su audio, juntos), y el juego los importa uno por uno. En Extra sale y se juega la canción pasada al 000; si su archivo falta, avisa «No se pudo cargar contenido adicional.» y vuelve a la lista.
  - **Actualizar con el botón**, con un GitHub simulado en este equipo: de la 0.11.1 preparada a la 0.12.0 pregunta, instala y se reinicia en 0,8 s, sin recompilar ninguno de los 373 archivos, y se conservan la partida y los ajustes. Con el juego abierto avisa y no toca nada.
  - **Desde cero con el paquete:** preparar, 189 s; exportar para Android, 218 s. En Linux (WSL, con 6 núcleos), 257 s, y el juego abre con sonido.
  - **Un mando simulado** (SDL3 y XInput) recorre el launcher, cambia un botón, lo restablece y activa y desactiva un DLC. 160 combinaciones de vista y dirección: ningún control queda fuera del alcance de las flechas.
  - **Modo Edición, en Windows:** dos ediciones nuevas en dos espacios, reemplazar una, cancelar, cargar y borrar la elegida, nombres con acentos, y jugar y ver una edición. En Linux (WSL, con un `zenity` de mentira), la lista, guardar, reemplazar, cancelar y escribir.
  - **En un teléfono** (Redmi Note 12, Android 15), con la 0.12.0 instalada junto a la app del jugador y los idiomas nuevos, sin volver a exportar el juego (`libdivagame.so` de la 0.11): crear una edición con un MP3 propio, escucharla, guardarla, reemplazarla, cargarla y borrarla; escribir el nombre con «ñ» y acento; cancelar con el botón y con «Atrás»; salir a Inicio con el cuadro abierto y volver; y la pantalla previa, una canción y sus resultados, a 60 FPS.
  - **El tutorial entero** en español y portugués, y la pantalla previa en los tres idiomas.
  - **Canciones enteras** con el juego automático, hasta los resultados, en los tres idiomas, y una de DLC. Si un DLC ocupa el número de otro ya importado, el juego enseña el título del anterior hasta que se vuelve a importar, como dice el launcher.
  - **Lo que nunca se había abierto en el port:** el Cuarto DIVA (diseño, regalo, caja musical, galería de PV, biblioteca visual, los dos temporizadores y el despertador), la tienda (comprar un módulo y ponérselo a Miku), Récords y el perfil; en Editar, continuar, duplicar, convertir y revisar DLC. «Temp. de apagado» le pide a la consola que se duerma: en el PC no pasa nada y el juego sigue.
  - **Llamadas de la PSP que faltan:** `imports.md` estaba sin actualizar; son 237 de 265. De las que faltan, el juego solo llega a la de dormir la consola.
  - 11 pruebas en Windows, 12 en Linux (WSL) y 21 del motor. La del planificador puede fallar con el PC saturado: da 20 ms a cada cambio de hilo.
- **Sin probar:** un mando físico, dos monitores con escalas distintas, Windows 10, un Linux con GPU y Ad hoc (necesita red).

## 2026-12-29: la app de Android se actualiza sola

- **Al abrirla avisa si hay una versión nueva** y la instala desde el teléfono, sin PC, como el launcher. Entra en la 0.12.0: quien la instale a mano recibirá así las siguientes.
- **Las traducciones van dentro de la APK** y el teléfono arma la elegida en unos 4 s cada vez que la app se actualiza. Ya no hay que volver a exportar por un cambio de textos, y se puede elegir cualquier idioma aunque no se exportara.
- **Si una versión cambia lo que el juego exportado comparte con la app**, se avisa antes de instalarla de que hace falta el PC.
- El código que arma los idiomas salió de `divaex.c` a `src/lang/build.c`. Con el viejo y el nuevo, los tres idiomas salen iguales byte a byte.
- **Probado en el Redmi Note 12**, con tres actualizaciones hechas desde el teléfono. Salieron dos fallos, ya arreglados: Android preguntaba con qué app abrir la APK, y el instalador decía «No se instaló la app» aunque sí, porque la pantalla giraba a mitad.
- Detalles y pruebas en `docs/android.md`. 11 pruebas en Windows, 12 en Linux (WSL), 21 del motor y 2 de Java al armar la APK.

## 2026-12-29: 0.12.0 publicada

- **Notas en inglés, español y portugués de Brasil**, a partir de esta versión. Arriba llevan un índice que salta a cada idioma; el ancla va a mano (`<a name="pt"></a>`), porque GitHub no se la pone a los títulos de las notas.
- **Las tres descargas públicas** son idénticas a los paquetes probados.
- **Actualizar desde GitHub, con la versión ya publicada:** una 0.11.1 preparada se actualiza (1,5 s), JUGAR tarda 8,3 s sin recompilar nada (0 de 373 archivos), el juego sale en español y se conservan la partida y los ajustes.
- **El paquete de Linux** en WSL arma los tres idiomas iguales, byte a byte, a los del paquete anterior, y abre el juego en español.
- **La APK firmada en el Redmi Note 12**, encima de la que tenía: ver `docs/android.md`. Con la 0.12.0 publicada no avisa de nada.
- **Sin probar:** la primera actualización entera de la app firmada desde GitHub, que será la de la versión siguiente.
