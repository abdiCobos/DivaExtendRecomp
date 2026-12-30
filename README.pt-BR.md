<p align="center">
  <img src="assets/icono.png" width="112" alt="">
</p>

<h1 align="center">DivaExtendRecomp</h1>

<p align="center">
  <b>Hatsune Miku: Project DIVA extend, nativo no Windows.</b><br>
  Uma recompilação estática do jogo de PSP. Você precisa da sua própria cópia.
</p>

<p align="center">
  <a href="https://github.com/abdiCobos/DivaExtendRecomp/releases/latest"><img src="https://img.shields.io/github/v/release/abdiCobos/DivaExtendRecomp?label=download&color=F39C12" alt="download"></a>
  <img src="https://img.shields.io/badge/status-jog%C3%A1vel-39C5BB" alt="status: jogável">
  <img src="https://img.shields.io/badge/Windows-10%20%7C%2011-0078D4" alt="Windows 10 | 11">
  <a href="LICENSE"><img src="https://img.shields.io/badge/licen%C3%A7a-MIT-E4007F" alt="licença: MIT"></a>
</p>

<p align="center">
  <a href="https://quiverlauncher.com/apps/hatsune-miku-project-diva-extend-divaextendrecomp"><img src="https://quiverlauncher.com/badges/available-on-quiver.png" alt="Available on Quiver Launcher" height="56" /></a>
</p>

<p align="center">
  <a href="README.md">English</a> · <a href="README.es.md">Español</a> · <b>Português</b>
</p>

Recompilação estática de *Hatsune Miku: Project DIVA extend* (PSP, NPJH50465 v1.01) em um programa nativo para **Windows**, jogável em **japonês, português do Brasil, inglês ou espanhol do México**. Também há um app experimental para **Android** e uma versão para **Linux** em desenvolvimento.

> **Status: já dá para jogar no Windows, em fase de testes.** As músicas, os menus, as partidas salvas, a Sala DIVA, a loja, o modo Edição e os DLC funcionam, nos 30 FPS originais ou em 60 opcionais, até com uma placa de vídeo integrada. A interface, a fonte e as imagens com texto estão traduzidas para o português do Brasil, o inglês e o espanhol do México. O launcher recebe a sua ISO, baixa o pspdecrypt e o compilador Zig dos sites oficiais e compila o jogo no seu computador. O progresso é registrado em [`docs/progreso.md`](docs/progreso.md), em espanhol.

## Você precisa da sua própria cópia do jogo

Este repositório **não inclui arquivos do jogo, assets, chaves nem código gerado a partir dele**, e não os aceitará. Você precisa de uma cópia sua, legal e extraída por você. Tudo o que deriva dela é gerado no seu computador, em `build/`, e nunca deve ser compartilhado.

Servem duas cópias da versão japonesa **NPJH50465 v1.01**: a da PSN (SHA1 da ISO `1549099B9C2254088B87853B8554AFA840949D9F`) e a do UMD em que se baseiam os patches de fãs, `…JPN_PSP-BAHAMUT.iso` (SHA1 `02DE8C0E2F637FDF155A8BD2AC657013AC49D486`). O launcher confere isso antes de qualquer coisa. Uma ISO traduzida por fãs (por exemplo, a inglesa v2.0 rev3 ou a espanhola 3.01) também serve sozinha: o launcher confere que o código do jogo é o japonês e prepara o jogo com ela, já traduzido. Nesse caso, os idiomas incluídos não ficam disponíveis, porque eles traduzem o texto japonês. Para ter os dois, prepare com a ISO japonesa e arraste a traduzida para a janela como idioma.

## Como jogar

Requisitos: Windows 10 ou 11 de 64 bits, uma placa de vídeo com OpenGL 3.3 (uma integrada já serve), cerca de 3 GB livres e internet na primeira vez que você prepara o jogo.

1. Baixe o pacote (`DivaExtendRecomp-<versão>.zip`, cerca de 4 MB) em [Releases](https://github.com/abdiCobos/DivaExtendRecomp/releases) ou monte-o você mesmo (veja abaixo). Extraia onde quiser.
2. Abra `DivaExtendRecomp.exe`, clique em **Escolher ISO** e escolha a sua ISO.
3. Clique em **Preparar**. Isso é feito uma única vez e leva cerca de 5 minutos. Ele extrai a ISO, descriptografa o executável com o [pspdecrypt](https://github.com/John-K/pspdecrypt), traduz o código do jogo para C, compila com o [Zig](https://ziglang.org) e monta as versões em português, inglês e espanhol. As duas ferramentas são baixadas dos sites oficiais (o Zig, de um dos espelhos da comunidade, que são muito mais rápidos) e conferidas com um hash SHA256.
4. Clique em **JOGAR**.

Teclado: setas = direcional · Z = × · X = ○ · A = □ · S = △ · Q / W = L / R · Enter = START · Backspace = SELECT. Controles de Xbox, PlayStation (DS4/DualSense), Nintendo e outros funcionam sem configurar nada. Teclas e botões podem ser trocados na aba **Controles** do launcher. O launcher também pode ser usado com o controle (direcional ou analógico para se mover, A/Xis para escolher, B/Círculo para voltar, Start para jogar) ou com as setas e Enter. Segure Tab para acelerar logos e carregamentos. F11 ou Alt+Enter: tela cheia.

**Linux (em desenvolvimento):** extraia `DivaExtendRecomp-<versão>-linux.tar.gz`, execute uma vez `./divaex prepare /caminho/da/sua.iso` nessa pasta (cerca de 5 minutos) e depois `./divaex`. Aceita as mesmas ISOs que no Windows, inclusive as traduzidas por fãs. Para digitar um nome no modo Edição é preciso ter `zenity` ou `kdialog`.

**Android (experimental, Android 11 ou superior, arm64):** o jogo é preparado em um PC e depois copiado para o celular.
1. Prepare o jogo no PC e clique em **Android** no launcher (no Linux, `./divaex export-android <pasta>`).
2. Copie a pasta `DivaExtendRecomp` que ele cria (cerca de 2 GB) para o armazenamento interno do celular, ao lado de `Download`.
3. Instale `DivaExtendRecomp-<versão>-android.apk`, de [Releases](https://github.com/abdiCobos/DivaExtendRecomp/releases), e conceda **Acesso a todos os arquivos** quando ele pedir. Durante o jogo, "voltar" abre as configurações.

**Pelo Quiver Launcher:** se ele disser "This isn't a copy this game takes" com uma ISO traduzida por fãs, a sua ISO ainda pode estar certa: o Quiver a compara com uma lista de hashes, e este port confere o código do jogo que está dentro dela. Escolha "I've already set it up / I'll do it myself", abra a pasta do jogo pelo Quiver e prepare-o como acima (no Windows, com **Escolher ISO** no launcher). Depois disso, o botão **Play** do Quiver já funciona.

**Atualizações:** desde a 0.4, o launcher consulta o GitHub ao abrir. Se houver uma versão nova, ele mostra o botão **Atualizar para …**, que a baixa, confere o SHA256, instala e reinicia o launcher. Seu jogo, suas partidas e suas opções são mantidos. No Android, desde a 0.12, o app faz o mesmo sem precisar de PC: pergunta, baixa a versão nova, confere o SHA256 e abre o instalador do Android. Na primeira vez, o Android pede para permitir que o app instale aplicativos. Se uma versão também exigir exportar o jogo de novo pelo PC, o app avisa antes de instalá-la.

**Algum antivírus acusou?** No VirusTotal, 1 de 68 motores (Tamiza) marca o pacote como "Banker.Chepro". É um falso positivo: todos os outros dizem que está limpo. As heurísticas desconfiam de um `.exe` sem assinatura digital que baixa arquivos (Zig, FFmpeg, atualizações) e substitui a si mesmo ao se atualizar, que é justamente o que o launcher faz. Todo o código está neste repositório, e o pacote é compilado por um script público. Para conferir se a sua cópia é a oficial, compare o hash dela com o que o GitHub mostra ao lado do arquivo em [Releases](https://github.com/abdiCobos/DivaExtendRecomp/releases):

```powershell
Get-FileHash DivaExtendRecomp-<versão>.zip -Algorithm SHA256
```

O launcher também tem (abas **Opções** e **DLC**):
- **Idioma:** Português (Brasil), English, Español (México) ou o japonês original. Na primeira vez ele escolhe o idioma do Windows, e o próprio launcher o acompanha. Também dá para adicionar uma tradução feita por outras pessoas: arraste o patch `.xdelta` ou a ISO traduzida para a janela.
- **DLC:** adicione pacotes `.EDAT` (pastas ou `.zip`) e depois importe-os no jogo: Opções → Importar Cont. Adic.
- 60 FPS (experimental; nas músicas, também os Hz do seu monitor: 120, 144…), VSync, resolução de 1x a 8x, tela cheia e volume.
- Motor gráfico: OpenGL 3.3 (o recomendado), Vulkan (beta), Direct3D 11 (beta) ou por software.

Suas partidas ficam em `game\data\ms\PSP\SAVEDATA` (botão **Partidas**).

Para usar sua própria música no modo Edição e na Sala DIVA, copie seus arquivos MP3, M4A, OGG, FLAC ou WAV para `game\data\ms\MUSIC`. Se a pasta não existir, crie-a.

## Traduções

O jogo só foi lançado no Japão. Este port o traduz no seu computador a partir da sua cópia japonesa, então as traduções funcionam para qualquer pessoa que tenha a ISO compatível:
- **Traduzido:** cerca de 2.700 textos da interface (menus, descrições, módulos, itens, títulos, modo Edição, opções), a fonte do jogo (com á à â ã ç é ê í ó ô õ ú) e cerca de 70 imagens com texto (inclusive o quadro-negro do tutorial), redesenhadas com [M PLUS Rounded 1c](https://fonts.google.com/specimen/M+PLUS+Rounded+1c).
- **Como no original:** os títulos e as letras das músicas continuam em japonês. As dificuldades, os julgamentos e as classificações (EASY, COOL, PERFECT…) continuam em inglês, como no jogo japonês.
- **Arquivos:** [`lang/`](lang). Cada linha é `endereço = texto`, em que o endereço é o da frase japonesa no executável do jogo, então o repositório não contém nenhum texto do jogo. Correções são bem-vindas: os termos e o estilo estão em [`docs/glosario.md`](docs/glosario.md), em espanhol.

## Compilar a partir do código

Você precisa do [git](https://git-scm.com) e do [Python 3](https://www.python.org) no PATH. A primeira compilação instala CMake, Ninja e Zig com pip em `%LOCALAPPDATA%\DivaExtendRecomp\toolchain`, então não é preciso ter o Visual Studio.

```powershell
git clone https://github.com/abdiCobos/DivaExtendRecomp.git
cd DivaExtendRecomp
powershell -ExecutionPolicy Bypass -File scripts\setup.ps1
.\Launcher.bat
```

`setup.ps1` clona o [fork `diva-recomp` do psprecomp](https://github.com/Rhalekey/psprecomp) no commit testado, aplica os patches de `patches/` e compila o launcher e o `allegrexrecomp`. Depois, escolha a sua ISO no launcher e clique em **Preparar**: o jogo extraído fica em `game/jp`, o C gerado em `build/generated` e o executável em `build\game\diva_extend.exe`.

Depois de mudar o código:
- `scripts\build.ps1` recompila o jogo.
- `scripts\regen.ps1` gera o C de novo; é necessário depois de editar a lista de hooks em `src/host/hooks.txt`.
- `scripts\package.ps1` monta o pacote para outros PCs em `build\package\`.

## Como funciona

O código MIPS (Allegrex) do jogo é traduzido de antemão para C com o [psprecomp](https://github.com/sp00nznet/psprecomp). Ele é vinculado a um runtime que reimplementa o firmware do PSP (HLE) e a sua GPU, dentro de um pequeno host feito com SDL3. Segue a abordagem do [ProjectDivaRecomp](https://github.com/Rhalekey/ProjectDivaRecomp), o port do primeiro Project DIVA.

| Pasta | Conteúdo | No git |
|---|---|---|
| `scripts/` | Ferramentas do projeto: leitor de CPK, inspetor de PRX, cobertura de NIDs, descriptografador | Sim |
| `docs/` | Notas de engenharia reversa (sem dados do jogo) | Sim |
| `src/` | Host do port (janela, som, opções), o launcher e o motor de tradução (`src/lang/`) | Sim |
| `lang/`, `fonts/` | Traduções (`endereço = texto`, sem textos do jogo) e a fonte livre das imagens | Sim |
| `game/`, `build/`, `refs/`, `tools/` | Sua cópia extraída, o código gerado, repositórios de referência e ferramentas baixadas | **Não** |

## Créditos

- [psprecomp](https://github.com/sp00nznet/psprecomp) e o [fork `diva-recomp`](https://github.com/Rhalekey/psprecomp) (MIT)
- [ProjectDivaRecomp](https://github.com/Rhalekey/ProjectDivaRecomp) (MIT)
- [pspdecrypt](https://github.com/John-K/pspdecrypt) (GPL-3.0), usado como ferramenta local separada
- [ghidra-allegrex](https://github.com/kotcrab/ghidra-allegrex) e [psp-ghidra-scripts](https://github.com/pspdev/psp-ghidra-scripts)
- [M PLUS Rounded 1c](https://github.com/google/fonts/tree/main/ofl/mplusrounded1c), de The Rounded M+ Project Authors (SIL OFL 1.1, [`fonts/OFL.txt`](fonts/OFL.txt))
- [xdelta3](https://github.com/jmacd/xdelta) (Apache-2.0), incluído no pacote para instalar patches de tradução de terceiros
- A tradução espanhola 3.0 da comunidade, do Diva Fan Project, usada apenas como referência de onde o jogo guarda os textos. As traduções deste projeto são feitas do zero.

Este projeto é feito com a ajuda de IA (Claude, da Anthropic), dirigido e testado por quem o criou. Não é afiliado à SEGA nem à Crypton Future Media, nem tem o apoio delas. Se algum titular de direitos tiver dúvidas, abra uma issue.

## Licença

[MIT](LICENSE). Cobre apenas o código e a documentação próprios deste projeto.
