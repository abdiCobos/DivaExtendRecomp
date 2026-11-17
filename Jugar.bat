@echo off
rem Ejecuta el port (ya compilado) con sonido y sin límite de tiempo.
rem Requiere haber construido antes: scripts\run.ps1 o cmake --build build\game
rem Mantén Tab para avanzar rápido. El log queda en build\game\run.txt.
set DIVAEX_MUTE=0
set DIVAEX_AUTO=0
set DIVAEX_TURBO=0
pushd "%~dp0build\game"
diva_extend.exe "%~dp0game\jp\PSP_GAME\SYSDIR\NPJH50465_EBOOT.reloc.elf" "%~dp0game\jp" "%~dp0game\data" 2> run.txt
popd
