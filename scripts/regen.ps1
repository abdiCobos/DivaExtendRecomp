# Regenera el C del juego desde el EBOOT reubicado, con los hooks del host.
#
#   powershell -ExecutionPolicy Bypass -File scripts\regen.ps1
#
# Los hooks llaman a psp_game_hook(addr) en src/host/main.c al entrar en esa dirección.
$R  = Split-Path -Parent $PSScriptRoot
$E  = "$R\game\jp\PSP_GAME\SYSDIR\NPJH50465_EBOOT.reloc.elf"
$X  = "$R\build\allegrexrecomp\tools\allegrexrecomp\allegrexrecomp.exe"
$Hooks = @(
    "08B93CFC",  # informe de errores de CRI (mensaje, argumento)
    "08B7C624",  # servidor de streams ADX, tras el try-lock (diagnóstico)
    "08B7B88C"   # adxstmf_stat_exec (diagnóstico)
)
& $X emit $E "$R\build\generated" divaex ($Hooks | ForEach-Object { "--hook"; $_ }) 2>&1 | Select-String "files changed|error" | ForEach-Object Line
