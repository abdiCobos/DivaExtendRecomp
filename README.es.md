<p align="center">
  <img src="assets/icono.png" width="112" alt="">
</p>

<h1 align="center">DivaExtendRecomp</h1>

<p align="center">
  <b>Hatsune Miku: Project DIVA extend, nativo en Windows.</b><br>
  Una recompilación estática del juego de PSP. Necesitas tu propia copia.
</p>

<p align="center">
  <a href="https://github.com/abdiCobos/DivaExtendRecomp/releases/latest"><img src="https://img.shields.io/badge/descarga-v0.2-F39C12" alt="descarga v0.2"></a>
  <img src="https://img.shields.io/badge/estado-jugable-39C5BB" alt="estado: jugable">
  <img src="https://img.shields.io/badge/Windows-10%20%7C%2011-0078D4" alt="Windows 10 | 11">
  <a href="LICENSE"><img src="https://img.shields.io/badge/licencia-MIT-E4007F" alt="licencia: MIT"></a>
</p>

<p align="center">
  <a href="README.md">English</a> · <b>Español</b>
</p>

Recompilación estática de *Hatsune Miku: Project DIVA extend* (PSP, NPJH50465 v1.01) a un programa nativo para **Windows**, después **Android** y **Linux**, con traducción al español de México y al inglés.

> **Estado: ya se juega en Windows, en pruebas.** Funcionan las canciones, los menús, las partidas guardadas, el DIVA Room, la tienda y el modo Edit, a los 30 FPS originales o a 60 opcionales, incluso con una gráfica integrada. `scripts/package.ps1` arma un paquete de 1 MB para otros PC: su launcher toma tu ISO, descarga pspdecrypt y el compilador Zig de sus sitios oficiales y compila el juego en tu equipo. El avance se anota en [`docs/progreso.md`](docs/progreso.md).

## Necesitas tu propia copia del juego

Este repositorio **no incluye archivos del juego, assets, claves ni código generado a partir de él**, y no los aceptará. Necesitas una copia tuya, legal y volcada por ti. Todo lo que se deriva de ella se genera en tu equipo, en `build/`, y nunca debe compartirse.

Solo vale la versión japonesa de PSN **NPJH50465 v1.01** (SHA1 de la ISO `1549099B9C2254088B87853B8554AFA840949D9F`). El launcher la comprueba antes de nada.

## Cómo jugar

Requisitos: Windows 10 u 11 de 64 bits, una gráfica con OpenGL 3.3 (vale una integrada), unos 3 GB libres e internet la primera vez que preparas el juego.

1. Consigue el paquete (`DivaExtendRecomp-<versión>.zip`, 1 MB) en [Releases](https://github.com/abdiCobos/DivaExtendRecomp/releases) o ármalo tú (ver abajo). Descomprímelo donde quieras.
2. Abre `DivaExtendRecomp.exe`, pulsa **Elegir ISO** y elige tu ISO.
3. Pulsa **Preparar juego**. Se hace una sola vez y tarda unos minutos. Extrae la ISO, descifra el ejecutable con [pspdecrypt](https://github.com/John-K/pspdecrypt), traduce el código del juego a C y lo compila con [Zig](https://ziglang.org). Las dos herramientas se descargan de sus sitios oficiales y se comprueban con su huella SHA256.
4. Pulsa **JUGAR**.

Teclado: flechas = cruceta · Z = × · X = ○ · A = □ · S = △ · Q / W = L / R · Enter = START · Retroceso = SELECT. Los mandos de Xbox y compatibles funcionan solos. Mantén Tab para acelerar logos y cargas. F11 o Alt+Enter: pantalla completa.

En el launcher también hay:
- **Idioma:** el japonés original o una traducción que aportes tú (arrastra su parche `.xdelta` o su ISO traducida a la ventana).
- **DLC:** añade paquetes `.EDAT` (carpetas o `.zip`) y luego impórtalos en el juego: Opciones → 追加データインポート.
- 60 FPS (experimental), VSync, resolución 1x–8x, pantalla completa y volumen.

Tus partidas están en `game\data\ms\PSP\SAVEDATA` (botón **Partidas**).

## Compilar desde el código

Necesitas [git](https://git-scm.com) y [Python 3](https://www.python.org) en el PATH. La primera compilación instala CMake, Ninja y Zig con pip en `%LOCALAPPDATA%\DivaExtendRecomp\toolchain`, así que no hace falta Visual Studio.

```powershell
git clone https://github.com/abdiCobos/DivaExtendRecomp.git
cd DivaExtendRecomp
powershell -ExecutionPolicy Bypass -File scripts\setup.ps1
.\Launcher.bat
```

`setup.ps1` clona el [fork `diva-recomp` de psprecomp](https://github.com/Rhalekey/psprecomp) en el commit probado, le aplica los parches de `patches/` y compila el launcher y `allegrexrecomp`. Después elige tu ISO en el launcher y pulsa **Preparar juego**: deja el juego en `game/jp`, el C generado en `build/generated` y el ejecutable en `build\game\diva_extend.exe`.

Al cambiar código:
- `scripts\build.ps1` recompila el juego.
- `scripts\regen.ps1` regenera el C; hace falta al editar la lista de hooks de `src/host/hooks.txt`.
- `scripts\package.ps1` arma el paquete para otros PC en `build\package\`.

## Cómo funciona

El código MIPS (Allegrex) del juego se traduce de antemano a C con [psprecomp](https://github.com/sp00nznet/psprecomp). Se enlaza con un runtime que reimplementa el firmware de la PSP (HLE) y su GPU, dentro de un pequeño host hecho con SDL3. Sigue el enfoque de [ProjectDivaRecomp](https://github.com/Rhalekey/ProjectDivaRecomp), el port del primer Project DIVA.

| Carpeta | Contenido | En git |
|---|---|---|
| `scripts/` | Herramientas del proyecto: lector de CPK, inspector de PRX, cobertura de NID, descifrador | Sí |
| `docs/` | Notas de ingeniería inversa (sin datos del juego) | Sí |
| `src/` | Host del port (ventana, sonido, opciones) y el launcher | Sí |
| `game/`, `build/`, `refs/`, `tools/` | Tu volcado, el código generado, repos de referencia y herramientas descargadas | **No** |

## Créditos

- [psprecomp](https://github.com/sp00nznet/psprecomp) y el [fork `diva-recomp`](https://github.com/Rhalekey/psprecomp) (MIT)
- [ProjectDivaRecomp](https://github.com/Rhalekey/ProjectDivaRecomp) (MIT)
- [pspdecrypt](https://github.com/John-K/pspdecrypt) (GPL-3.0), usado como herramienta local aparte
- [ghidra-allegrex](https://github.com/kotcrab/ghidra-allegrex) y [psp-ghidra-scripts](https://github.com/pspdev/psp-ghidra-scripts)

Este proyecto se hace con ayuda de IA (Claude, de Anthropic), dirigido y probado por su autor. No está afiliado a SEGA ni a Crypton Future Media, ni cuenta con su respaldo. Si algún titular de derechos tiene dudas, abre un issue.

## Licencia

[MIT](LICENSE). Cubre solo el código y la documentación propios de este proyecto.
