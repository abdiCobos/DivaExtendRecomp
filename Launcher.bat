@echo off
rem Abre el launcher de DivaExtendRecomp (build\game\diva_launcher.exe).
if not exist "%~dp0build\game\diva_launcher.exe" (
  echo Falta build\game\diva_launcher.exe. Compila con: powershell -ExecutionPolicy Bypass -File scripts\build.ps1
  pause
  exit /b 1
)
start "" "%~dp0build\game\diva_launcher.exe"
