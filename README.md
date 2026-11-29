# DivaExtendRecomp

Static recompilation of *Hatsune Miku: Project DIVA extend* (PSP, NPJH50465 v1.01) into a native program for **Windows**, then **Android** and **Linux**, with Mexican Spanish and English translations.

> **Status: playable on Windows, in testing.** Songs, menus, saves, DIVA Room, the shop and Edit mode work, at the original 30 FPS or an optional 60, even on an integrated GPU. `scripts/package.ps1` builds a 1 MB package for other PCs: its launcher takes your ISO, downloads pspdecrypt and the Zig compiler from their official sites, and builds the game on your machine. Progress is logged in [`docs/progreso.md`](docs/progreso.md), in Spanish.

## You need your own copy of the game

This repository contains **no game files, no assets, no keys and no code generated from the game**, and it will not accept any. You need a copy you own legally, dumped yourself. Everything derived from it is built locally into `build/` and must never be shared.

The only supported dump is the Japanese PSN release **NPJH50465 v1.01** (ISO SHA1 `1549099B9C2254088B87853B8554AFA840949D9F`). The launcher checks it before doing anything.

## How to play

Requirements: Windows 10 or 11 (64-bit), a GPU with OpenGL 3.3 (an integrated one is enough), about 3 GB free, and internet the first time you prepare the game.

1. Get the package (`DivaExtendRecomp-<version>.zip`, about 1 MB) from [Releases](https://github.com/abdiCobos/DivaExtendRecomp/releases), or build it yourself (see below). Unzip it anywhere.
2. Open `DivaExtendRecomp.exe`, click **Elegir ISO** and pick your ISO.
3. Click **Preparar juego**. It runs once and takes a few minutes. It extracts the ISO, decrypts the executable with [pspdecrypt](https://github.com/John-K/pspdecrypt), translates the game code to C and compiles it with [Zig](https://ziglang.org). Both tools are downloaded from their official sites and checked against a SHA256 hash.
4. Click **JUGAR**.

Keyboard: arrows = D-pad · Z = × · X = ○ · A = □ · S = △ · Q / W = L / R · Enter = START · Backspace = SELECT. Xbox-compatible controllers work out of the box. Hold Tab to skip logos and loading faster. F11 or Alt+Enter toggles fullscreen.

The launcher also has:
- **Language:** the original Japanese, or a translation you provide (drag its `.xdelta` patch or translated ISO onto the window).
- **DLC:** add `.EDAT` packs (folders or `.zip`), then import them in the game under Options → 追加データインポート.
- Experimental 60 FPS, VSync, 1x–8x resolution, fullscreen and volume.

Saves are in `game\data\ms\PSP\SAVEDATA` (the **Partidas** button opens it).

## Building from source

You need [git](https://git-scm.com) and [Python 3](https://www.python.org) on your PATH. The first build installs CMake, Ninja and Zig with pip into `%LOCALAPPDATA%\DivaExtendRecomp\toolchain`, so no Visual Studio is required.

```powershell
git clone https://github.com/abdiCobos/DivaExtendRecomp.git
cd DivaExtendRecomp
powershell -ExecutionPolicy Bypass -File scripts\setup.ps1
.\Launcher.bat
```

`setup.ps1` clones the [`diva-recomp` fork of psprecomp](https://github.com/Rhalekey/psprecomp) at the tested commit, applies the patches in `patches/`, and builds the launcher and `allegrexrecomp`. Then pick your ISO in the launcher and click **Preparar juego**: it writes the game into `game/jp`, the generated C into `build/generated` and the game into `build\game\diva_extend.exe`.

After changing code:
- `scripts\build.ps1` rebuilds the game.
- `scripts\regen.ps1` regenerates the C, needed after editing the hook list in `src/host/hooks.txt`.
- `scripts\package.ps1` builds the package for other PCs into `build\package\`.

## How it works

The game's MIPS (Allegrex) code is translated ahead of time into C with [psprecomp](https://github.com/sp00nznet/psprecomp). It is linked against a runtime that reimplements the PSP firmware (HLE) and its GPU, and wrapped in a small host built on SDL3. This follows the approach of [ProjectDivaRecomp](https://github.com/Rhalekey/ProjectDivaRecomp), the port of the first Project DIVA.

| Folder | Content | In git |
|---|---|---|
| `scripts/` | Project tools: CPK reader, PRX inspector, NID coverage, decryptor front-end | Yes |
| `docs/` | Reverse-engineering notes (no game data) | Yes |
| `src/` | Port host (window, sound, options) and the launcher | Yes |
| `game/`, `build/`, `refs/`, `tools/` | Your dump, generated code, cloned references, downloaded tools | **No** |

## Credits

- [psprecomp](https://github.com/sp00nznet/psprecomp) and the [`diva-recomp` fork](https://github.com/Rhalekey/psprecomp) (MIT)
- [ProjectDivaRecomp](https://github.com/Rhalekey/ProjectDivaRecomp) (MIT)
- [pspdecrypt](https://github.com/John-K/pspdecrypt) (GPL-3.0), used as a separate local tool
- [ghidra-allegrex](https://github.com/kotcrab/ghidra-allegrex) and [psp-ghidra-scripts](https://github.com/pspdev/psp-ghidra-scripts)

This project is made with help from AI (Claude, by Anthropic), directed and tested by its author. It is not affiliated with or endorsed by SEGA or Crypton Future Media. If any rights holder has concerns, please open an issue.

## License

[MIT](LICENSE). It covers only this project's own code and documentation.

---

# DivaExtendRecomp (español)

Recompilación estática de *Hatsune Miku: Project DIVA extend* (PSP) a un programa nativo para Windows, después Android y Linux, con traducción al español de México y al inglés. **Ya se juega en Windows, en pruebas:** canciones, menús, partidas guardadas, DIVA Room, tienda y modo Edit, a 30 FPS o 60 opcionales. `scripts/package.ps1` arma un paquete de 1 MB para otros PC: su launcher toma tu ISO, descarga pspdecrypt y el compilador Zig de sus sitios oficiales y compila el juego en tu equipo. Necesitas tu propia copia del juego: este repositorio no incluye archivos del juego, claves ni código generado a partir de él. Solo vale la versión japonesa de PSN **NPJH50465 v1.01** (SHA1 de la ISO `1549099B9C2254088B87853B8554AFA840949D9F`), y el launcher la comprueba antes de nada.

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
