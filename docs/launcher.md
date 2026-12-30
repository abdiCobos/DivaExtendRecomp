# Launcher: diseño

Objetivo: que cualquier persona con su copia del juego pueda instalar y jugar sin conocimientos técnicos y con los requisitos más bajos posibles, sin que el proyecto distribuya nada del juego.

## Por qué el launcher «construye» el juego en tu PC

El código recompilado **es** el juego traducido a C, así que no se puede distribuir. ProjectDivaRecomp lo resuelve igual: el usuario aporta su ISO y todo lo derivado se genera en su máquina. El launcher automatiza ese pipeline una sola vez:

```
Tu ISO → verificar SHA1 → extraer → descifrar EBOOT → reubicar → generar C → compilar → jugar
```

| Paso | Herramienta | Tiempo aprox. |
|---|---|---|
| Verificar ISO (SHA1 de NPJH50465 v1.01) | launcher | segundos |
| Extraer ISO | lector ISO9660 propio (sin 7-Zip) | < 1 min |
| Descifrar EBOOT | prxdec (incluido) | segundos |
| Reubicar | prxreloc (a C, o un Python embebido) | segundos |
| Generar C | allegrexrecomp (incluido) | unos 15 s |
| Compilar | Zig portátil (unos 50 MB, descargado una vez) | unos 3–7 min |

El usuario solo ve: **«Selecciona tu ISO» → barra de progreso → «Jugar»**.

## Lo que se distribuye (todo nuestro, MIT)

- `DivaExtendLauncher.exe`, el runtime (psprecomp parcheado), el host, las herramientas (allegrexrecomp, prxdec y el reubicador), las traducciones (`lang/`) y fuentes libres.
- **Nunca**: la ISO, el EBOOT, assets, el C generado ni el ejecutable compilado.
- El ejecutable del juego queda en `%LOCALAPPDATA%\DivaExtendRecomp\`, fuera de la carpeta del launcher.

## Pantallas

1. **Primera vez**: idioma (es-MX / en / ja) → seleccionar ISO → verificación → preparación con progreso.
2. **Inicio**: Jugar · Opciones · Cambiar ISO · Abrir carpeta de partidas.
3. **Opciones** (se guardan en `settings.ini`, que lee el host):
   - **Gráficos**: renderizador (OpenGL / Vulkan beta / Direct3D 11 beta / Software), resolución interna (1x–8x; 1x para equipos modestos), modo de ventana (ventana / sin bordes / completa), filtrado, VSync, límite de FPS (30 / 60) y contador de FPS.
   - **Audio**: volumen y latencia.
   - **Controles**: teclado y mando, reasignables.
   - **Idioma** del juego y de la interfaz.

## Requisitos mínimos (objetivo)

- Windows 10 de 64 bits, CPU de 2 núcleos, 4 GB de RAM y unos 3 GB libres (ISO extraída + build).
- GPU con OpenGL 3.3 (vale una integrada). Sin ella, el renderizador por software, que hoy pide un núcleo rápido.
- **Medido (2026-11-19, `scripts/bench.ps1`):**
  - Una canción va a 30 FPS estables incluso con **un solo núcleo de eficiencia** de un i5-12500H y la **gráfica integrada** (Iris Xe).
  - Usa ~25 % de ese núcleo y unos 250 MB de RAM.
  - Detalles en `docs/progreso.md`.
- La compilación inicial es la parte más pesada. Se hace una sola vez y no hace falta durante el juego.

## Tecnología propuesta

- **El launcher en C con SDL3**, la misma base que el port. Así comparte código, pesa poco y se lleva igual a Linux y Android.
- En Android, el mismo flujo en la app: elegir la ISO con el selector de archivos del sistema. La compilación en el teléfono queda pendiente de estudiar: el NDK en el dispositivo es pesado.

## Orden recomendado

1. Que el juego sea jugable (pasar de NEW GAME y llegar a una canción).
2. ✅ (2026-11-18) `settings.ini` en la carpeta de datos (`src/host/settings.c`): `renderizador` (gl/software), `escala` (1–8), `ventana` (ventana/sin_bordes/completa), `suavizado`, `mostrar_fps` y `volumen` (0–100). Desde el 2026-11-19 también `vsync` (1 por defecto): evita los cortes de imagen en pantalla completa y no cuesta rendimiento, porque los flips siguen sin bloquear. Se crea con valores por defecto y comentarios si no existe; las variables `DIVAEX_RENDERER` y `DIVAEX_SCALE` lo anulan. Verificado: con `escala = 1` el renderizado va a 480×272.
3. 🚧 (2026-11-18) **Launcher en Windows, primera versión**: `src/launcher/launcher.c`, Win32 nativo sin dependencias, objetivo CMake `diva_launcher`; se abre con `Launcher.bat`.
   - Botones: **Elegir ISO…**, **Preparar juego**, **Jugar** y **Partidas guardadas**.
   - Opciones: renderizador, resolución (1x–8x), ventana, suavizado, FPS y volumen; las guarda en `settings.ini`. Desde el 2026-12-08 también «Texturas» (selector), «Anisotrópico» y «Pantalla ancha» (interruptores; se apagan con el renderizador por software). El panel creció hasta y = 500 para que quepan.
   - «Preparar juego», en 6 pasos con registro en pantalla:
     1. SHA1 de la ISO con BCrypt; solo admite NPJH50465 v1.01.
     2. Extracción ISO9660 propia a `game\jp`.
     3. Descifrado con `build\prxdec\prxdec.exe` si existe (equipo de desarrollo); si no, con pspdecrypt, que se descarga y se verifica por SHA256 (desde el 2026-11-28, igual que en el paquete).
     4. Reubicación en C, **idéntica byte a byte** a `prxreloc.py`.
     5. `scripts\regen.ps1` (genera el C).
     6. `scripts\build.ps1` (compila).
   - Verificado por línea de comandos: `--reloc` coincide con Python, y `--extract` saca los 26 archivos con el mismo tamaño y hash que 7-Zip en 22 s.
   - **Cambio de tecnología:** Win32 nativo en vez de SDL3, porque SDL3 no trae controles (botones, listas) y es lo más ligero en Windows. Para Android habrá una pantalla propia.
   - **Paquete para otros PC (2026-11-28):** `scripts/package.ps1` arma `build\package\DivaExtendRecomp-<versión>.zip` (1 MB). Detalle en `docs/progreso.md`.
   - **Interfaz nueva (2026-11-18)**, a petición del usuario («muy feo, muy estático»). Ventana fija de 960×540 dibujada a mano en un búfer de 32 bits (GDI para el texto, WIC para los PNG). No usa librerías externas.
     - **Fondo:** el arte del juego (`PIC1.PNG`) a pantalla completa con un velo oscuro. Sin ISO, un degradado turquesa.
     - **Arte:** se saca **de la ISO del usuario** al elegirla, a `game\data\launcher\`, o de `game\jp\PSP_GAME\` si ya está extraída. Nunca se distribuye ni se sube a git.
     - **Paneles y animación:** paneles translúcidos con esquinas suavizadas; notas ♪♫ flotando (30 FPS, ~8 % de un núcleo); botón JUGAR turquesa con brillo que late; `ICON0.PNG` como tarjeta.
     - **Opciones:** selectores ◀▶, interruptores tipo píldora y deslizador de volumen; se guardan al cambiar.
     - **Progreso:** barra de los 6 pasos y registro desplegable («Registro»).
     - **Colores:** turquesa `#39C5BB`, rosa `#E4007F` y azul marino.
     - **Prueba sin ventana:** `diva_launcher.exe --shot salida.png` dibuja un frame y lo guarda.
   - **Rediseño (2026-12-08)**, a petición del usuario («que no parezca hecho por IA»). Sustituye lo de arriba en el aspecto; la estructura y los controles son los mismos.
     - **Fondo:** una franja casi opaca a la izquierda (donde se lee) que se abre hacia el arte; arriba y abajo oscurece un poco para leer las pestañas y las opciones.
     - **Sin adornos:** fuera las notas flotantes, el brillo que late, los contornos turquesa, las formas de píldora y las etiquetas «HATSUNE MIKU» / «TU COPIA DEL JUEGO».
     - **Letra:** Bahnschrift (viene con Windows 10 y después) para el título, los botones y los encabezados en mayúsculas; Segoe UI para leer.
     - **Botones:** JUGAR es el único bloque de color (turquesa plano, esquinas de 4 px). Los demás son bloques claros sin contorno. Registro, DLC y Controles son pestañas de texto con una raya debajo cuando están abiertas.
     - **Opciones:** un panel oscuro liso con filas separadas por líneas finas, valores con ‹ ›, casillas de verificación en vez de interruptores y un deslizador fino. Los paneles de DLC y controles siguen el mismo estilo.
   - **Rediseño (2026-12-29)**, a petición del usuario. Cambia el aspecto y dónde va cada cosa; las funciones son las mismas.
     - **Nítido con cualquier escala de Windows:** antes Windows estiraba la ventana y se veía borrosa. Ahora el proceso se declara consciente de la escala (`SetProcessDpiAwarenessContext`, al principio de `wWinMain`). Todo se coloca en 960×540 y `dp()` lo pasa a píxeles reales. Al pasar a un monitor con otra escala, `WM_DPICHANGED` rehace la ventana, las letras y el fondo. Si no cabe en la pantalla, se usa la escala mayor que quepa.
     - **Inicio:** a la izquierda, el estado del juego, JUGAR, un resumen de los ajustes (idioma, motor, resolución y FPS) y cuatro acciones con icono: Preparar (antes «Preparar juego»), Elegir ISO, Partidas y Android. Sin el juego preparado, la que toca va en turquesa. «Actualizar a …» y «¿Qué hay de nuevo?» salen encima de JUGAR.
     - **Arte a la vista:** el velo oscuro solo cubre la columna izquierda. La tabla `OFF` de `build_background` corre cada una de las 32 pantallas de carga lo justo para que la cara del personaje no quede tapada ni cortada.
     - **Pestañas:** Opciones, Controles, DLC y Registro. Solo hay una abierta (`g_tab`); pulsarla otra vez, Esc o B/Círculo la cierran. Con el mando y las flechas (`nav_move`), arriba y abajo siguen el borde izquierdo y ninguna dirección salta a algo que no quede entero de ese lado. Los paneles de cristal (`g_panel`) se dibujan una vez, junto con el fondo.
     - **Opciones, en tres grupos:** Juego (idioma y volumen), Imagen (motor, resolución, pantalla, FPS, texturas y los cinco interruptores) y Launcher (fondo).
     - **Prueba sin ventana:** `diva_launcher.exe --shot salida.png [vista] [escala en %]`. Vistas: `inicio`, `opciones`, `controles`, `dlc`, `registro`, `trabajo`, `actualizar`, `novedades`, `novedades-actualizar`, `foco`, `foco-controles` y `fondoN` (0 es la portada; 1 a 32, las pantallas de carga).
4. Android y Linux.
