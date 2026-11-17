@echo off
rem Ejecuta el port (ya compilado) con sonido y sin limite de tiempo.
rem Manten Tab para avanzar rapido. El log queda en build\game\run.txt.
set "DIVAEX_MUTE=0"
set "DIVAEX_AUTO=0"
set "DIVAEX_TURBO=0"
set "ROOT=%~dp0"
if not exist "%ROOT%build\game\diva_extend.exe" (
  echo No encuentro build\game\diva_extend.exe. Compila primero con scripts\run.ps1
  pause
  exit /b 1
)
cd /d "%ROOT%build\game"
echo Iniciando DivaExtendRecomp... (cierra la ventana del juego para salir)
"%ROOT%build\game\diva_extend.exe" "%ROOT%game\jp\PSP_GAME\SYSDIR\NPJH50465_EBOOT.reloc.elf" "%ROOT%game\jp" "%ROOT%game\data" 2> "%ROOT%build\game\run.txt"
echo El juego se cerro (codigo %ERRORLEVEL%). Log: build\game\run.txt
