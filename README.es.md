<p align="center">
  <img src="assets/icono.png" width="112" alt="">
</p>

<h1 align="center">DivaExtendRecomp</h1>

<p align="center">
  <b>Hatsune Miku: Project DIVA extend, nativo en Windows.</b><br>
  Una recompilación estática del juego de PSP. Necesitas tu propia copia.
</p>

<p align="center">
  <a href="https://github.com/abdiCobos/DivaExtendRecomp/releases/latest"><img src="https://img.shields.io/github/v/release/abdiCobos/DivaExtendRecomp?label=descarga&color=F39C12" alt="descarga"></a>
  <img src="https://img.shields.io/badge/estado-jugable-39C5BB" alt="estado: jugable">
  <img src="https://img.shields.io/badge/Windows-10%20%7C%2011-0078D4" alt="Windows 10 | 11">
  <a href="LICENSE"><img src="https://img.shields.io/badge/licencia-MIT-E4007F" alt="licencia: MIT"></a>
</p>

<p align="center">
  <a href="https://quiverlauncher.com/apps/hatsune-miku-project-diva-extend-divaextendrecomp"><img src="https://quiverlauncher.com/badges/available-on-quiver.png" alt="Available on Quiver Launcher" height="56" /></a>
</p>

<p align="center">
  <a href="README.md">English</a> · <b>Español</b> · <a href="README.pt-BR.md">Português</a>
</p>

Recompilación estática de *Hatsune Miku: Project DIVA extend* (PSP, NPJH50465 v1.01) a un programa nativo para **Windows**, que se juega en **japonés, español de México, inglés o portugués de Brasil**. También hay una app experimental para **Android** y una versión para **Linux** en desarrollo.

> **Estado: ya se juega en Windows, en pruebas.** Funcionan las canciones, los menús, las partidas guardadas, el Cuarto DIVA, la tienda, el modo Edición y los DLC, a los 30 FPS originales o a 60 opcionales, incluso con una gráfica integrada. La interfaz, la fuente y las imágenes con texto están traducidas al español de México, al inglés y al portugués de Brasil. El launcher toma tu ISO, descarga pspdecrypt y el compilador Zig de sus sitios oficiales y compila el juego en tu equipo. El avance se anota en [`docs/progreso.md`](docs/progreso.md).

## Necesitas tu propia copia del juego

Este repositorio **no incluye archivos del juego, assets, claves ni código generado a partir de él**, y no los aceptará. Necesitas una copia tuya, legal y volcada por ti. Todo lo que se deriva de ella se genera en tu equipo, en `build/`, y nunca debe compartirse.

Valen dos copias de la versión japonesa **NPJH50465 v1.01**: la de PSN (SHA1 de la ISO `1549099B9C2254088B87853B8554AFA840949D9F`) y la del UMD sobre la que se hacen los parches de fans, `…JPN_PSP-BAHAMUT.iso` (SHA1 `02DE8C0E2F637FDF155A8BD2AC657013AC49D486`). El launcher la comprueba antes de nada. También vale una ISO traducida por fans (por ejemplo, la inglesa v2.0 rev3 o la española 3.01) sola: el launcher comprueba que el código del juego es el japonés y lo prepara con ella, ya traducido. En ese caso no están los idiomas incluidos, porque traducen el texto japonés. Para tener los dos, prepara con la japonesa y arrastra la traducida a la ventana como idioma.

## Cómo jugar

Requisitos: Windows 10 u 11 de 64 bits, una gráfica con OpenGL 3.3 (vale una integrada), unos 3 GB libres e internet la primera vez que preparas el juego.

1. Consigue el paquete (`DivaExtendRecomp-<versión>.zip`, unos 4 MB) en [Releases](https://github.com/abdiCobos/DivaExtendRecomp/releases) o ármalo tú (ver abajo). Descomprímelo donde quieras.
2. Abre `DivaExtendRecomp.exe`, pulsa **Elegir ISO** y elige tu ISO.
3. Pulsa **Preparar**. Se hace una sola vez y tarda unos 5 minutos. Extrae la ISO, descifra el ejecutable con [pspdecrypt](https://github.com/John-K/pspdecrypt), traduce el código del juego a C, lo compila con [Zig](https://ziglang.org) y arma las versiones en español, inglés y portugués. Las dos herramientas se descargan de sus sitios oficiales (Zig, de uno de sus espejos comunitarios, mucho más rápidos) y se comprueban con su huella SHA256.
4. Pulsa **JUGAR**.

Teclado: flechas = cruceta · Z = × · X = ○ · A = □ · S = △ · Q / W = L / R · Enter = START · Retroceso = SELECT. Los mandos de Xbox, PlayStation (DS4/DualSense), Nintendo y otros funcionan solos. Teclas y botones se cambian en el panel **Controles** del launcher. El launcher también se usa con el mando (cruceta o stick para moverte, A/Cruz para elegir, B/Círculo para volver, Start para jugar) o con las flechas e Intro. Mantén Tab para acelerar logos y cargas. F11 o Alt+Enter: pantalla completa.

**Linux (en desarrollo):** descomprime `DivaExtendRecomp-<versión>-linux.tar.gz`, ejecuta una vez `./divaex prepare /ruta/a/tu.iso` en esa carpeta (unos 5 minutos) y después `./divaex`. Admite las mismas ISO que en Windows, también las traducidas por fans. Para escribir un nombre en el modo Edición hace falta `zenity` o `kdialog`.

**Android (experimental, Android 11 o superior, arm64):** el juego se prepara en un PC y luego se copia al teléfono.
1. Prepara el juego en el PC y pulsa **Android** en el launcher (en Linux, `./divaex export-android <carpeta>`).
2. Copia la carpeta `DivaExtendRecomp` que arma (unos 2 GB) a la memoria interna del teléfono, junto a `Download`.
3. Instala `DivaExtendRecomp-<versión>-android.apk`, de [Releases](https://github.com/abdiCobos/DivaExtendRecomp/releases), y concede **Acceso a todos los archivos** cuando lo pida. Durante el juego, «atrás» abre los ajustes.

**Desde Quiver Launcher:** si dice «This isn't a copy this game takes» con una ISO traducida por fans, puede que tu ISO esté bien: Quiver la compara con una lista de huellas, y este port comprueba el código del juego que lleva dentro. Elige «I've already set it up / I'll do it myself», abre la carpeta del juego desde Quiver y prepáralo como arriba (en Windows, con **Elegir ISO** en el launcher). Después, el botón **Play** de Quiver ya funciona.

**Actualizaciones:** desde la 0.4, el launcher consulta GitHub al abrirse. Si hay una versión nueva, muestra el botón **Actualizar a …**, que la descarga, comprueba su SHA256, la instala y reinicia el launcher. Tu juego, tus partidas y tus opciones se conservan. En Android, desde la 0.12, la app hace lo mismo sin pasar por el PC: pregunta, descarga la versión nueva, comprueba su SHA256 y abre el instalador de Android. La primera vez, Android te pide permitir que la app instale aplicaciones. Si una versión necesita además que exportes el juego otra vez desde el PC, la app lo dice antes de instalarla.

**¿Un antivirus lo marca?** En VirusTotal, 1 de 68 motores (Tamiza) marca el paquete como «Banker.Chepro». Es un falso positivo: el resto lo da por limpio. Las heurísticas desconfían de un `.exe` sin firma digital que descarga archivos (Zig, FFmpeg, las actualizaciones) y se reemplaza a sí mismo al actualizarse, que es justo lo que hace el launcher. Todo el código está en este repositorio, y el paquete se compila con un script público. Para comprobar que tu copia es la oficial, compara su huella con la que GitHub muestra junto al archivo en [Releases](https://github.com/abdiCobos/DivaExtendRecomp/releases):

```powershell
Get-FileHash DivaExtendRecomp-<versión>.zip -Algorithm SHA256
```

En el launcher también hay (pestañas **Opciones** y **DLC**):
- **Idioma:** Español (México), English, Português (Brasil) o el japonés original. La primera vez elige el idioma de Windows, y el propio launcher lo sigue. También se puede añadir una traducción hecha por otros: arrastra su parche `.xdelta` o su ISO traducida a la ventana.
- **DLC:** añade paquetes `.EDAT` (carpetas o `.zip`) y luego impórtalos en el juego: Opciones → Importar cont. adic.
- 60 FPS (experimental; en las canciones, también los Hz de tu monitor: 120, 144…), VSync, resolución 1x–8x, pantalla completa y volumen.
- Motor gráfico: OpenGL 3.3 (el recomendado), Vulkan (beta), Direct3D 11 (beta) o por software.

Tus partidas están en `game\data\ms\PSP\SAVEDATA` (botón **Partidas**).

Para usar tu propia música en el modo Edición y en el Cuarto DIVA, copia tus MP3, M4A, OGG, FLAC o WAV en `game\data\ms\MUSIC`. Si la carpeta no existe, créala.

## Traducciones

El juego solo salió en Japón. Este port lo traduce en tu equipo a partir de tu copia japonesa, así que las traducciones funcionan para cualquiera que tenga la ISO admitida:
- **Traducido:** unos 2 700 textos de la interfaz (menús, descripciones, módulos, objetos, títulos, modo Edición, opciones), la fuente del juego (con á é í ó ú ñ ü ¿ ¡) y unas 70 imágenes con texto (también el pizarrón del tutorial), redibujadas con [M PLUS Rounded 1c](https://fonts.google.com/specimen/M+PLUS+Rounded+1c).
- **Como en el original:** los títulos y las letras de las canciones se quedan en japonés. Las dificultades, los juicios y los rangos (EASY, COOL, PERFECT…) se quedan en inglés, como los muestra el juego japonés.
- **Archivos:** [`lang/`](lang). Cada línea es `dirección = texto`, donde la dirección es la de la frase japonesa en el ejecutable del juego, así que el repositorio no lleva texto del juego. Las correcciones son bienvenidas: los términos y el estilo están en [`docs/glosario.md`](docs/glosario.md).

## Compilar desde el código

Necesitas [git](https://git-scm.com) y [Python 3](https://www.python.org) en el PATH. La primera compilación instala CMake, Ninja y Zig con pip en `%LOCALAPPDATA%\DivaExtendRecomp\toolchain`, así que no hace falta Visual Studio.

```powershell
git clone https://github.com/abdiCobos/DivaExtendRecomp.git
cd DivaExtendRecomp
powershell -ExecutionPolicy Bypass -File scripts\setup.ps1
.\Launcher.bat
```

`setup.ps1` clona el [fork `diva-recomp` de psprecomp](https://github.com/Rhalekey/psprecomp) en el commit probado, le aplica los parches de `patches/` y compila el launcher y `allegrexrecomp`. Después elige tu ISO en el launcher y pulsa **Preparar**: deja el juego en `game/jp`, el C generado en `build/generated` y el ejecutable en `build\game\diva_extend.exe`.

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
| `src/` | Host del port (ventana, sonido, opciones), el launcher y el motor de traducción (`src/lang/`) | Sí |
| `lang/`, `fonts/` | Traducciones (`dirección = texto`, sin texto del juego) y la fuente libre de las imágenes | Sí |
| `game/`, `build/`, `refs/`, `tools/` | Tu volcado, el código generado, repos de referencia y herramientas descargadas | **No** |

## Créditos

- [psprecomp](https://github.com/sp00nznet/psprecomp) y el [fork `diva-recomp`](https://github.com/Rhalekey/psprecomp) (MIT)
- [ProjectDivaRecomp](https://github.com/Rhalekey/ProjectDivaRecomp) (MIT)
- [pspdecrypt](https://github.com/John-K/pspdecrypt) (GPL-3.0), usado como herramienta local aparte
- [ghidra-allegrex](https://github.com/kotcrab/ghidra-allegrex) y [psp-ghidra-scripts](https://github.com/pspdev/psp-ghidra-scripts)
- [M PLUS Rounded 1c](https://github.com/google/fonts/tree/main/ofl/mplusrounded1c), de The Rounded M+ Project Authors (SIL OFL 1.1, [`fonts/OFL.txt`](fonts/OFL.txt))
- [xdelta3](https://github.com/jmacd/xdelta) (Apache-2.0), incluido en el paquete para instalar parches de traducción de terceros
- La traducción española 3.0 de la comunidad, de Diva Fan Project, usada solo como referencia de dónde guarda el juego sus textos. Las traducciones de este proyecto están hechas desde cero.

Este proyecto se hace con ayuda de IA (Claude, de Anthropic), dirigido y probado por su autor. No está afiliado a SEGA ni a Crypton Future Media, ni cuenta con su respaldo. Si algún titular de derechos tiene dudas, abre un issue.

## Licencia

[MIT](LICENSE). Cubre solo el código y la documentación propios de este proyecto.
