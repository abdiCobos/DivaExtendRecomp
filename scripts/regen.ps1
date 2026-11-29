# Regenera el C del juego desde el EBOOT reubicado, con los hooks del host.
#
#   powershell -ExecutionPolicy Bypass -File scripts\regen.ps1
#
# Los hooks llaman a psp_game_hook(addr) en src/host/main.c al entrar en esa dirección.
$R  = Split-Path -Parent $PSScriptRoot
$E  = "$R\game\jp\PSP_GAME\SYSDIR\NPJH50465_EBOOT.reloc.elf"
$X  = "$R\build\allegrexrecomp\tools\allegrexrecomp\allegrexrecomp.exe"
$Hooks = @(
    "089BC2DC",  # juicio de notas: avisa al mezclador de que suena una canción (SONG_FRAME_HOOK)
    "08A9C870",  # lector del mando de Alchemy (DIVAEX_PADLOG)
    "08ADC920",  # bucle de presentación: 60 FPS con DIVAEX_60FPS=1 (FPS60_HOOK)
    "08912740",  # instrucción de la traducción española en 0x0891273C (SONG37_HOOK)
    "08B93CFC",  # informe de errores de CRI (mensaje, argumento)
    "08B93C7C"   # segundo informe de errores de CRI (mensaje)
    # Para investigar una función, añádela aquí y ejecuta con DIVAEX_HOOKS=1 (ver trace_hook en main.c).
)
& $X emit $E "$R\build\generated" divaex ($Hooks | ForEach-Object { "--hook"; $_ }) 2>&1 | Select-String "files changed|error" | ForEach-Object Line
