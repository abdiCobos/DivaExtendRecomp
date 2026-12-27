# La prueba de rendimiento de scripts\bench.ps1, en el teléfono conectado por adb: partida nueva
# (en game/bench, sin tocar las partidas de la app) → menú → «ねこみみスイッチ» NORMAL, FPS y CPU por hilo
# durante la canción (de 150 a 162 s). Necesita la APK depurable instalada y el juego en la carpeta
# privada de la app (ver docs/android.md).
#
#   powershell -ExecutionPolicy Bypass -File scripts\bench-android.ps1 [-Scale 2] [-Smooth 1] [-Tag nombre] [-Env "CLAVE=valor",...]
#
# Resultado: build\bench\<tag>.txt (el registro del juego y la CPU por hilo) y un resumen en pantalla.
param([int]$Scale = 2, [int]$Smooth = 1, [string]$Tag = "android", [string[]]$Env = @())
$P = "io.github.abdicobos.divaextend"
$R = Split-Path -Parent $PSScriptRoot
$D = "$R\build\bench"
New-Item -ItemType Directory -Force $D | Out-Null
$env:MSYS_NO_PATHCONV = "1"

function Send-AppFile([string]$name, [string]$text) {
    $tmp = [IO.Path]::GetTempFileName()
    [IO.File]::WriteAllText($tmp, $text.Replace("`r", ""))
    adb push $tmp /data/local/tmp/divaex.tmp 2>$null | Out-Null
    adb shell "cat /data/local/tmp/divaex.tmp | run-as $P sh -c 'cat > files/$name'; rm /data/local/tmp/divaex.tmp"
    Remove-Item $tmp
}

# CPU de cada hilo: ticks de usuario y de sistema (campos 14 y 15 de /proc/.../stat), por nombre.
function Get-ThreadTicks([string]$procId) {
    $t = @{}
    adb shell "cd /proc/$procId/task && for t in *; do echo `$t'|'`$(cat `$t/comm)'|'`$(cat `$t/stat); done 2>/dev/null" | ForEach-Object {
        $f = $_ -split '\|', 3
        if ($f.Count -lt 3 -or $f[2].LastIndexOf(')') -lt 0) { return }
        $after = ($f[2].Substring($f[2].LastIndexOf(')') + 2)) -split ' '
        $t["$($f[1]) [$($f[0])]"] = [long]$after[11] + [long]$after[12]
    }
    $t
}

adb shell am force-stop $P
adb shell "run-as $P rm -rf files/game/bench; run-as $P mkdir -p files/game/bench"
Send-AppFile "game/bench/settings.ini" "renderizador = gl`nescala = $Scale`nsuavizado = $Smooth`nvsync = 1`n60fps = 2`nmostrar_fps = 0`npantalla_ancha = 0`nidioma = `n"
$auto = "circle,none,none,start,up,circle,none,none" + (",circle,none" * 50)
Send-AppFile "env.txt" ((@("SEGUNDOS=162", "DATOS=game/bench", "DIVAEX_MUTE=1", "DIVAEX_NOSHOT=1", "DIVAEX_AUTO=$auto") + $Env) -join "`n")

adb shell am start -n "$P/.DivaActivity" | Out-Null
$clock = [Diagnostics.Stopwatch]::StartNew()
Start-Sleep 2
$procId = (adb shell pidof $P).Trim()
while ($clock.Elapsed.TotalSeconds -lt 150) { Start-Sleep -Milliseconds 500 }
$a = Get-ThreadTicks $procId; $ta = $clock.Elapsed.TotalSeconds
while ($clock.Elapsed.TotalSeconds -lt 160) { Start-Sleep -Milliseconds 500 }
$b = Get-ThreadTicks $procId; $tb = $clock.Elapsed.TotalSeconds
$temp = adb shell dumpsys thermalservice | Select-String "Temperature\{.*mName=CPU" | Select-Object -Last 1   # la primera es una guardada, que puede ser vieja
while ((adb shell pidof $P) -and $clock.Elapsed.TotalSeconds -lt 200) { Start-Sleep 2 }
adb shell am force-stop $P
adb shell run-as $P rm files/env.txt

$log = "$D\$Tag.txt"
# el registro está junto al juego: DivaExtendRecomp, o la carpeta compartida de la app si el juego está en la privada
$src = if (adb shell run-as $P ls files/game/jp 2>$null) { "/sdcard/Android/data/$P/files/log.txt" } else { "/sdcard/DivaExtendRecomp/log.txt" }
adb shell cat $src | Set-Content -Encoding utf8 $log
$h = Select-String $log -Pattern '^\[host\] (\d+)s .* flips (\d+)' | ForEach-Object {
    [pscustomobject]@{ s = [int]$_.Matches[0].Groups[1].Value; f = [int]$_.Matches[0].Groups[2].Value } }
$x = $h | Where-Object { $_.s -ge 150 } | Select-Object -First 1
$y = $h | Where-Object { $_.s -ge 160 } | Select-Object -First 1
$out = @()
if ($x -and $y -and $y.s -gt $x.s) { $out += "FPS en la canción: {0:N1}" -f (($y.f - $x.f) / ($y.s - $x.s)) } else { $out += "FPS: sin datos" }
$secs = $tb - $ta
$out += "[cpu] {0:N1} s medidos; % de un núcleo por hilo (los que pasan del 0,5 %):" -f $secs
$total = 0.0
foreach ($k in $b.Keys) {
    if (-not $a.ContainsKey($k)) { continue }
    $pct = ($b[$k] - $a[$k]) / 100.0 / $secs * 100
    $total += $pct
    if ($pct -ge 0.5) { $out += [pscustomobject]@{ p = $pct; k = $k } }
}
$lines = @($out | Where-Object { $_ -is [string] }) + @($out | Where-Object { $_ -isnot [string] } | Sort-Object p -Descending | ForEach-Object { "[cpu] {0,6:N1} %  {1}" -f $_.p, $_.k })
$lines += "[cpu] {0,6:N1} %  TOTAL" -f $total
if ($temp) { $lines += "temperatura: $($temp.Line.Trim())" }
$lines | Add-Content -Encoding utf8 $log
$lines
Select-String $log -Pattern 'excep|crash|invalid' | Select-Object -First 3 | ForEach-Object Line
