# Arma el paquete para otros PC: build\package\DivaExtendRecomp\ y build\package\DivaExtendRecomp-<versión>.zip
#
#   powershell -ExecutionPolicy Bypass -File scripts\package.ps1 [-Version 0.1]
#
# Lleva el launcher, allegrexrecomp, xdelta3, el runtime ya compilado (sdk\lib), los objetos del
# host (sdk\host) y la lista de hooks. No lleva nada del juego, ni claves, ni código GPL: pspdecrypt
# y Zig los descarga el launcher al preparar el juego (ver scripts\paquete\AVISOS.txt).
param([string]$Version = "0.1")
$ErrorActionPreference = "Stop"
$R = Split-Path -Parent $PSScriptRoot
$env:PATH = "$env:LOCALAPPDATA\DivaExtendRecomp\toolchain\Scripts;$env:PATH"

# el launcher lleva su versión (la compara con los Releases de GitHub para avisar de las nuevas)
# El runtime se compila con las cabeceras de FFmpeg (vídeos); sus DLL las descarga el launcher.
$Ff = "$R\tools\ffmpeg-n8.1.3-9-g29e619e767-win64-lgpl-shared-8.1\include"
if (-not (Test-Path "$Ff\libavcodec\avcodec.h")) { "ERROR: faltan las cabeceras de FFmpeg en $Ff"; exit 1 }
# las mismas opciones que scripts\build.ps1: en un clon limpio, sin ellas CMake elegiría otro generador
# y otro compilador, y los objetos del host no estarían donde se copian abajo
# (solo la primera vez, como allí: cambiar el compilador de una caché ya hecha la borraría)
$Tc = "$env:LOCALAPPDATA\DivaExtendRecomp\toolchain"
if (-not (Test-Path "$R\build\game\build.ninja")) {
    cmake -S $R -B "$R\build\game" -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_C_COMPILER=$Tc\Scripts\zcc.cmd" "-DCMAKE_AR=$Tc\Scripts\zar.cmd" "-DCMAKE_RANLIB=$Tc\Scripts\zranlib.cmd" | Out-Null
}
cmake -S $R -B "$R\build\game" "-DDIVAEX_VERSION=$Version" "-DPSPRECOMP_FFMPEG_INCLUDE=$($Ff -replace '\\', '/')" | Out-Null
cmake --build "$R\build\game" --target diva_extend diva_launcher allegrexrecomp | Select-String " error"
if ($LASTEXITCODE -ne 0) { "ERROR: la compilación falló"; exit 1 }
# El launcher ofrece Vulkan: sin sus cabeceras el juego se compila sin él, sin error.
if (-not (Select-String -Quiet "PSPRECOMP_HAS_VULKAN" "$R\build\game\build.ninja")) { "ERROR: falta Vulkan (tools\sdl3-src, ver CMakeLists.txt)"; exit 1 }

# De las cabeceras del runtime, solo las que incluye el C generado (y las que incluyen ellas): si una actualización
# cambia alguna de las del paquete, el launcher compila el juego entero otra vez.
$Inc = "$R\refs\Rhalekey_psprecomp-diva\include\psprecomp"
$Heads = @(Select-String '^#include <psprecomp/(\w+\.h)>' "$R\build\generated\*.h", "$R\build\generated\*.c" | ForEach-Object { $_.Matches[0].Groups[1].Value } | Select-Object -Unique)
for ($i = 0; $i -lt $Heads.Count; $i++) {
    foreach ($m in Select-String '^#include "(\w+\.h)"' "$Inc\$($Heads[$i])") {
        if ($Heads -notcontains $m.Matches[0].Groups[1].Value) { $Heads += $m.Matches[0].Groups[1].Value }
    }
}
if (-not $Heads) { "ERROR: no hay C generado en build\generated (scripts\regen.ps1)"; exit 1 }

$P = "$R\build\package\DivaExtendRecomp"
if (Test-Path $P) { Remove-Item -Recurse -Force $P }
New-Item -ItemType Directory "$P\bin", "$P\sdk\include\psprecomp", "$P\sdk\lib", "$P\sdk\host", "$P\licencias" | Out-Null

Copy-Item "$R\build\game\diva_launcher.exe" "$P\DivaExtendRecomp.exe"
Copy-Item "$R\build\game\psprecomp\tools\allegrexrecomp\allegrexrecomp.exe" "$P\bin\"
Copy-Item (Get-ChildItem "$R\tools\xdelta3" -Recurse -Filter xdelta3.exe | Select-Object -First 1).FullName "$P\bin\"
$Heads | ForEach-Object { Copy-Item "$Inc\$_" "$P\sdk\include\psprecomp\" }
Copy-Item "$R\build\game\psprecomp\libpsprecomp.a" "$P\sdk\lib\"
$hostObj = Get-ChildItem "$R\build\game\CMakeFiles\diva_extend.dir\src\host\*.obj"
if ($hostObj.Count -lt 5) { "ERROR: faltan los objetos del host en build\game ($($hostObj.Count) de 5)"; exit 1 }   # sin ellos el juego no enlaza en ningún PC
$hostObj | Copy-Item -Destination "$P\sdk\host\"
Copy-Item "$R\build\game\icono.res" "$P\sdk\host\"
Copy-Item "$R\src\host\hooks.txt" "$P\sdk\"
Copy-Item -Recurse "$R\lang" "$P\lang"   # traducciones propias: solo «dirección = texto», sin texto del juego
Copy-Item -Recurse "$R\fonts" "$P\fonts" # M PLUS Rounded 1c (OFL) para las imágenes traducidas
Copy-Item "$R\scripts\paquete\LEEME.txt", "$R\scripts\paquete\README.txt", "$R\scripts\paquete\AVISOS.txt" $P
Copy-Item "$R\LICENSE" "$P\LICENSE.txt"
Copy-Item "$R\docs\licencias\*" "$P\licencias\"
# SDL3 (zlib) junto a donde el launcher deja diva_extend.exe: sin él solo funcionan los mandos XInput.
New-Item -ItemType Directory "$P\build\game" | Out-Null
Expand-Archive "$R\tools\SDL3-3.4.18-win32-x64.zip" "$P\sdl-tmp"
Move-Item "$P\sdl-tmp\SDL3.dll" "$P\build\game\"
Move-Item "$P\sdl-tmp\LICENSE.txt" "$P\licencias\SDL3-LICENSE.txt"
Remove-Item -Recurse "$P\sdl-tmp"

# Zig deja en cada objeto la ruta de su carpeta temporal (C:/Users/<usuario>/AppData/...), aunque se
# compile sin depuración: se tapa el usuario con «x» del mismo largo (COFF no lleva suma de control y
# en el .a no se mueve ningún desplazamiento).
$user = [Text.Encoding]::ASCII.GetBytes($env:USERNAME)
function Hide-User($Dir) {
foreach ($f in Get-ChildItem "$Dir\sdk" -Recurse -Include *.obj, *.o, *.a) {
    $b = [IO.File]::ReadAllBytes($f.FullName)
    for ($i = 0; $i -le $b.Length - $user.Length; $i++) {
        $j = 0; while ($j -lt $user.Length -and $b[$i + $j] -eq $user[$j]) { $j++ }
        if ($j -eq $user.Length) { for ($k = 0; $k -lt $j; $k++) { $b[$i + $k] = 0x78 } }
    }
    [IO.File]::WriteAllBytes($f.FullName, $b)
}
$leak = Get-ChildItem $Dir -Recurse -File | Where-Object { [Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes($_.FullName)).Contains($env:USERNAME) }
if ($leak) { "ERROR: el paquete lleva el nombre de usuario:"; $leak.FullName; exit 1 }

# Comprobación: que no se cuele nada del juego (EBOOT, CPK, ISO, C generado, claves).
$bad = Get-ChildItem $Dir -Recurse -File | Where-Object { $_.Extension -match '^\.(iso|cpk|edat|elf|pmf|xdelta)$' -or $_.Name -match '^divaex_' -or $_.Name -match 'EBOOT' }
if ($bad) { "ERROR: el paquete lleva archivos que no debe:"; $bad.FullName; exit 1 }
}
Hide-User $P

$zip = "$R\build\package\DivaExtendRecomp-$Version.zip"
if (Test-Path $zip) { Remove-Item $zip }
Compress-Archive -Path $P -DestinationPath $zip
$size = (Get-Item $zip).Length / 1MB
"Paquete: $zip ({0:N1} MB)" -f $size

# ---- Linux (Fase F): la orden divaex, allegrexrecomp, el runtime y el host para Linux, con Zig ----------
# Las cabeceras de SDL3 y GL y las bibliotecas para enlazar (tools\linux-include, tools\linux-lib) se
# copian de una distribución (ver docs\progreso.md); no van en el paquete.
$Li = "$R\tools\linux-include"; $Ll = "$R\tools\linux-lib"
if (-not (Test-Path "$Li\SDL3\SDL.h") -or -not (Test-Path "$Ll\libSDL3.so")) { "ERROR: faltan $Li o $Ll"; exit 1 }
cmake -S $R -B "$R\build\linux" -G Ninja --toolchain "$R\cmake\zig-linux.cmake" -DCMAKE_BUILD_TYPE=Release `
    "-DPSPRECOMP_LINUX_INCLUDE=$($Li -replace '\\', '/')" "-DPSPRECOMP_LINUX_LIB=$($Ll -replace '\\', '/')" `
    "-DPSPRECOMP_FFMPEG_INCLUDE=$($Ff -replace '\\', '/')" | Out-Null
$o = "CMakeFiles/diva_extend.dir/src/host"
ninja -C "$R\build\linux" divaex allegrexrecomp psprecomp "$o/main.c.o" "$o/audio_out.c.o" "$o/settings.c.o" "$o/sampler.c.o" "$o/overlay.c.o" "$o/dialogos.c.o" | Select-String " error"
if ($LASTEXITCODE -ne 0) { "ERROR: la compilación para Linux falló"; exit 1 }
if (-not (Select-String -Quiet "PSPRECOMP_HAS_VULKAN" "$R\build\linux\build.ninja")) { "ERROR: falta Vulkan en la versión de Linux (ver CMakeLists.txt)"; exit 1 }

$L = "$R\build\package\DivaExtendRecomp-linux"
if (Test-Path $L) { Remove-Item -Recurse -Force $L }
New-Item -ItemType Directory "$L\bin", "$L\sdk\include\psprecomp", "$L\sdk\lib", "$L\licencias" | Out-Null
Copy-Item "$R\build\linux\divaex" "$L\"
Copy-Item "$R\build\linux\psprecomp\tools\allegrexrecomp\allegrexrecomp" "$L\bin\"
$Heads | ForEach-Object { Copy-Item "$Inc\$_" "$L\sdk\include\psprecomp\" }
Copy-Item "$R\build\linux\psprecomp\libpsprecomp.a" "$L\sdk\lib\"
# el host en un solo libhost.a: un .o suelto de una versión anterior descomprimida debajo no se enlaza
& "$env:LOCALAPPDATA\DivaExtendRecomp\toolchain\Scripts\zar.cmd" rcs "$L\sdk\lib\libhost.a" (Get-ChildItem "$R\build\linux\$o\*.o").FullName
if ($LASTEXITCODE -ne 0 -or -not (Test-Path "$L\sdk\lib\libhost.a")) { "ERROR: no se pudo armar libhost.a"; exit 1 }
Copy-Item "$R\src\host\hooks.txt" "$L\sdk\"
Copy-Item "$R\scripts\prxdec\main.cpp" "$L\sdk\prxdec.cpp"   # nuestro main: el resto de pspdecrypt se descarga
Copy-Item -Recurse "$R\lang" "$L\lang"
Copy-Item -Recurse "$R\fonts" "$L\fonts"
Copy-Item "$R\scripts\paquete\LEEME-linux.txt" "$L\LEEME.txt"
# Quiver Launcher y RecompLauncher piden la ISO y ejecutan «divaex prepare». Solo en Linux, y en el repo con otro
# nombre y fuera de la raíz: Quiver leería uno en la raíz también para Windows, donde no hay divaex.
Copy-Item "$R\scripts\paquete\recomplauncher-linux.json" "$L\recomplauncher.json"
Copy-Item "$R\scripts\paquete\AVISOS.txt" $L
Copy-Item "$R\LICENSE" "$L\LICENSE.txt"
Copy-Item "$R\docs\licencias\*" "$L\licencias\"
# SDL3 para las distribuciones que no la traen (scripts\linux-sdl3.sh, en Docker); divaex usa la del sistema si la hay
$S3 = "$R\tools\linux-sdl3"
if (-not (Test-Path "$S3\libSDL3.so.0")) { "ERROR: falta $S3\libSDL3.so.0 (scripts\linux-sdl3.sh)"; exit 1 }
Copy-Item "$S3\libSDL3.so.0" "$L\sdk\lib\"
Copy-Item "$S3\SDL3-LICENSE.txt" "$L\licencias\"
Hide-User $L
$tgz = "$R\build\package\DivaExtendRecomp-$Version-linux.tar.gz"
python "$R\scripts\tar_linux.py" $L $tgz
if ($LASTEXITCODE -ne 0) { "ERROR: no se pudo armar el .tar.gz"; exit 1 }
"Paquete de Linux: $tgz ({0:N1} MB)" -f ((Get-Item $tgz).Length / 1MB)
