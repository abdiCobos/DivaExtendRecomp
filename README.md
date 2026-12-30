<p align="center">
  <img src="assets/icono.png" width="112" alt="">
</p>

<h1 align="center">DivaExtendRecomp</h1>

<p align="center">
  <b>Hatsune Miku: Project DIVA extend, running natively on Windows.</b><br>
  A static recompilation of the PSP game. Bring your own copy.
</p>

<p align="center">
  <a href="https://github.com/abdiCobos/DivaExtendRecomp/releases/latest"><img src="https://img.shields.io/github/v/release/abdiCobos/DivaExtendRecomp?label=download&color=F39C12" alt="download"></a>
  <img src="https://img.shields.io/badge/status-playable-39C5BB" alt="status: playable">
  <img src="https://img.shields.io/badge/Windows-10%20%7C%2011-0078D4" alt="Windows 10 | 11">
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-E4007F" alt="license: MIT"></a>
</p>

<p align="center">
  <a href="https://quiverlauncher.com/apps/hatsune-miku-project-diva-extend-divaextendrecomp"><img src="https://quiverlauncher.com/badges/available-on-quiver.png" alt="Available on Quiver Launcher" height="56" /></a>
</p>

<p align="center">
  <b>English</b> · <a href="README.es.md">Español</a> · <a href="README.pt-BR.md">Português</a>
</p>

Static recompilation of *Hatsune Miku: Project DIVA extend* (PSP, NPJH50465 v1.01) into a native **Windows** program, playable in **Japanese, English, Mexican Spanish or Brazilian Portuguese**. There are also an experimental **Android** app and a **Linux** version in development.

> **Status: playable on Windows, in testing.** Songs, menus, saves, DIVA Room, the shop, Edit mode and DLC work, at the original 30 FPS or an optional 60, even on an integrated GPU. The interface, the font and the pictures with text are translated into English, Mexican Spanish and Brazilian Portuguese. The launcher takes your ISO, downloads pspdecrypt and the Zig compiler from their official sites, and builds the game on your machine. Progress is logged in [`docs/progreso.md`](docs/progreso.md), in Spanish.

## You need your own copy of the game

This repository contains **no game files, no assets, no keys and no code generated from the game**, and it will not accept any. You need a copy you own legally, dumped yourself. Everything derived from it is built locally into `build/` and must never be shared.

Two dumps of the Japanese **NPJH50465 v1.01** work: the PSN release (ISO SHA1 `1549099B9C2254088B87853B8554AFA840949D9F`) and the UMD dump the fan translation patches are made for, `…JPN_PSP-BAHAMUT.iso` (SHA1 `02DE8C0E2F637FDF155A8BD2AC657013AC49D486`). The launcher checks it before doing anything. A fan-translated ISO (for example English v2.0 rev3 or Spanish 3.01) also works on its own: the launcher checks that its game code is the Japanese one and prepares the game with it, already translated. In that case the built-in languages are not available, because they translate the Japanese text. To have both, prepare with the Japanese ISO and drag the translated one onto the window as a language.

## How to play

Requirements: Windows 10 or 11 (64-bit), a GPU with OpenGL 3.3 (an integrated one is enough), about 3 GB free, and internet the first time you prepare the game.

1. Get the package (`DivaExtendRecomp-<version>.zip`, about 4 MB) from [Releases](https://github.com/abdiCobos/DivaExtendRecomp/releases), or build it yourself (see below). Unzip it anywhere.
2. Open `DivaExtendRecomp.exe`, click **Choose ISO** and pick your ISO.
3. Click **Prepare**. It runs once and takes about 5 minutes. It extracts the ISO, decrypts the executable with [pspdecrypt](https://github.com/John-K/pspdecrypt), translates the game code to C, compiles it with [Zig](https://ziglang.org) and builds the English, Spanish and Portuguese versions. Both tools are downloaded from their official sites (Zig from one of its community mirrors, which are much faster) and checked against a SHA256 hash.
4. Click **PLAY**.

Keyboard: arrows = D-pad · Z = × · X = ○ · A = □ · S = △ · Q / W = L / R · Enter = START · Backspace = SELECT. Xbox, PlayStation (DS4/DualSense), Nintendo and other controllers work out of the box. Keys and buttons can be remapped in the launcher's **Controls** panel. The launcher itself works with a controller too (D-pad or stick to move, A/Cross to choose, B/Circle to go back, Start to play) or with the arrow keys and Enter. Hold Tab to skip logos and loading faster. F11 or Alt+Enter toggles fullscreen.

**Linux (in development):** unpack `DivaExtendRecomp-<version>-linux.tar.gz`, run `./divaex prepare /path/to/your.iso` once in that folder (about 5 minutes) and then `./divaex`. It takes the same ISOs as Windows, fan translations included. Typing a name in Edit mode needs `zenity` or `kdialog`.

**Android (experimental, Android 11 or later, arm64):** the game is prepared on a PC and then copied to the phone.
1. Prepare the game on your PC and press **Android** in the launcher (on Linux, `./divaex export-android <folder>`).
2. Copy the `DivaExtendRecomp` folder it makes (about 2 GB) to your phone's internal storage, next to `Download`.
3. Install `DivaExtendRecomp-<version>-android.apk` from [Releases](https://github.com/abdiCobos/DivaExtendRecomp/releases) and allow **All files access** when it asks. During the game, Back opens the settings.

**From Quiver Launcher:** if it says "This isn't a copy this game takes" about a fan-translated ISO, your ISO may still be fine: Quiver compares it with a list of hashes, while this port checks the game code inside. Choose "I've already set it up / I'll do it myself", open the game's folder from Quiver and prepare it as above (on Windows, with **Choose ISO** in the launcher). After that, Quiver's **Play** button works.

**Updates:** from 0.4 on, the launcher checks GitHub when it opens. If there is a new version it shows an **Update to …** button that downloads it, checks its SHA256, installs it and restarts. Your game, saves and options are kept. On Android, from 0.12 on, the app does the same without a PC: it asks, downloads the new version, checks its SHA256 and opens Android's installer. The first time, Android asks you to let the app install apps. If a version also needs the game exported again from the PC, the app tells you before installing it.

**Does an antivirus flag it?** On VirusTotal, 1 of 68 engines (Tamiza) flags the package as "Banker.Chepro". It is a false positive: every other engine reports it clean. Heuristics distrust an unsigned `.exe` that downloads files (Zig, FFmpeg, updates) and replaces itself when it updates, which is exactly what the launcher does. All the code is in this repository, and the package is built by a public script. To check that your copy is the official one, compare its hash with the one GitHub shows next to the file on [Releases](https://github.com/abdiCobos/DivaExtendRecomp/releases):

```powershell
Get-FileHash DivaExtendRecomp-<version>.zip -Algorithm SHA256
```

The launcher also has (**Options** and **DLC** tabs):
- **Language:** English, Español (México), Português (Brasil) or the original Japanese. The first time it picks your Windows language, and the launcher itself follows it. A translation made by others can be added too: drag its `.xdelta` patch or translated ISO onto the window.
- **DLC:** add `.EDAT` packs (folders or `.zip`), then import them in the game under Options → Import Additional Data.
- Experimental 60 FPS (and, in songs, your monitor's refresh rate: 120, 144 Hz…), VSync, 1x–8x resolution, fullscreen and volume.
- Graphics engine: OpenGL 3.3 (recommended), Vulkan (beta), Direct3D 11 (beta) or software.

Saves are in `game\data\ms\PSP\SAVEDATA` (the **Saves** button opens it).

To use your own music in Edit mode and in the DIVA Room, copy your MP3, M4A, OGG, FLAC or WAV files into `game\data\ms\MUSIC`. Create the folder if it is not there.

## Translations

The game was only released in Japan. This port translates it on your machine from your own Japanese copy, so the translations work for everyone with the supported ISO:
- **Translated:** about 2,700 interface texts (menus, descriptions, modules, items, titles, Edit mode, options), the in-game font (adding á é í ó ú ñ ü ¿ ¡) and about 70 pictures with text (the tutorial's blackboard included), redrawn with [M PLUS Rounded 1c](https://fonts.google.com/specimen/M+PLUS+Rounded+1c).
- **Kept as in the original:** song titles and lyrics stay in Japanese. Difficulty names, judgments and ranks (EASY, COOL, PERFECT…) stay in English, as the Japanese game shows them.
- **Files:** [`lang/`](lang). Each line is `address = text`, where the address is that of the Japanese sentence in the game's executable, so the repository holds none of the game's text. Corrections are welcome: see [`docs/glosario.md`](docs/glosario.md) for the terms and style.

## Building from source

You need [git](https://git-scm.com) and [Python 3](https://www.python.org) on your PATH. The first build installs CMake, Ninja and Zig with pip into `%LOCALAPPDATA%\DivaExtendRecomp\toolchain`, so no Visual Studio is required.

```powershell
git clone https://github.com/abdiCobos/DivaExtendRecomp.git
cd DivaExtendRecomp
powershell -ExecutionPolicy Bypass -File scripts\setup.ps1
.\Launcher.bat
```

`setup.ps1` clones the [`diva-recomp` fork of psprecomp](https://github.com/Rhalekey/psprecomp) at the tested commit, applies the patches in `patches/`, and builds the launcher and `allegrexrecomp`. Then pick your ISO in the launcher and click **Prepare**: it writes the game into `game/jp`, the generated C into `build/generated` and the game into `build\game\diva_extend.exe`.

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
| `src/` | Port host (window, sound, options), the launcher and the translation engine (`src/lang/`) | Yes |
| `lang/`, `fonts/` | Translations (`address = text`, no game text) and the free font for the pictures | Yes |
| `game/`, `build/`, `refs/`, `tools/` | Your dump, generated code, cloned references, downloaded tools | **No** |

## Credits

- [psprecomp](https://github.com/sp00nznet/psprecomp) and the [`diva-recomp` fork](https://github.com/Rhalekey/psprecomp) (MIT)
- [ProjectDivaRecomp](https://github.com/Rhalekey/ProjectDivaRecomp) (MIT)
- [pspdecrypt](https://github.com/John-K/pspdecrypt) (GPL-3.0), used as a separate local tool
- [ghidra-allegrex](https://github.com/kotcrab/ghidra-allegrex) and [psp-ghidra-scripts](https://github.com/pspdev/psp-ghidra-scripts)
- [M PLUS Rounded 1c](https://github.com/google/fonts/tree/main/ofl/mplusrounded1c) by The Rounded M+ Project Authors (SIL OFL 1.1, [`fonts/OFL.txt`](fonts/OFL.txt))
- [xdelta3](https://github.com/jmacd/xdelta) (Apache-2.0), shipped in the package to install third-party translation patches
- The community Spanish translation 3.0 by Diva Fan Project, used only as a reference for where the game keeps its text. This project's translations are written from scratch.

This project is made with help from AI (Claude, by Anthropic), directed and tested by its author. It is not affiliated with or endorsed by SEGA or Crypton Future Media. If any rights holder has concerns, please open an issue.

## License

[MIT](LICENSE). It covers only this project's own code and documentation.
