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
   - **Gráficos**: renderizador (OpenGL / Software), resolución interna (1x–8x; 1x para equipos modestos), modo de ventana (ventana / sin bordes / completa), filtrado, VSync, límite de FPS (30 / 60) y contador de FPS.
   - **Audio**: volumen y latencia.
   - **Controles**: teclado y mando, reasignables.
   - **Idioma** del juego y de la interfaz.

## Requisitos mínimos (objetivo)

- Windows 10 de 64 bits, CPU de 2 núcleos, 4 GB de RAM y unos 3 GB libres (ISO extraída + build).
- GPU con OpenGL 3.3. Sin ella, el renderizador por software a 1x.
- La compilación inicial es la parte más pesada. Se hace una sola vez y no hace falta durante el juego.

## Tecnología propuesta

- **El launcher en C con SDL3**, la misma base que el port. Así comparte código, pesa poco y se lleva igual a Linux y Android.
- En Android, el mismo flujo en la app: elegir la ISO con el selector de archivos del sistema. La compilación en el teléfono queda pendiente de estudiar: el NDK en el dispositivo es pesado.

## Orden recomendado

1. Que el juego sea jugable (pasar de NEW GAME y llegar a una canción).
2. ✅ (2026-11-18) `settings.ini` en la carpeta de datos (`src/host/settings.c`): `renderizador` (gl/software), `escala` (1–8), `ventana` (ventana/sin_bordes/completa), `suavizado`, `mostrar_fps` y `volumen` (0–100). Se crea con valores por defecto y comentarios si no existe; las variables `DIVAEX_RENDERER` y `DIVAEX_SCALE` lo anulan. Verificado: con `escala = 1` el renderizado va a 480×272.
3. Launcher en Windows con el pipeline automatizado.
4. Android y Linux.
