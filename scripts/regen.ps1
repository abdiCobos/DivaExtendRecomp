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
    "08B93CFC",  # informe de errores de CRI (mensaje, argumento)
    "08B93C7C",  # segundo informe de errores de CRI (mensaje)
    "08B7C624",  # servidor de streams ADX, tras el try-lock (diagnóstico)
    "08B7B88C",  # adxstmf_stat_exec (diagnóstico)
    # rastreo de la capa de streams ADX (ver TRACE_HOOKS en src/host/main.c)
    "088E1D6C", "088E1604",  # menú de categorías (Free Play = 1); se descartaron como refresco del panel
    "0897E000",  # página de la lista de canciones (temporizador +260, ver docs/progreso.md)
    "08A9C870",  # lector del mando de Alchemy (oyente de eventos; ver psp_game_hook)
    "08963608", "0896366C", "089636D0", "08963754", "089637B8", "0896383C", "089638A0", "08963924", "08963988",  # consultas al gestor de entrada (ver INPUT_QUERY en main.c)
    "08B7C3D0", "08B7C7BC", "08B7C9F0", "08B7BD5C", "08B7C0A0", "08B7C16C", "08B7C448", "08B7CC24", "08B7DA4C", "08B7D884", "08B81494", "08B82464", "08B7EEFC", "08B7D844", "08B7D8B8", "088087E4", "089C60A0", "08A18F78", "08A19138", "08A75988", "08B8759C", "08B86E44"
)
& $X emit $E "$R\build\generated" divaex ($Hooks | ForEach-Object { "--hook"; $_ }) 2>&1 | Select-String "files changed|error" | ForEach-Object Line
