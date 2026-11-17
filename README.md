# DivaExtendRecomp

Static recompilation of *Hatsune Miku: Project DIVA extend* (PSP, NPJH50465 v1.01) into a native program for **Windows**, then **Android** and **Linux**, with Mexican Spanish and English translations.

> **Status: early research.** Nothing is playable yet. The executable has been decrypted and analyzed, and work on the runtime has started. Progress is logged in [`docs/progreso.md`](docs/progreso.md), in Spanish.

## You need your own copy of the game

This repository contains **no game files, no assets, no keys and no code generated from the game**, and it will not accept any. You need a copy you own legally, dumped yourself. Everything derived from it is built locally into `build/` and must never be shared.

## How it works

The game's MIPS (Allegrex) code is translated ahead of time into C with [psprecomp](https://github.com/sp00nznet/psprecomp). It is linked against a runtime that reimplements the PSP firmware (HLE) and its GPU, and wrapped in a small host built on SDL3. This follows the approach of [ProjectDivaRecomp](https://github.com/Rhalekey/ProjectDivaRecomp), the port of the first Project DIVA.

| Folder | Content | In git |
|---|---|---|
| `scripts/` | Project tools: CPK reader, PRX inspector, NID coverage, decryptor front-end | Yes |
| `docs/` | Reverse-engineering notes (no game data) | Yes |
| `src/` | Port host and runtime additions (coming) | Yes |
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

Recompilación estática de *Hatsune Miku: Project DIVA extend* (PSP) a un programa nativo para Windows, después Android y Linux, con traducción al español de México y al inglés. **Todavía no se puede jugar.** Necesitas tu propia copia del juego: este repositorio no incluye archivos del juego, claves ni código generado a partir de él.
