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

## Lo que falta, por fases

| Fase | Trabajo | Necesita |
|---|---|---|
| **An1** | Probar en un teléfono que la APK mínima carga `libdivagame.so`, crea el contexto ES y arranca el juego | **Descargar el NDK y el SDK de Android** (~2–3 GB) y un teléfono arm64 con depuración USB |
| **An2** | Renderizador para ES 3 (tabla de arriba) | An1 para probarlo |
| **An3** | Host: carpetas de Android, ciclo de vida (pausar al salir de la app), pantalla completa, sonido (ya es SDL3) | An1 |
| **An4** | **Controles táctiles** en pantalla (cruceta y △○×□), además de los mandos Bluetooth (SDL3 ya los lee) | An1 |
| **An5** | «Exportar para Android» en el launcher y en `divaex` | Se puede hacer ya, sin teléfono |
| **An7** | Preparar en el teléfono: Zig y nuestras herramientas dentro de la APK, cola de compilación con pausa por temperatura y reanudación | An1 |
| **An6** | Rendimiento: en el PC el juego usa ~17–23 % de un núcleo a 60 FPS; un móvil de gama media debería bastar a 30 FPS, quizá a 60. Solo se sabe midiendo | An1 |

**Pantalla ancha:** ya funciona (fase G) y le viene bien a los teléfonos (19,5:9 y más).
