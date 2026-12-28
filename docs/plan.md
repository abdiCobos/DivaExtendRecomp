# Plan: DLC, idiomas, 60 FPS y mods

Escrito el 2026-11-28. El detalle de cada hallazgo está en `docs/progreso.md`.

## Principios

- **El usuario trae sus archivos.** El launcher no descarga ni enlaza contenido: DLC, parches de traducción y mods llegan de fuera, y el launcher solo los valida y organiza.
- **Nada de eso va a git** (`game/`, `dlc/`, `parche*/`, `*.EDAT`, `*.xdelta` y `*.ppf` están en `.gitignore`).
- **Nunca se modifica el juego ni la partida.** Todo se aplica como «sustitutos» que carga el port.
- **La lógica va aparte de la interfaz,** en módulos C sin Win32 (`src/dlc/`, `src/lang/`) y con prueba propia, para reutilizarla en Android.

## Fase A. DLC: pestaña en el launcher

**Lo que se sabe:**
- **Ruta y formato:** el juego importa `ms0:/PSP/GAME/ULJM05681/<B–H>/NNN.EDAT`. En circulación son CPK sin cifrar, y el port ya los lee (parche 0019).
- **Contenido por carpeta:**

  | Carpeta | Contenido |
  |---|---|
  | B | Canciones (datos y chart) |
  | D | Audio de esas canciones |
  | C | Módulos |
  | E | Temas del cuarto |
  | F, G, H | Ítems del cuarto (suelo, estante, pared) |

- **Dentro de cada archivo:** `00_attest.txt` lleva su carpeta y número, y `01_name.txt` el nombre (Shift-JIS).
- **Números escasos:** el paquete de la comunidad trae 274 `.EDAT` para solo 85 números, y 32 pisan el DLC oficial.

**Fases:**
- **A0. Investigación. ✅ Hecha (2026-11-28):** cupos B 25, C 51 (el C/051–094 de 2nd no se lee), E–H 26. Borrar un archivo ya importado es seguro (error limpio al jugarlo). Renumerar cambiando `00_attest` funciona.
- **A0, preguntas originales:**
  - Cupo de números por carpeta. En B el juego revisa 000–024.
  - Qué pasa si falta un archivo ya importado.
  - Si basta con reimportar.
  - Si se puede cambiar el número de un mod reescribiendo su `00_attest`.
- **A3 (pendiente, grande). Importar sin pasar por el menú del juego.** La importación copia los datos del DLC dentro de la partida (`docs/progreso.md`, 2026-11-28). La vía segura es llamar a la rutina del juego (`0x0896291C`) sin su pantalla; escribir la partida desde el launcher se descarta.
- **A1 y A2. ✅ Hecho (2026-11-28):** pestaña «DLC» con biblioteca, activar/desactivar, renumeración automática y adopción de lo ya instalado. Detalle en `docs/progreso.md`.
- **A1, descripción original:**
  - **Biblioteca:** en `game/data/dlc/<paquete>/`. Acepta carpetas o zips (con el `tar.exe` de Windows) y copia solo `ULJM05681/<B–H>/NNN.EDAT` válidos (CPK cuyo `00_attest` coincide con la ruta). Todo lo demás se ignora: `.prx`, `.txt`, `.url`.
  - **Lista:** por tipo, con el nombre leído del archivo, una casilla y el número que ocupa.
  - **Choques:** se elige uno por número.
  - **Aplicar:** enlaces duros en `ms/PSP/GAME/ULJM05681`, y aviso de importar en el juego.
- **A2.** Mover un mod a un número libre reescribiendo su `00_attest` (A0 confirmó que funciona). Así no hay choques.

## Fase B. Idiomas: paquetes de traducción

**Lo que se sabe** (con la traducción española de Wyrdgirn / R1K4RD, versiones 3.0 y 3.01):
- **Qué cambia:** dos CPK (`Diva2ExData.cpk` y `Diva2ExStarting.cpk`) y el EBOOT. En el EBOOT cambian unos 120 KB de textos en su sitio y casi nada de código:
  - 3.0: una instrucción en `0x0891273C`.
  - 3.01: además, cuatro `addiu a1,a1,…` en `0x0887AC14`, `0x0887C120`, `0x0887D2A0` y `0x089C2DB0`.
- **Ya funciona sin recompilar:** el port, cargado con la imagen del EBOOT español y los dos CPK, sale en español.
- **Parches xdelta:** se aplican con `tools/xdelta3` (3.2.2, Apache 2.0, aprobado por el usuario).
  - La ISO del usuario no es la base exacta del parche (MD5 distinto). Con `-n` (sin comprobar bloques) el resultado es válido: `Diva2ExData.cpk` sale idéntico al de la 3.0.

**Fases:**
- **B0. Instrucciones cambiadas. ✅ Investigada:** la de la 3.0 quita un límite de 37 canciones (hook en `0x08912740`). Las de la 3.01 mueven un puntero a texto y están en huecos de retardo. Detalle en `docs/progreso.md`.
- **B0, tareas originales:**
  - Con Ghidra: qué hacen las instrucciones cambiadas en el código. Las cuatro de la 3.01 parecen desplazamientos hacia textos.
  - Aplicarlas en el port con hooks que ajusten el registro, sin regenerar el C, y comprobarlo. Hoy corre la versión japonesa de esas instrucciones.
  - Comprobar las letras durante la canción.
- **B1 y B2. ✅ Hecho (2026-11-28):** `game\lang\<id>\` con `eboot.reloc.elf`, `disc\` (los archivos traducidos más enlaces duros a `game\jp`) y `lang.ini`. Selector «Idioma» e instalación desde un `.xdelta` (verificado ventana por ventana) o una `.iso` traducida. Pendiente: aplicar con hooks las instrucciones cambiadas (B0), y los parches cuya ISO base no coincide con la del usuario.
- **B1, descripción original:**
  - Contenido: carpeta `game/data/lang/<id>/` con `eboot.reloc.elf` (o solo el diff de textos), los CPK sustitutos y `lang.ini` (nombre, autores, versión, hooks de instrucciones).
  - Carga: el host recibe la imagen del EBOOT del idioma y monta los CPK sobre el disco japonés, sin copiar 1,7 GB.
- **B2. Launcher: «Idioma».**
  - Elegir un idioma instalado.
  - Instalar uno desde un parche `.xdelta`/`.ppf` del usuario: aplicarlo a una copia temporal, validar el resultado contra hashes conocidos, quedarse solo con los archivos que cambian y borrar la ISO temporal.
- **B3. Nuestra traducción es-MX / inglés** (plan del 2026-11-30). Mismo formato de paquete que B1: el launcher la arma en el equipo del jugador a partir de su ISO japonesa, así que funciona siempre, sin depender de parches de terceros.
  - **Qué hay que traducir** (inventario con `scripts/textinv.py` y comparando con la traducción 3.0):
    - **EBOOT:** unas 2 700 frases distintas de interfaz (~32 000 caracteres japoneses) desde `0x08BE8DD0`. Son menús, opciones, módulos, objetos, ayudas y mensajes. La 3.0 cambió 3 817 cadenas en su sitio, sin mover punteros, y solo 127 llenaron su hueco.
    - **`Diva2ExData.cpk`:** 8 texturas de la fuente (`font01–04`, `font12dot_01–04`) y unas 80 imágenes con texto, con sus `.txt` de coordenadas. **`Diva2ExStarting.cpk`:** `wng_01.png`.
    - **Fuera:** las letras de las canciones (~980 líneas) y los títulos de canciones se quedan como están. Traducir o transcribir letras reproduce obras protegidas.
  - **Método: texto en su sitio,** como la 3.0, en vez de enganchar las funciones de dibujo como ProjectDivaRecomp. Está probado en este juego y no necesita más ingeniería inversa. El límite es el hueco de cada frase, que en japonés es generoso (2 bytes por carácter); donde no quepa, se abrevia.
  - **Acentos:** á é í ó ú ñ ü ¿ ¡ (y lo que necesite el inglés) se escriben con los bytes de los kana de medio ancho (`A1–DF`), que el juego no muestra, y se dibujan en esas casillas de la fuente. Es el truco de la 3.0 y de ProjectDivaRecomp (`lang/letters.txt`).
  - **En git** solo va «dirección = traducción» (`lang/es-MX.txt`, `lang/en.txt`), sin una palabra del juego, más la descripción de las imágenes y una fuente libre (OFL). Las imágenes y la fuente traducidas se generan al preparar el juego.
  - **Fases:**
    - **B3.0. ✅ Inventario** (2026-11-30): `scripts/textinv.py` (tabla de trabajo en `build/lang_src/`, fuera de git).
    - **B3.1. ✅ Motor de textos** (2026-11-30) en C (`src/lang/`, con prueba): lee `lang/<código>.txt`, convierte los acentos a sus bytes, escribe cada frase en su hueco de una copia del EBOOT y avisa de las que no caben. El launcher genera `game\lang\<código>\` como en B1.
    - **B3.2. ✅ Fuente** (2026-11-30): `src/lang/font.c` compone las 16 letras de `letras.txt` en `font01.png` (casillas de 8×16) y `font12dot_01.png` (6×12).
    - **B3.3. ✅ CPK sustitutos** (2026-11-30, para `Diva2ExData.cpk`): `src/lang/cpk.c` añade los archivos al final y corrige su fila del TOC; `src/lang/png.c` lee y reescribe los PNG. Falta `Diva2ExStarting.cpk` (su imagen, en B3.5). Sirve también para los mods (fase D).
    - **B3.4. ✅ Primera pasada (2026-11-30): español de México e inglés** de las 2 421 frases del EBOOT (2 593 direcciones), con el glosario `docs/glosario.md`. Falta que el usuario revise el tono y ver en pantalla las frases partidas, las abreviadas y las de las cajas de diálogo.
    - **B3.5. ✅ Imágenes** (2026-12-02): cada imagen con texto se redibuja con la fuente libre según `lang/<código>_imagenes.txt`, y su índice `<imagen>_log.txt` se ensancha. Son 32 en español y 27 en inglés.
    - **B3.6. ✅ Launcher: elegir el idioma del juego** (2026-12-02). Español e inglés aparecen como idiomas incluidos y se arman al preparar el juego, sin parche ni ISO extra. Al pulsar JUGAR se rehacen si su traducción, la fuente o el launcher son más nuevos. Los textos de la interfaz van en una tabla dentro del launcher (`UI_EN`, con el texto en español como clave), no en `lang/<código>_launcher.txt`: con dos idiomas, un archivo era más código para lo mismo. El registro técnico de la preparación sigue en español.
      - **Selector «Idioma del juego»** en el launcher (el actual «Idioma», ampliado): Japonés (original), Español (México), English y las traducciones que instale el usuario. Se aplica al pulsar JUGAR.
      - **Primera vez:** viene elegido el idioma de Windows (español → Español (México); cualquier otro → English) y se puede cambiar.
      - **El launcher también en inglés:** hoy su interfaz solo está en español. Sus textos pasan a `lang/<código>_launcher.txt` y siguen el idioma elegido, para publicarlo fuera de los países hispanohablantes.
      - **Por qué en el launcher y no dentro del juego:** con el texto escrito en su sitio, cada idioma es otra imagen del EBOOT con sus CPK, y cambiarlo exige reiniciar el juego. El launcher ya es el paso previo a jugar y ya gestiona idiomas, DLC y opciones. Un menú dentro del juego, como el de ProjectDivaRecomp, necesitaría enganchar las funciones de dibujo de texto; queda como posible mejora.
    - **B3.7. Pruebas** pantalla por pantalla, y ajuste de lo que no quepa.
    - **B3.8. ✅ Portugués de Brasil** (2026-12-12): `lang/pt-BR.txt` y `lang/pt-BR_imagenes.txt`, con las mismas direcciones e imágenes que el español. 14 letras más en `lang/letras.txt` (à â ê ô ã õ ç y mayúsculas) que `src/lang/font.c` compone con acento grave, circunflejo, tilde y cedilla. Se arma con los demás idiomas incluidos; la primera vez se elige con Windows (o `LANG`) en portugués. Falta revisarlo pantalla por pantalla, como B3.7.
  - **Traducción:** la hace Claude en la sesión, y no se delega a Command Code, porque eso enviaría texto del juego fuera del equipo. La 3.0 de la comunidad sirve solo para comparar: reutilizar sus textos exige el permiso de sus autores.

## Fase C. Opción 60 FPS

**Lo que se sabe:** la variante «60fps» del parche cambia una sola instrucción, en `0x08ADC91C`: `lw a0, 0x1F8(s0)` pasa a `ori a0, zero, 1`.
- **Cómo funciona:** con el campo en 2, el bucle de presentación (función `0x08ADC840`) espera un vblank extra (`0x08BE83B8`), y el juego va a 30 FPS. Con 1 no espera.

**Fases:**
- **C0. ✅ Hecho:** `DIVAEX_60FPS=1` (hook `FPS60_HOOK`). 58–60 FPS, velocidad correcta y CPU del 16,6 % al 23,1 %.
- **C0, descripción original:** Hook en `0x08ADC920` que ponga `a0 = 1` cuando la opción esté activa. Si el C generado guarda ese registro en una variable local, hará falta otra vía.
- **C1. ✅ Medido (2026-11-28):** velocidad correcta, menús, DIVA Room y la iGPU Iris Xe a 59,9 FPS (escala 2).
- **C1, descripción original:**
  - Que la canción vaya a su velocidad: notas y audio sincronizados, el juicio de notas y la duración.
  - Los menús y el DIVA Room.
  - El costo de CPU y GPU, que casi se duplica, en el portátil de pruebas y en la iGPU.
- **C2. ✅ Hecho (2026-11-28):** interruptor «60 FPS» en el launcher (`60fps` en `settings.ini`, desactivado por defecto; `DIVAEX_60FPS` lo anula en las pruebas). También se añadió «VSync», que ya existía sin control. En los menús también va a 60.
- **C2, descripción original:** Casilla «60 FPS (experimental)», desactivada por defecto. Los equipos modestos y Android se quedan en 30.
- **C3. Más de 60 FPS para monitores de 120/144 Hz (pendiente, pedido en el issue 2 el 2026-12-09):** un usuario notó que con Tab (el avance rápido, refresco ×4) ve 144 FPS estables, y que en una canción el ritmo y el vídeo no cambian.
  - **Medido el 2026-12-09:** es así. Con 60 FPS y el turbo desde que empieza *ねこみみスイッチ*, el juego dibuja unas 240 imágenes por segundo (4 veces los comandos de GE) y la canción va a su velocidad: en los mismos segundos salen las mismas notas y escenas que sin turbo, y las dos pruebas pierden a la vez (hacia el segundo 8 de la canción). Las notas, el baile y el vídeo siguen al reloj real; lo que depende de los fotogramas son los menús, los logos y las cargas, que es para lo que sirve Tab.
  - **Idea:** en las canciones, subir el refresco a la frecuencia del monitor (con el hook de 60 FPS, que no espera el vblank extra). Fuera de ellas se queda en 59,94, porque los menús irían más rápido. No hace falta interpolar.
  - **Falta comprobar:** que el juicio de las notas (COOL/FINE) no cambie al pulsar a 144 Hz, las animaciones de la interfaz dentro de la canción (barra de vida, Chance Time, la tarjeta del título, los resultados), y el paso de una canción al menú sin un salto de velocidad. También cómo sabe el host que hay una canción (el renderizador lo sabe, `g_song_frames`) y la frecuencia del monitor (SDL).
  - **Prototipo (2026-12-09):** `DIVAEX_HZ=<n>` con 60 FPS (`src/host/main.c`, `turbo_poll`). El juicio de notas (`0x089BC2DC`) se llama desde `0x08902F0C` mientras suena la canción; en la pausa no se llama, y al perder o acabar y en los resultados viene de `0x08902564`. Solo lo primero cuenta como canción (con 200 ms de margen).
    - **Medido a 144 Hz:** 144 imágenes por segundo en la canción y las notas en el mismo sitio que a 60. Vuelve a 59,94 al pausar y al perder. Los resultados cuentan a velocidad normal: con la primera versión, que también contaba la otra llamada, iban 2,4 veces más rápido.
  - **Opción (2026-12-12):** `60fps = 2` en `settings.ini`: 60 en los menús y, en cada canción, los Hz del monitor donde está la ventana (`EnumDisplaySettings` en Windows, SDL en Linux; un monitor de 60 Hz se queda en 60). En el launcher, el selector «FPS» (que sustituye al interruptor «60 FPS») ofrece «30 (como la PSP)», «60» y «60 · 144 en canciones» (los Hz de su monitor); el último solo si pasan de 60. Una versión vieja lee el 2 como 1 (60 FPS). Probado en un monitor de 144 Hz con VSync: el contador marca 144 en la canción y 60 en los menús. El usuario lo confirmó jugando: se nota.
    - **Probado con autoplay (2026-12-12, `DIVAEX_AUTOPLAY=1`):** *ねこみみスイッチ* NORMAL entera, con Chance Time. A 60 FPS: PERFECT, 440 COOL. A 144 Hz: PERFECT, 437 COOL y 3 FINE, el mismo Chance Time (130 000) y los resultados a velocidad normal. Los FINE coinciden con dos tirones de la PC (en la prueba a 60 hubo seis, sin FINE por suerte), así que el juicio no cambia con los Hz. Esos tirones bajaban el refresco a 59,94 durante 0,14 s: el margen sin juicio pasa de 200 a 500 ms.
    - **Falta:** que alguien lo juegue a mano a 144 Hz. Si la ventana se mueve a otro monitor a mitad de canción, cambia en la siguiente.
  - **Si algo falla:** la vía cara es interpolar fotogramas en el renderizador.
  - Opción aparte, desactivada por defecto. Con el renderizador por software cuesta 4 veces más CPU, así que solo con OpenGL.

## Fase D. Cargador de mods

Una capa de archivos sustitutos sobre el disco (la misma de B1): charts, modelos, texturas y pantallas de carga de la comunidad, con activar o desactivar y orden de prioridad, como DivaModManager (Mega Mix+, GPL-3.0: solo ideas, nada de código).

- **D0. ✅ CPK virtual** (2026-12-07): junto a un archivo del disco puede ir `<archivo>.divaex`, un parche de tramos que el host superpone al leerlo (`src/host/overlay.c`, con el gancho de E/S que ya tenía psprecomp). Los idiomas lo usan para `Diva2ExData.cpk`: 12–16 MB en vez de una copia de ~520 MB. Es la base de los mods: un mod sería otro parche sobre el mismo CPK.

## Fase E. Opciones gráficas

Lo pidió la comunidad en Reddit (2026-12-07): «más opciones gráficas y filtro de texturas». Hoy hay renderizador, resolución de 1× a 8×, pantalla y «Suavizado». Este último solo filtra la imagen final al escalarla; las texturas usan el filtro que pide el juego, como en la PSP. Cada opción va en el panel del launcher y en `settings.ini`. Como tocan `render_gl.c`, van en un parche nuevo de psprecomp (`patches/`), como el de VSync.

- **E1. ✅ Hecho (2026-12-08, parche `0025`).** Filtro de texturas: «Como el juego», «Lineal (suave)» o «Píxel (nítido)». Se aplica donde el renderizador ya elige el filtro de cada textura (`GL_TEXTURE_MIN/MAG_FILTER`).
- **E2. ✅ Hecho (2026-12-08, parche `0025`; en el launcher es un interruptor que pide 16×, y `settings.ini` admite 2, 4, 8 o 16).** Filtrado anisotrópico (desactivado, 2×, 4×, 8× o 16×): el suelo y el escenario vistos en ángulo. Necesita la extensión `GL_EXT_texture_filter_anisotropic`; si la gráfica no la tiene, la opción no hace nada.
- **E3. Antialiasing MSAA** (desactivado, 2×, 4× u 8×): los bordes de los modelos. Es el más delicado, porque el juego dibuja en búferes intermedios que se copian y se leen como texturas. Hay que resolver el MSAA antes de cada lectura.
- **E4. Escalado de texturas tipo xBRZ:** por ahora no. Es el más caro y subir la resolución ya da casi toda la nitidez.

## Fase F. Linux nativo

Hoy el port solo funciona en Linux con Proton/Wine. El objetivo es un paquete `.tar.gz` para Linux x86-64 con el juego nativo. Sirve también de ensayo para Android, que comparte casi todo (SDL3, GL, sin Win32).

**Lo que depende de Windows (revisado el 2026-12-07):**
- **Runtime (psprecomp):**
  - La ventana y la entrada (`window.c`, Win32 + XInput) y el contexto de OpenGL (WGL en `render_gl.c`). Fuera de Windows, `window.c` es un esbozo que no abre nada.
  - Los hilos ya tienen rama pthread (`host_thread.h`).
  - Hay pocos `#ifdef` en `netadhoc`, `mpeg` (carga de las DLL de FFmpeg), `iofilemgr`, `savedata`, `ge`, `misc` y `hle`.
- **Host:** `main.c` (consola, `Sleep`, relojes, abrir el launcher), `audio_out.c` (winmm) y `sampler.c` (dbghelp).
- **Launcher:** 3 400 líneas de Win32. Casi todo se dibuja a mano en una superficie propia; solo el texto usa GDI (5 llamadas). La lógica de preparar, los idiomas, el CPK, los DLC y el actualizador usa rutas `wchar_t` y la API de archivos de Windows.
- **Herramientas al preparar:** pspdecrypt tiene build oficial para Linux (`pspdecrypt-1.0-linux.zip`), Zig también, y allegrexrecomp es C portable.

**Fases:**
- **F0. Entorno de prueba (hecho):** WSL2 con Ubuntu 26.04 y WSLg (ventana, OpenGL 4.5 con llvmpipe, sonido por PulseAudio), con SDL3 y FFmpeg de `apt`.
- **F1. Runtime en Linux con SDL3:** ventana, entrada (teclado y mandos) y contexto GL con SDL3 en lugar de Win32/WGL; FFmpeg con `dlopen`. Va como parche en `patches/` (`0022`). **Hecho:** SDL3 va enlazado; cargarlo al vuelo queda para el paquete (F3) si las distribuciones traen versiones distintas.
- **F2. Host en Linux:** `main.c` sin Win32, audio con SDL3 y el perfilador desactivado. **Hito:** el juego arranca en WSL con el C generado compilado para Linux. **Hecho** (2026-12-07).
- **F3. Compilar para Linux desde Windows:** Zig compila para `x86_64-linux-gnu`, así que `package.ps1` puede armar también el paquete de Linux (runtime, host y allegrexrecomp para Linux). **Hecho** (`cmake/zig-linux.cmake`, probado en WSL; `package.ps1` arma el `.tar.gz`).
- **F4. Preparar en Linux:** la lógica del launcher (ISO, pspdecrypt, allegrexrecomp, Zig, idiomas, CPK, DLC) separada de la ventana, con rutas UTF-8. Primero como orden de terminal (`divaex prepare <iso>`, `divaex play`). **Hecho lo básico** (2026-12-07): preparar, jugar, el español y el inglés (texto con `src/lang/ttf.c`) y el `.tar.gz` de Linux. Faltan los DLC y las traducciones de terceros (.xdelta). **Hecho (2026-12-08):** volver a enlazar tras una actualización (`build/game/sdk.txt`, como en Windows) y FFmpeg 8.1 de BtbN descargado junto al juego.
- **F5. Launcher gráfico en Linux:** la misma interfaz dibujada con SDL3, con el texto rasterizado con la fuente libre que ya va en `fonts/`. Actualizador para el `.tar.gz`.
- **F6. Pruebas** en WSL y, cuando se pueda, en una distribución real (Bazzite/Steam Deck, de donde llegó el aviso de un usuario). **Estado (2026-12-08): en desarrollo.** Probado en WSL y Docker, no en un Linux real. El `LEEME-linux.txt` y `divaex play` piden a quien lo pruebe la salida de `prepare`, `build/game/run.txt`, la distribución y la gráfica; con esos registros se cierra la fase.

## Fase G. Pantalla ancha (ultrawide) en las escenas 3D

Lo pidió la comunidad en Reddit (2026-12-08): «ultrawide option in 3d scenes». Ese usuario buscó trucos de pantalla ancha para PPSSPP y no encontró ninguno, así que sería algo que solo tiene este port. También importa para Android: los móviles son de 19,5:9 a 21:9, y hoy el juego sale ahí con franjas negras a los lados.

**Lo que ya hay:** el runtime heredado de ProjectDivaRecomp trae un lienzo ancho (`psp_render_gl_set_wide`, hasta 976×512, «un poco más que 32:9») y `psp_render_gl_set_wide_view`. Con él, lo que la escena 3D dibuja fuera de los 480 px de la PSP cae en el lienzo en vez de recortarse. También recoloca la banda de abajo con las indicaciones de botones contra el borde de la ventana. Todo eso se hizo para el primer DIVA, y nuestro host **no lo activa**.

- **G0. ✅ Hecho (2026-12-08):** con el lienzo ancho activado, Extend ya se ve bien casi en todas partes, sin hook de proyección. El renderizador ensancha la escena 3D por su cuenta, y el juego no descarta los modelos de fuera: en las canciones salen escenario y personajes a los lados. Lo que falla está en las barras de abajo (ver G1). Detalles en `docs/progreso.md`.
- **G0, descripción original:**
  - Activar el lienzo ancho en el host (`main.c`) y ver qué pasa en Extend en menús, en el DIVA Room y en una canción.
  - Buscar dónde arma el juego la proyección de la cámara 3D (con `DIVAEX_HOOKS`, en las llamadas que cargan la matriz de proyección en la GE). Ensanchar la vista es cambiar su relación de aspecto de 480:272 a la de la ventana sin tocar la altura, con un hook como el de 60 FPS.
  - Ver qué piezas 2D deben ir pegadas a un borde (la interfaz de la canción, las notas, los marcadores) y cuáles se quedan en el centro.
- **G1. ✅ Hecho (2026-12-08 y 2026-12-09, parches `0026` y `0027`):** la línea de indicaciones de la lista de canciones **corre de lado** (confirmado con una captura por segundo). Ahora, si una de sus palabras cruza el borde de la pantalla, la línea se queda junta y sigue por todo el ancho de la ventana. **«ITEM» (parche `0027`):** sus rayas (y las de arriba, junto a la puntuación) están en una hoja de 512×256, en las filas 0–12. Ahí el port del primer DIVA tiene el combo, cuyas piezas se dejan en su sitio para que sigan a las notas, así que las rayas no se movían con su panel. Esa regla ahora solo vale dentro de una canción. Encontrado con `DIVAEX_TRACE_MS`. Lo que sigue es el análisis original. Antes la línea se cortaba por la izquierda («ーセレクト»). La lógica de la barra (`footer_piece_drawn` en `render_gl.c`) solo se activa con un `pieces.txt` de la hoja de botones (del primer DIVA), así que en Extend las indicaciones caen en la regla general de `place_flat_piece` (rama `top >= PIN_BOTTOM`): cada pieza de 6 vértices va al borde más cercano (`BOTTOM_LEFT_END`). **Hipótesis:** en la lista de canciones la línea de indicaciones ya empieza cortada en la PSP («△» a medias), como si corriera de lado. Si se mueve, cada palabra salta a un lado distinto según dónde esté y la línea se parte en dos, que es lo que se ve. **Siguiente paso:** con `DIVA_LOG_DRAWS` y dos capturas seguidas en 480×272, confirmar si corre y qué hoja usa. Si corre, la línea entera debería ir junta (como la letra de las canciones, rama `g_song_frames`).
- **G1, descripción original. 3D ancho en las canciones:** el hook de la proyección. El vídeo de fondo (PMF) y las capas 2D se quedan en 16:9 en medio, porque no tienen más imagen. Las notas y el texto, en su sitio.
- **G2. ✅ Hecho (2026-12-08), como experimental:** interruptor «Pantalla ancha» en el launcher y `pantalla_ancha = 0|1` en `settings.ini` (desactivado por defecto; `DIVAEX_WIDE` para pruebas). La forma la da la ventana o la pantalla completa.
- **G2, descripción original. Opción en el launcher y en `settings.ini`:** «Relación de aspecto: Original (PSP), Ventana (16:9, 21:9, 32:9…)». Con «Ventana», la imagen sigue la forma de la ventana o de la pantalla completa.
- **G3. ✅ Hecho (2026-12-09, parche `0028`):** revisados en 21:9 el título, los avisos, el menú principal, el de juego rítmico, la lista de canciones, la DIVA Room y la habitación de Miku. Arreglados: la barra de los avisos (no llegaba a los bordes) y «GAME DATA INSTALL» del título (se iba a la derecha, encima del copyright). Las pantallas con un fondo de imagen entera (los diálogos de partida nueva, las de carga) se quedan en 16:9 con los lados difuminados.
- **G3, descripción original. Menús y DIVA Room:** el mismo hook si usan la misma cámara. Donde se vea raro, se dejan en 16:9.
- **Riesgo:** el juego puede descartar los modelos que caen fuera de la vista de la PSP antes de mandarlos a la GE. Entonces los bordes saldrían vacíos, y habría que desactivar ese descarte o ensancharlo también.

## Orden propuesto

Actualizado el 2026-12-08. Ya están hechos A0–A2, B0–B3.6, C, D0, E1, E2, F0–F4 y G0, G2. Lo que queda, en este orden:

1. **G (pantalla ancha), pulir:** ✅ la etiqueta «ITEM» (G1, parche `0027`). ✅ menús y DIVA Room (G3, parche `0028`). Falta probarla en Linux. Así queda lista para Android.
2. **F (Linux), cerrar:** ✅ SDL3 dentro del paquete (2026-12-09, `scripts/linux-sdl3.sh`). Publicar la versión de prueba y corregir con los registros de quien la pruebe (F6). El launcher gráfico (F5) puede esperar.
3. **B3.7:** revisar la traducción pantalla por pantalla con el usuario, antes de publicar.
4. **Android:** ✅ exploración (2026-12-12, `docs/android.md`): todo el código compila para arm64 sin errores, el Zig del PC enlaza el C del juego como `.so` de Android sin el NDK, y el renderizador necesita unos 7 cambios para OpenGL ES 3. Propuesta: dos vías con el mismo resultado, preparar en el propio teléfono con calma (cargando, pocos núcleos, pausa por temperatura) o «Exportar para Android» desde el PC. Siguiente: An1, probar en un teléfono (necesita el NDK y el SDK de Android); sin teléfono: ✅ An2 (ES 3, parche `0029`) y ✅ An5 (`--export-android` en el launcher).
5. **Vulkan, después de Android** (decidido el 2026-12-14): en Windows aporta poco sobre Direct3D 11, que ya es opción del launcher; se nota en Linux y en Android. En marcha desde el 2026-12-27, por etapas y sin descargas: `docs/render_d3d_vulkan.md`, sección 4.
6. **Más adelante:** el cargador de mods (D), más de 60 FPS (C3), MSAA (E3), importar DLC sin el menú del juego (A3) y F5.

**Sigue pendiente de Windows:** Ad hoc (necesita red) y empaquetar el launcher para otros PC.
