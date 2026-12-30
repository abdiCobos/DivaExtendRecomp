# Android: exploración (2026-12-12)

Qué hace falta para llevar el port a Android (arm64) y cómo se prepararía el juego. Nada de esto se ha ejecutado aún en un teléfono.

## Lo que se comprobó

### 1. El código compila para ARM sin cambios

- **Prueba:** `cmake/zig-arm64.cmake` compila con el mismo Zig del toolchain para `aarch64-linux-gnu`, sin enlazar (no hay SDL3 ni GL de arm64 en `tools/`).
  ```
  cmake -S . -B build/arm64 -G Ninja --toolchain cmake/zig-arm64.cmake -DCMAKE_BUILD_TYPE=Release ^
      -DPSPRECOMP_LINUX_INCLUDE=<repo>/tools/linux-include -DPSPRECOMP_LINUX_LIB=<repo>/tools/linux-lib ^
      -DPSPRECOMP_FFMPEG_INCLUDE=<cabeceras de FFmpeg>
  ninja -C build/arm64 <los .o>
  ```
- **Resultado:** 444 de 444 objetos sin un error (runtime, host, launcher de terminal, pruebas y los 371 archivos del C del juego), en 2,5 min. Solo avisos que ya salen en x86.
- **Único cambio:** `CMakeLists.txt` ya no pide `-mcpu=x86_64_v2` cuando el procesador es `aarch64`.
- **Por qué no había sorpresas:** el runtime no usa intrínsecas de x86 ni ensamblador. Los hilos de la PSP son hilos del sistema con `setjmp`/`longjmp`, y la memoria de la PSP son tres `calloc` (sin `mmap` en direcciones fijas). Todo lo de plataforma ya pasa por SDL3 desde Linux (fase F).

### 2. El PC del jugador puede armar el juego para Android, sin el NDK

- **El problema:** el C generado del EBOOT no se puede distribuir, así que el teléfono necesita el código del juego compilado en el equipo de cada jugador, como en Windows y Linux. Un teléfono no tiene compilador.
- **Prueba:** con el Zig que el launcher ya descarga, los 371 objetos del juego se enlazan en una biblioteca compartida de Android en 4 s:
  ```
  zcc -target aarch64-linux-android -shared -nostdlib -Wl,--allow-shlib-undefined -Wl,-z,undefs -o libdivagame.so <objetos>
  ```
  Sale un ELF de AArch64 de tipo biblioteca compartida, de 66 MB (sin quitar símbolos). Las funciones del runtime quedan sin resolver, para que las resuelva el runtime de la APK al cargarla.
- **Sin probar:** que Android la cargue de verdad (`dlopen` de bionic, el tipo de reubicaciones y los objetos compilados para glibc). Es lo primero que hay que comprobar con un teléfono.

### 3. El renderizador necesita pocos cambios para OpenGL ES 3

`render_gl.c` (3543 líneas) ya usa casi solo lo que tiene OpenGL ES 3.0: FBO, VAO, `glBlitFramebuffer`, `glBlendEquationSeparate` con `GL_MIN`/`GL_MAX`, mipmaps y `GL_TRIANGLE_FAN`. Lo que cambia:

| Qué | Dónde | Cambio |
|---|---|---|
| Versión de los shaders | 2 shaders (`#version 330 core`) | `#version 300 es` y `precision highp float;`. Usan `texture`, `textureLod`, `flat` y enteros: todo existe en ES 3.0. |
| Contexto | `SDL_GL_CreateContext` | Pedir el perfil ES 3.0 con `SDL_GL_SetAttribute`. |
| `GL_BGRA` | subida de texturas y `glReadPixels` (capturas) | ES no lo garantiza: `GL_RGBA` con `GL_TEXTURE_SWIZZLE_R/B` al subir, y cambiar el orden en la CPU al leer. |
| `GL_DEPTH_CLAMP` | `glEnable(0x864F)` | ES no lo tiene (salvo `EXT_depth_clamp`, poco común). Hay que imitarlo en el shader: limitar la profundidad en vez de recortar. Es el único cambio delicado: si falla, los modelos muy cercanos o lejanos se cortan. |
| `glClearDepth` | 1 llamada | `glClearDepthf`. |
| Puntos | `GL_POINTS` | En ES el shader debe escribir `gl_PointSize`. |
| Anisotrópico | opcional | Extensión; si no está, la opción no hace nada (ya es así). |

Va como parche del fork (`patches/`), activado solo al compilar para Android.

### 4. Datos

- `game\jp` (la ISO extraída) ocupa 1,7 GB. Los idiomas añaden poco: sus archivos traducidos y enlaces al resto.
- En el teléfono iría a la carpeta privada de la app o a una que elija el jugador.

## Cómo se jugaría (propuesta)

Dos vías que dan **el mismo resultado** (la misma `libdivagame.so` y la misma carpeta de datos), así que mantener las dos cuesta poco:

1. **APK** en los Releases, con solo nuestro código: el runtime, el host y SDL3 para Android, más una pantalla para elegir la ISO o la carpeta del juego y las opciones.
2. **Preparar en el teléfono (vía principal, para quien no tiene PC).** La APK lleva Zig para arm64 (MIT, ~50–80 MB más) y nuestras herramientas (`allegrexrecomp`, la lógica de `divaex`), y hace lo mismo que el launcher: extraer, descifrar, traducir a C, compilar y armar los idiomas. pspdecrypt (GPL) se descarga y compila en el teléfono, como en Linux. Para que no se caliente:
   - solo con el teléfono cargando, en segundo plano y con 2–4 núcleos;
   - pausa si Android avisa de temperatura alta (`PowerManager.getCurrentThermalStatus`) y sigue después;
   - continúa donde iba si se interrumpe (cada objeto compilado se guarda, como con ninja).

   Calculado: 20–40 min **una sola vez**. Al actualizar la app basta volver a enlazar (segundos); solo se recompila todo si cambia el traductor a C. Las Android 10+ no dejan ejecutar binarios descargados: Zig tiene que ir dentro de la APK (`jniLibs`, extraído como `lib*.so`).
3. **«Exportar para Android» en el launcher de Windows (y en `divaex`)**, atajo para quien tenga PC: con el juego ya preparado, compila el C del juego para Android con el mismo Zig (2–3 min) y junta en una carpeta `libdivagame.so`, `game/jp`, los idiomas armados y las partidas. El jugador copia esa carpeta al teléfono y la elige en la APK.

**Medido (2026-12-12):** el C del juego son 147 MB en 371 archivos y 23 729 funciones; compilarlo para arm64 son ~28 min de CPU con `-O3`. Bajar a `-O1` casi no ahorra (2,2 s frente a 2,4 s por archivo) y `-O0` la mitad, pero el juego iría más lento justo en el teléfono: no compensa.

**Descartado:** preparar en un servidor nuestro, o distribuir el juego compilado o un parche que lo genere. En ambos casos repartiríamos código derivado del juego.

**Mejora a largo plazo, para todos:** que el traductor genere C más compacto (menos código por instrucción, funciones compartidas), lo que acorta la preparación también en PC.

## Avances sin teléfono (2026-12-12, tarde)

### An2: el renderizador para OpenGL ES 3 (parche `0029`)

- Con `PSPRECOMP_GLES` definido, `render_gl.c` incluye `GLES3/gl3.h`, compila los shaders como `#version 300 es` con precisión alta, pide «OpenGL ES 3.0» en vez de 3.3, usa `glClearDepthf` y lee las capturas en RGBA, cambiando rojo y azul en la CPU. `window.c` pide a SDL un contexto ES 3.0 con profundidad de 24 bits.
- **Depth clamp en el shader:** el vertex shader mantiene la profundidad dentro del volumen (no recorta) y pasa `z` y `w`; el fragment shader escribe `gl_FragDepth = clamp(z/w·0,5 + 0,5, 0, 1)`. Es lo mismo que hace `GL_DEPTH_CLAMP`.
- **Probado en el PC:** `PSPRECOMP_GL_DEPTH_EMU=1` activa ese camino en OpenGL de escritorio. Se jugó ねこみみスイッチ con autoplay, con y sin él, y en los menús, el modelo 3D y la canción (también en primeros planos) no se vio ninguna diferencia.
- **Sin probar:** compilarlo de verdad con las cabeceras de ES. Eso llega con el NDK (An1). El rendimiento de `gl_FragDepth` en un móvil (desactiva el early-z) se mide en An6.

### An5: «Exportar para Android» (orden del launcher)

```
diva_launcher.exe --export-android <carpeta>
```

- Con el juego preparado, compila los 373 archivos del C generado para arm64 en `build\obj-android` (3,5 min en este PC; las siguientes veces solo lo que cambie). Después enlaza `lib\libdivagame.so` (66,6 MB) y deja en la carpeta `game\jp`, `game\lang` (enlaces duros si es el mismo disco, copias si no), una copia de `game\data` (las partidas) y `android.txt`.
- **El `.so` del juego no usa la biblioteca de C:** solo pide 50 símbolos `psp_*` del runtime. No tiene `TEXTREL` ni TLS, así que no importa que se compile con cabeceras de glibc y cargue en bionic.
- **Pide `libdivart.so` (DT_NEEDED):** en Android las bibliotecas de una app no se prestan símbolos entre sí por su cuenta. Al enlazar se usa un `libdivart.so` vacío solo para que quede apuntado, y en el teléfono el linker resuelve los `psp_*` en el `libdivart.so` real de la APK (el runtime y el host, compilados con el NDK).
- **En el teléfono:** la APK copia `libdivagame.so` a su carpeta privada y lo carga con `dlopen` (desde la tarjeta o el almacenamiento compartido no se puede ejecutar código).
- **Botón en la interfaz:** todavía no. Sin la APK nadie podría usar lo exportado. Se añade con An1.

## Lo que falta, por fases

| Fase | Trabajo | Necesita |
|---|---|---|
| **An1** | ✅ El juego arranca en un teléfono (2026-12-14, ver abajo) | — |
| **An2** | ✅ Renderizador para ES 3 (parche `0029`, probado en PC con `PSPRECOMP_GL_DEPTH_EMU=1`) | An1 para probarlo en ES |
| **An3** | ✅ El juego en la carpeta `DivaExtendRecomp` del teléfono, idioma y ajustes de `settings.ini`, pausa al salir de la app (2026-12-14, ver abajo) | — |
| **An4** | ✅ Controles táctiles (2026-12-14, ver abajo); se esconden con un control (probado con un Switch Pro por Bluetooth). Falta poder moverlos | — |
| **An5** | ✅ `--export-android` en el launcher de Windows (probado) y `divaex export-android` en Linux (compila, sin probar). Falta el botón (con An1) | — |
| **An7** | Preparar en el teléfono: Zig y nuestras herramientas dentro de la APK, cola de compilación con pausa por temperatura y reanudación | An1 |
| **An6** | ✅ La canción a 60 FPS en un Helio G96 (2026-12-14, ver abajo). Falta medir partidas largas (temperatura) y otros teléfonos | — |

**Pantalla ancha:** ya funciona (fase G) y se enciende en los ajustes (ver «Ajustes en el teléfono», al final).

## SDK, NDK y emulador en esta PC (revisado el 2026-12-14)

No hizo falta descargar nada: ya estaban instalados (los usa Flutter).

- **`C:\AndroidSDK`** (en el PATH): NDK 28.2.13676358, build-tools 34–36, plataformas android-33 a 36, `cmdline-tools`, `platform-tools` (adb 1.0.41), un JDK 21 y las licencias del SDK ya aceptadas.
- **`%LOCALAPPDATA%\Android\Sdk`**: NDK 28.2 y 29.0, build-tools 35–36.1, android-36, el **emulador** e imágenes de sistema android-36 x86_64 (Google Play) y android-28 x86. La aceleración WHPX funciona. No hay ningún dispositivo virtual creado.
- **Sin teléfono, con el emulador:** las imágenes x86_64 de Android 11 o posterior traducen las bibliotecas arm64 de las apps, así que la APK arm64 debería arrancar en el emulador, más lenta. Sirve para An1 y An3; el rendimiento (An6) y los controles táctiles (An4) hay que verlos en un teléfono.
- **SDL3 para Android:** El paquete de Windows y la `libSDL3.so` de Linux no sirven: hay que compilar SDL3 con el NDK, y su código fuente trae además las clases Java (`SDLActivity`) que la APK necesita. Es el tarball de SDL 3.4.18 (~10 MB, GitHub de libsdl-org), la misma versión y SHA256 que `scripts/linux-sdl3.sh`.

## An1: el juego arranca en un teléfono (2026-12-14)

**Probado en un Redmi Note 12 (Android 15, Mali-G57 MC2, OpenGL ES 3.2):** la APK carga `libdivagame.so`, crea el contexto ES y el juego llega al aviso de autoguardado a **43–58 FPS** (escala 2, sin medir más; eso es An6). Sale apaisado y con la proporción correcta.

Cómo se arma, todo desde Windows:

1. **SDL3** con el NDK (de `tools/sdl3-src`, el tarball de 3.4.18):
   ```
   cmake -S tools\sdl3-src\SDL3-3.4.18 -B build\android-sdl3 -G Ninja -DCMAKE_TOOLCHAIN_FILE=<ndk>\build\cmake\android.toolchain.cmake ^
       -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-26 -DCMAKE_BUILD_TYPE=Release -DSDL_TEST_LIBRARY=OFF
   ninja -C build\android-sdl3
   ```
2. **`libdivart.so`** (el runtime y el host, con OpenGL ES 3): el mismo `cmake` sobre el repo en `build\android`, con `-DANDROID_PLATFORM=android-29` y `-DSDL3_DIR=build\android-sdl3`; `ninja -C build\android divart`. Con `ANDROID`, `CMakeLists.txt` solo arma esa biblioteca, con todo el runtime dentro (`WHOLE_ARCHIVE`) para que `libdivagame.so` encuentre sus `psp_*`. El fork compila `render_gl.c` con `PSPRECOMP_GLES` y enlaza `GLESv3` (parche `0032`).
   - **Android 11 (API 30) como mínimo:** el permiso «Acceso a todos los archivos» (`Environment.isExternalStorageManager`) existe desde ahí; en Android 10 la app se cerraba al abrirla. El runtime pide la 29, por `timespec_get`.
3. **La APK**, sin Gradle: `scripts\android-apk.ps1` (javac de las clases Java de SDL y `src/android/java/.../DivaActivity.java`, d8, aapt2, las dos `.so`, zipalign y apksigner). Sale `build\android-apk\DivaExtendRecomp.apk`, 2,6 MB. La versión sale de la última etiqueta de git y el `versionCode` de ella (0.10.6 → 1006). Las `.so` van sin símbolos, y el script se detiene si alguna lleva el nombre de usuario.
   - **De pruebas** (sin opciones): clave de depuración y depurable, para `run-as` y `bench-android.ps1`.
   - **Para publicar:** `scripts\android-apk.ps1 -Keystore $env:USERPROFILE\.android\divaextend.jks`, en una terminal: apksigner pide la contraseña (o la lee de `DIVAEX_KS_PASS`). No es depurable. La clave (alias `divaextend`, `CN=DivaExtendRecomp`, RSA 4096, 100 años) es solo del dueño del repo y nunca va a git. **Si se pierde, ninguna APK nueva podrá instalarse encima de las publicadas.** Android no deja instalar una firma sobre la otra: pasar de la de pruebas a la de publicar exige desinstalar, lo que borra la carpeta privada (no `/sdcard/DivaExtendRecomp`).
4. **El juego:** `diva_launcher.exe --export-android build\android-export` (An5).
5. **FFmpeg** (para los videos; opcional): `wsl -d Ubuntu -- bash scripts/ffmpeg-android.sh` y copiar `~/ffmpeg-android/out/ffmpeg/{lib,include}` a `build\android-ffmpeg`; el `cmake` de `build\android` lleva entonces `-DPSPRECOMP_FFMPEG_INCLUDE=build/android-ffmpeg/include`, y `android-apk.ps1` mete las `.so` que encuentre.

**Arranque en el teléfono** (`src/host/main.c`, `__ANDROID__`): SDLActivity llama a `SDL_main` de `libdivart.so` sin argumentos. El host busca el juego en la carpeta privada de la app (`/data/data/<paquete>/files`) y, si no está, en la compartida (`Android/data/<paquete>/files`); escribe el registro en `log.txt` de la compartida (`adb shell cat`). Copia `lib/libdivagame.so` a la carpeta privada, la deja de solo lectura (Android 14 lo exige) y la carga con `dlopen`; el enlazador de Android resuelve sus `psp_*` en `libdivart.so`, ya cargada. Siempre apaisado (`SDL_HINT_ORIENTATIONS`).

**Lo que costó:**
- **Xiaomi** no instala por USB hasta activar «Instalar vía USB» en las opciones de desarrollador.
- **Lo que copia `adb push` a `Android/data/<paquete>` es de `shell`, y la app no lo puede leer** (tampoco si se copia después de instalarla). Y `run-as` no ve el almacenamiento compartido. Para las pruebas los datos van a la carpeta privada con `run-as` (por eso la APK es depurable):
  ```
  adb shell "run-as <paquete> mkdir -p files; cd /sdcard/Android/data/<paquete>/files && tar -cf - game lib | run-as <paquete> tar -xf - -C files"
  ```
  Para los jugadores, la app lee la carpeta `DivaExtendRecomp` de la memoria del teléfono (An3).

## An4: controles táctiles (2026-12-14)

- **Qué hay:** cruceta a la izquierda, △○×□ a la derecha (a media altura, donde caen los pulgares), L y R arriba en las esquinas, Select y Start abajo en el centro. Son anillos blancos semitransparentes con el símbolo en su color, y se iluminan mientras se tocan (parche `0033`).
- **Cómo:** `src/touch.c` del fork lee los dedos de SDL (hasta 10 a la vez) y suma sus botones a los del mando y el teclado en `window.c`. Las posiciones van en alturas de pantalla, así que miden lo mismo en cualquier teléfono. Un dedo pulsa todo botón a menos de 1,3 radios: uno entre dos botones pulsa los dos, como en las notas dobles.
- **El dibujo:** `touch.c` pinta la imagen en la CPU, a la mitad de la resolución de la pantalla, y solo cuando cambia (otro tamaño u otros botones pulsados). `render_gl.c` la sube a una textura y la pone encima de todo con un programa propio. Solo en Android.
- **Probado** en el Redmi Note 12: tocar ○ pasa del aviso de autoguardado a la pantalla de título. Con y sin botones da los mismos FPS (29–33 en la pantalla de título, comparado en A/B).
- **Falta:** moverlos o cambiar su tamaño, esconderlos con un mando conectado y la vibración al tocar.

## An6: rendimiento (2026-12-14)

**Medida:** `scripts\bench-android.ps1`, lo mismo que `bench.ps1` en el teléfono: partida nueva aparte (`game/bench` en la carpeta privada) → «ねこみみスイッチ» NORMAL, FPS de 150 a 160 s y CPU por hilo leída de `/proc` con adb. Las variables de prueba llegan al juego en `env.txt` (carpeta privada; `SEGUNDOS`, `DATOS` y cualquier `DIVAEX_*`/`PSPRECOMP_*`).

Redmi Note 12 (Helio G96: 2 A76 a 2,05 GHz y 6 A55 a 2,0 GHz; Mali-G57 MC2), escala 2 con suavizado:

| Cambio | FPS en la canción | Lo que más CPU gasta |
|---|---|---|
| An1 tal cual | 5–13 | `mali-utility-worker` (el controlador), 52 % |
| Vértices en almacenamiento nuevo por dibujo (parche `0034`) | 53–55 | `host GE` 47 %, `user_main` 44 % |
| Más los núcleos rápidos | **59,8–59,9** | `host GE` 21 %, `user_main` 20 % |

- **El controlador de Mali copiaba el búfer de vértices entero** (4 MB) cada vez que se escribía en una parte que la GPU aún podía leer (`glBufferSubData`), unas 20 veces por imagen. En el PC eso no cuesta; en el teléfono era todo el tiempo de la imagen, y por eso daba lo mismo la escala (escala 1: 5,8 FPS). En ES cada dibujo recibe ahora almacenamiento nuevo (`glBufferData`), que ahí no cuesta nada. En el PC no cambia nada.
- **Núcleos rápidos:** el hilo principal del juego y el del GE se turnan, así que el límite es lo rápido que va un núcleo, y un A55 va a la mitad que un A76. El host se queda en los núcleos de frecuencia máxima (`android_fast_cores` en `main.c`; los hilos que crea después lo heredan). `DIVAEX_TODOS=1` lo quita.
- **Hilos con nombre** en Linux y Android (`pthread_setname_np`), para saber cuál pesa.
- **Toda la prueba** va a 59–60 salvo las cargas (56–57). (La temperatura anotada aquí, 62–64 °C, no era fiable: `bench-android.ps1` leía la que Android tenía guardada; corregido el 2026-12-27.)
- **Falta:** una partida larga (¿baja al calentarse en los dos núcleos rápidos?), y otros teléfonos: con un solo núcleo rápido, o todos iguales, la regla deja lo que haya.

## An3: la carpeta del juego, los ajustes y salir de la app (2026-12-14)

- **El botón «Android» del launcher** (junto a «Elegir ISO» y «Partidas», activo con el juego preparado): explica los pasos, borra la exportación anterior y exporta a `Android\DivaExtendRecomp` junto al launcher. Usa el mismo disco, así que `game\jp` va con enlaces duros y no ocupa más. Al acabar abre la carpeta. Es lo mismo que `--export-android <carpeta>`.
- **La carpeta:** el jugador copia la carpeta de «Exportar para Android» a la memoria interna con el nombre **`DivaExtendRecomp`** (`/sdcard/DivaExtendRecomp`, junto a Download). Para leerla, la app pide **«Acceso a todos los archivos»** (`MANAGE_EXTERNAL_STORAGE`): `DivaActivity.java` abre esa pantalla de Ajustes si no tiene el permiso. Sin el juego, el host muestra un aviso (español e inglés) y vuelve a mirar una vez. El registro queda en `DivaExtendRecomp/log.txt`, y el de la partida anterior en `log-prev.txt`. La carpeta privada de la app sigue teniendo prioridad, para las pruebas (`bench-android.ps1`).
  - Se eligió eso y no el selector de carpetas de Android (SAF) porque el runtime lee el disco con rutas y `fopen`; con SAF habría que copiar 1,8 GB a la carpeta privada. El permiso no vale para Google Play, pero la APK no va ahí.
- **El idioma:** el host lee `idioma` de `game/data/settings.ini` (lo pone el launcher del PC) y, si se exportó, arranca `game/lang/<idioma>/eboot.reloc.elf` con su `disc`. Probado con es-MX.
  - **La exportación ocupaba 1,8 GB por idioma:** en el PC los archivos de `game/lang/*/disc` iguales a los de `game/jp` son enlaces duros, pero al copiarlos al teléfono son copias enteras. `--export-android` limpia antes los idiomas (`prune_langs`) y ahora son 19–22 MB cada uno. De los idiomas de fans (~500 MB cada uno) solo exporta el elegido.
- **Los ajustes:** los mismos de `settings.ini`, con dos excepciones en Android: siempre pantalla completa, y **escala 3 como máximo**. Medido con `bench-android.ps1` en el Redmi Note 12: escala 3, 60,0 FPS en la canción; escala 4 (lo habitual en el PC), 49,1.
- **Salir y volver:** Android quita la superficie de la ventana mientras la app está en segundo plano y da otra al volver. El hilo del GE suelta el contexto GL y espera en su siguiente presentación (`psp_window_hold`, parche `0035`); con él se para el juego, que espera al GE. SDL pausa el sonido. Al volver, el contexto toma la superficie nueva en la primera presentación, aunque no se haya parado. Probado varias veces seguidas: la imagen, el sonido y los controles vuelven.
- **Falta:**
  - ~~Los videos se veían negros~~: resuelto con FFmpeg para Android (ver abajo).
  - ~~El botón «atrás» cerraba la app sin preguntar~~: desde el 2026-12-27 abre los ajustes (ver abajo).
  - Una copia vieja de 2,2 GB que dejó `adb` en `Android/data/<paquete>/files` y la app no puede leer: se puede borrar del teléfono.

## Control, FPS y videos (2026-12-14)

- **Control:** probado con un Switch Pro Controller por Bluetooth, sin tocar nada. Los botones táctiles se esconden al conectar un control o pulsar uno de sus botones, y vuelven al tocar la pantalla o al desconectarlo (`psp_touch_hide`, parche `0036`).
- **FPS en el registro:** cada 10 s, `[fps]` con los FPS, el cuadro más largo y cuánto tarda presentar (solo en Android).
  - En una partida de ~10 min con el control: 59,2 FPS de media, sin caídas grandes. Pero casi cada 10 s hay de 2 a 5 cuadros que se quedan el doble (~35 ms): pequeños tirones. Presentar tarda 1,1 ms, así que las imágenes no se amontonan para la pantalla (no es de ahí el retraso que se notó al pulsar).
  - Una causa era que el reloj del juego (59,94 Hz, el de la PSP) y la pantalla (60 Hz) no se sincronizaban: resuelto con el vsync de Android (ver abajo). La otra, que el juego mismo pierde imágenes en los momentos pesados, sigue.
  - El teléfono llegó a «throttling moderado» de Android (carcasa a 45,9 °C, el núcleo rápido a 1,86 GHz en vez de 2,05).
- **Videos:** FFmpeg 8.1.3 compilado para Android en WSL (`scripts/ffmpeg-android.sh`: clang de Ubuntu con el sysroot y el compiler-rt del NDK de Windows). Solo lo que usa el juego: los decodificadores H.264, ATRAC3+ y MP3, y para la música propia del modo Edit avformat, swresample y los formatos de audio comunes. Son 4 `.so`, 3,3 MB; la APK pasa a 5,3 MB. En Android se cargan como `libavcodec.so`, sin número de versión (`mpeg.c`). Probado: el video de demostración se ve y suena; va a 30 FPS.
  - El código fuente es el tarball oficial, con la firma comprobada (clave de publicación de FFmpeg `FCF9 86EA 15E6 E293 A564 4F10 B432 2F04 D676 58D8`). Es LGPL y se compila sin `--enable-gpl`.

## El reloj del juego, al ritmo de la pantalla (2026-12-14)

- **Antes:** los vblanks del juego salían de un reloj propio de 59,94 Hz, sin relación con los refrescos de la pantalla (60 Hz). Se desfasaban poco a poco y, cuando caían cerca del refresco, una imagen llegaba tarde y otra se veía dos veces.
- **Ahora:** un hilo del host recibe los refrescos del Choreographer de Android (`AChoreographer_postFrameCallback64`, `main.c`) y se los pasa al runtime (`psp_display_vsync`, parche `0037`). Si el juego pide el ritmo de la pantalla (±1 %), sus vblanks caen 2 ms después de cada refresco (`PSPRECOMP_VSYNC_PHASE_US` para cambiarlo). `DIVAEX_SIN_VSYNC=1` vuelve al reloj propio. En el turbo, o con otro ritmo, no cambia nada.
- **Medido** con `bench-android.ps1`, la misma canción en A/B (el registro `[fps]` cuenta las imágenes que se vieron dos veces):

| | FPS de 150 a 160 s | Imágenes dobles en la partida |
|---|---|---|
| Reloj propio | 59,2 | 69 |
| Con el vsync | 59,8 | 47 |

- **Lo que queda es del propio juego:** en los momentos pesados de la canción (140–145 s) pierde imágenes él mismo, en las dos pruebas por igual: 273 imágenes en 297 vblanks. Ahí una imagen tarda más de 16,7 ms entre el hilo principal y el GE. Para eso hay que seguir optimizando (An6).
- **`bench-android.ps1` estaba roto desde An3:** el juego ya no estaba en la carpeta privada y no leía `env.txt`, así que medía la pantalla de título. Ahora `env.txt` (y `DATOS`) se leen siempre de la carpeta privada, y el script lee el registro de donde esté el juego. La medida «60,0 FPS con el teléfono caliente» de esa tarde no valía. Las de escala 3 y 4 (An3) son de antes y sí valen.

## memcpy y memset nativos: medidos y descartados (2026-12-16)

- **El perfil** (simpleperf, momento pesado de la canción, ~137 s): `user_main` al 100 % de un núcleo durante 1,2 s; el `memcpy` del juego (`0x089C761C`, byte a byte) era el 11,9 % y el `memset` (`0x089C7920`) el 7 %. Para ver nombres: volver a enlazar `libdivagame.so` sin quitar símbolos y usar `llvm-nm -S` (llvm-symbolizer daba nombres equivocados).
- **La prueba:** un hook a la entrada de cada uno hacía la copia de una vez con `memmove`/`memset` y dejaba `$a2` en 0. En la PC, la imagen era la misma.
- **En el teléfono (A/B, escala 3, en frío):** 59,8 → 60,1 FPS, 55 → 49 imágenes dobles, CPU total 86,7 → 83,4 %, y en 140–145 s 7 frente a 9 flips perdidos. Todo dentro del ruido: el momento pesado no mejora. Se quitó.

## Llamadas directas (`-Bsymbolic`): medidas y descartadas (2026-12-27)

- **La idea:** en `libdivagame.so`, 8475 funciones se llaman a través de la PLT. Enlazar con `-Wl,-Bsymbolic` las deja en 48, sin recompilar.
- **La medida:** 6 partidas alternadas en el Redmi Note 12 con la APK publicada, 60 s cada una (dos vueltas de «ねこみみスイッチ» → resultados). Ciclos por hilo, de `/proc/<pid>/task/<tid>/time_in_state`, que no dependen de la frecuencia.

| | Hoy | `-Bsymbolic` |
|---|---|---|
| `user_main`, millones de ciclos por segundo | 448, 392, 370 | 392, 359, 368 |
| `host GE` (su código no cambia: es el control) | 530, 472, 447 | 471, 453, 462 |
| FPS de media | 58,7 / 58,9 / 57,0 | 58,8 / 58,8 / 58,6 |

- **Resultado:** `user_main` baja un 7 %, pero `host GE` también baja un 4 % sin haber cambiado: la ganancia real sería de ~3 %, menos que la variación entre partidas, y los FPS no cambian. No se añadió.
- **No se midió** el momento pesado (140–145 s): los toques por adb fallan la canción a los pocos segundos.

## Ajustes en el teléfono y pantalla ancha (2026-12-27)

- **«Atrás» abre los ajustes** (`AjustesActivity.java`): gráficos (OpenGL ES o Vulkan), resolución (1× a 3×), FPS (30, 60 o los de la pantalla en las canciones), volumen, opacidad de los botones, idioma y pantalla ancha. El juego se para como al salir de la app. Los botones son «Guardar y reiniciar», «Volver al juego» y «Salir»; «atrás» desde ahí también vuelve. Sin «Guardar y reiniciar» solo se guarda la opacidad de los botones.
  - **La tecla:** SDL se queda «atrás» en su vista y `onBackPressed` no se llama nunca. `DivaActivity.dispatchKeyEvent` la recoge antes (salvo la de un control, que es del juego). Sobra `SDL_HINT_ANDROID_TRAP_BACK_BUTTON`, que se quitó de `main.c`.
  - **Otro proceso:** la pantalla corre en `:ajustes`. El juego solo puede arrancar una vez por proceso, así que «Guardar y reiniciar» cierra el suyo y lo abre de nuevo, y «Salir» lo cierra. «Salir» quita antes la tarea entera (`AppTask.finishAndRemoveTask`): si queda `DivaActivity` debajo, Android vuelve a abrir el juego al morir su proceso.
  - **`settings.ini`:** `AjustesIni.java` cambia solo las líneas de esas siete claves. Comentarios, orden y demás claves quedan igual, byte a byte. Escribe en `settings.ini.tmp` y luego lo cambia de nombre. `android-apk.ps1` corre su prueba (`src/android/test/PruebaAjustesIni.java`) cada vez que arma la APK.
  - **Idiomas:** el japonés, los que trae la APK y las carpetas de `game/lang` que tengan `eboot.reloc.elf`, con el nombre de su `lang.ini` (ver «La app se actualiza desde el teléfono»).
  - **Textos** en `src/android/res/values*/strings.xml`: español, inglés, portugués y japonés; con otro idioma en el teléfono, inglés.
- **Modo Edición:** la lista de ediciones y el teclado, que en la PSP pone el sistema, son un cuadro de Android (`DivaActivity.preguntar`, llamado desde `src/host/dialogos.c`). El juego espera a que se conteste. Tocar fuera no lo cierra (un segundo toque en ○ caía ahí y se perdía lo escrito), y el teclado se abre solo. Probado en el Redmi Note 12 (2026-12-29): crear una edición con un MP3 propio, guardar, reemplazar, cargar, borrar, escribir el nombre con «ñ» y acento, cancelar, y salir a Inicio con el cuadro abierto y volver.
- **Opacidad de los botones táctiles** (`opacidad_botones` en `settings.ini`, de 10 a 100; 50 si falta): vale con la pantalla ancha y sin ella, para los botones que no se tocan. El que se toca se ilumina como siempre y la zona de toque no cambia. El mínimo es 10 para que no desaparezcan. El parche `0039` la fijaba en 50 % solo con la pantalla ancha; ahora el host la da con `psp_touch_set_opacity` (parche `0040`).
  - **Se aplica al volver al juego, sin reiniciar** (2026-12-29, parche `0044`): la pantalla la guarda al dejarla, por donde sea (`onPause`), y el juego la relee al volver al frente (`on_return`, en `main.c`). Lo demás sigue pidiendo «Guardar y reiniciar».
  - Comparte fila con el volumen: con siete filas, la de la pantalla ancha quedaba fuera de la vista con la densidad del Redmi.
  - Probado en el emulador: sin la clave sale al 50 %, y al 100 y al 10 % se guarda y se ve al reiniciar. En el Redmi, más abajo.
- **Probado en el emulador** (Android 16 x86_64, que traduce la APK arm64; a 17–19 FPS, solo sirve para esto): abrir con «atrás», volver, guardar y reiniciar (escala, volumen, idioma y pantalla ancha llegan al registro del juego), abrir otra vez y los cuatro idiomas.
- **La fila «Gráficos», también en el emulador:** guarda `renderizador`, el juego lo lee al reiniciar y se vuelve a OpenGL ES igual. Las seis filas caben con la densidad del Redmi (440). El emulador no sabe crear el dispositivo Vulkan (`vkCreateDevice failed (-3)`), así que el juego pasa solo a OpenGL: **ahí no se prueba Vulkan**. Al cerrar después el juego se cae el emulador entero, también con `am force-stop`; no es de los ajustes.
- **Probado en el Redmi Note 12** (Android 15, 2026-12-27):
  - La 0.10.10 publicada, instalada encima de la 0.10.9: arranca, «atrás» no la cierra y aparece `log-prev.txt`.
  - La primera 0.11.0 firmada: los ajustes, «Volver al juego», cambiar a Vulkan (`Mali-G57 MC2, Vulkan 1.3` en el registro) y volver a OpenGL ES, los botones a media opacidad con la pantalla ancha en los dos motores, y salir de la app y volver, con Vulkan también a media canción. Al cerrar después de usar Vulkan no se cae nada.
  - **Fallo encontrado:** «Salir» volvía a abrir el juego, con los dos motores. Corregido como se dice arriba y probado en el emulador (antes se reabría 3 de 3 veces; ahora se cierra 3 de 3).
  - **La 0.11.0 final** (con los arreglos de «Salir» y de la cola de audio de `audio_out.c`), con OpenGL ES y con Vulkan:
    - «Salir» cierra el juego 3 de 3 veces con cada motor y no se reabre.
    - Al volver a la app, y con «Volver al juego», la cola de audio de los menús queda en 25–55 ms (antes, casi 1 s durante más de un minuto), con un recorte por cada voz que sonaba.
    - Más de un minuto en los menús sin tocar nada: ningún recorte.
    - Una canción en marcha con OpenGL ES y pantalla ancha: 55–60 FPS, botones a media opacidad y la cola en 23–65 ms, también al volver.
  - **La 0.11.0 con la opacidad y los idiomas con paleta** (la definitiva, SHA-256 `8741d08b…`):
    - Opacidad: 50 % sin la clave, y 10 y 100 % guardados desde los ajustes, con OpenGL ES y con Vulkan, repartidos entre pantalla ancha y normal. El botón que se toca se ilumina entero.
    - *孤独の果て* en español, OpenGL ES y pantalla ancha: la tabla de rangos (△), «NOT CLEAR…», y los resultados con sus números y el rango. Ningún «first bad access» en el registro.
    - Esa canción, sin capturas de por medio: 55–58 FPS con el teléfono caliente (46 °C en la superficie) y la cola de audio en 28–41 ms, sin recortes. En los menús, 60 en frío y 45–52 a ratos en caliente.
    - **Visto de paso** (corregido en la 0.11.1 y comprobado aquí: `docs/progreso.md`, 2026-12-28): en los resultados, el botón resaltado dibuja su texto en inglés (RETRY, HELP ITEM, RETURN, de `menu_result.png`) encima del español (de `result_win_nm.png`), y «OBJ. AYUDA» casi no se lee. Con la pantalla ancha, al entrar los resultados los números y las estrellas salen corridos durante un segundo, hasta que acaba la animación. En los menús, unas chispas del fondo llevan un cuadro negro alrededor; ya pasaba con los idiomas viejos.
  - **La opacidad sin reiniciar** (app de pruebas, 2026-12-29), siempre en el mismo proceso:
    - Cambia al volver con «Volver al juego», con «atrás» y saliendo a la pantalla de inicio; en los logos, antes de una canción y con la canción sonando. Con Vulkan se probó solo en los logos, con «Volver al juego».
    - Un cambio de volumen hecho a la vez no se guarda, y si no se mueve la opacidad no se toca `settings.ini`.
    - «Guardar y reiniciar» guarda todo y abre el juego de nuevo; «Salir» guarda la opacidad, cierra y no se reabre.
  - **Sin probar:** una canción entera, y el sonido de oído (todo sale del registro).
- **El emulador sin Android Studio:** basta un `config.ini` con `image.sysdir.1=system-images\android-36\google_apis_playstore\x86_64\`, y `emulator -avd <nombre> -no-window` con `ANDROID_AVD_HOME` en una carpeta temporal. El permiso de archivos se da con `adb shell appops set <paquete> MANAGE_EXTERNAL_STORAGE allow`.

## La app se actualiza desde el teléfono (2026-12-29)

- **El aviso** (`Actualizador.java`): al abrirse, la app mira el último Release de GitHub, como el launcher. La primera vez que ve una versión pregunta; después sale un mensaje corto y queda el botón «Actualizar a …» en los ajustes. Sin internet no dice nada.
- **La instalación:** descarga la APK a la caché, con avance y «Cancelar», comprueba su SHA-256 con el que da GitHub y abre el instalador de Android, que solo acepta la misma firma. La primera vez pide permitir que la app instale aplicaciones; Google Play Protect puede ofrecer analizarla, como con cualquier APK.
  - El instalador lee la APK de una dirección `content://`, así que la clase es también un `ContentProvider` mínimo (sin androidx no hay `FileProvider`).
  - `FLAG_ACTIVITY_CLEAR_TASK`: sin él, si se salía a medias desde la página del permiso, «Actualizar» volvía a enseñar esa página y no la pregunta.
  - `ACTION_INSTALL_PACKAGE` y no `ACTION_VIEW`: con `VIEW` también se ofrecen otras apps que dicen abrir APK, y Android pregunta con cuál. Está en desuso desde Android 10, pero sigue en la 16; si faltara, se usa `VIEW`.
  - `moveTaskToBack` al abrir el instalador: Android cierra la app al instalar y, si es lo que se ve detrás, la pantalla gira de horizontal a vertical justo entonces. El instalador se reinicia a medias y puede decir «No se instaló la app» aunque sí se instaló (en el Redmi, 1 de 2 veces). Con la app ya al fondo no gira nada. Si se cancela, queda la pantalla de inicio y el juego sigue abierto.
- **Cuándo sí hace falta el PC:** `libdivagame.so` (el juego exportado) y `libdivart.so` (la app) comparten las cabeceras de psprecomp y `hooks.txt`. `android-apk.ps1` guarda sus huellas en `assets/juego.txt`; si las de la versión nueva son otras, la app avisa antes de instalar de que hay que exportar otra vez. De la 0.10.7 (la primera con APK) a la 0.12.0 son las mismas.
- **Las traducciones se arman en el teléfono:** la APK lleva `lang/` y `fonts/` (pesa 4,4 MB en vez de 2,7). Antes de arrancar, `android_build_lang` (`main.c`) arma el idioma elegido si falta o si la app se instaló después que él (`DivaActivity.getArguments` pasa la hora). Así las frases nuevas llegan con la app, y en los ajustes salen todos los idiomas aunque no se exportaran.
  - El código es el de `divaex`, que pasó a `src/lang/build.c`. Escribe en `.tmp` y cambia el nombre: si algo falla queda el idioma anterior y se intenta otra vez al abrir.
  - Con un juego preparado desde una ISO traducida no se arman ni se ofrecen: las tablas traducen el texto japonés. Se sabe por `base.txt`, que `divaex` deja en `game/data` y el launcher de Windows en `game/data/launcher`.
- **Al armar la APK en Windows:** `aapt2 link -A` guarda las subcarpetas con `\` y sale un ZIP inválido, así que los `assets` los añade Python; y las clases ya no caben una por una en la línea de órdenes de `d8`, van en un `.jar`.
- **Probado en el emulador** (Android 16), con una app de pruebas y un GitHub simulado en este equipo: aviso, «Ahora no», mensaje corto, botón de los ajustes, cancelar, archivo alterado, error 404, sin conexión, permiso a medias, versión que obliga a exportar, y la actualización entera de 0.12.0 a 0.12.1 con el juego en la carpeta privada y en `/sdcard`: la frase cambiada sale en el juego y los ajustes se conservan. Los textos, en los cuatro idiomas. Elegir un idioma sin exportar lo arma. Contra el GitHub de verdad: ofrece la última versión, la descarga y la huella coincide.
- **Probado en el Redmi Note 12** (Android 15, HyperOS), con la misma app de pruebas, el mismo GitHub simulado y el juego en su carpeta privada: aviso, descarga, permiso, Play Protect e instalación. Tres actualizaciones: 0.12.0 → 0.12.1 → 0.12.3, y 0.12.5 → 0.12.6 ya con `moveTaskToBack`. La frase cambiada sale en el juego, la traducción se arma en unos 5 s, y los ajustes y las partidas quedan idénticos.
  - De aquí salieron `INSTALL_PACKAGE` y `moveTaskToBack`. Con ellos se repitió en el emulador: desde el aviso, desde los ajustes, cancelando en el instalador y dejando el permiso a medias.
  - La APK firmada de la 0.12.0, encima de la que tenía y con el juego en `/sdcard/DivaExtendRecomp`: rehace la traducción en 4,6 s, el juego sale en español a 60 FPS, los ajustes y las partidas siguen iguales, y con la 0.11.1 como última publicada no avisa de nada. En los ajustes salen los cuatro idiomas (solo se exportó español) y ningún botón «Actualizar»; «Volver al juego» y «Salir» van bien, y al abrirla otra vez no rehace la traducción.
  - Los idiomas, armados sueltos, tardan de 3,9 a 4,5 s. Español e inglés salen iguales a los del PC, byte a byte; en portugués cambian 13 puntos de 2 de las 74 imágenes, por el redondeo de ARM.
  - Con la 0.12.0 ya publicada, el `Actualizador` de la APK firmada contra el GitHub de verdad, lanzado con `app_process` y sin instalar nada: con la 0.12.0 calla, con una versión anterior avisa, baja la APK (1,1 s), la huella coincide y el juego exportado sirve. La terminal de adb no tiene red en este teléfono: hizo falta un túnel con `adb reverse`.
- **Sin probar:** los instaladores de otras marcas, y una actualización entera de la app firmada desde GitHub: la primera será la versión que siga a la 0.12.0.
