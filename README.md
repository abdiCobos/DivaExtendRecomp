<p align="center">
  <img src="assets/icono.png" width="112" alt="">
</p>

<h1 align="center">DivaExtendRecomp</h1>

<p align="center">
  <b>Hatsune Miku: Project DIVA extend, running natively on Windows.</b><br>
  A static recompilation of the PSP game. Bring your own copy.
</p>

<p align="center">
  <a href="https://github.com/abdiCobos/DivaExtendRecomp/releases/latest"><img src="https://img.shields.io/badge/download-v0.2-F39C12" alt="download v0.2"></a>
  <img src="https://img.shields.io/badge/status-playable-39C5BB" alt="status: playable">
  <img src="https://img.shields.io/badge/Windows-10%20%7C%2011-0078D4" alt="Windows 10 | 11">
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-E4007F" alt="license: MIT"></a>
</p>

<p align="center">
  <b>English</b> · <a href="README.es.md">Español</a>
</p>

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
