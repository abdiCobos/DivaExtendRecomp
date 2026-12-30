# Arma la APK mínima de Android (An1) sin Gradle, con las herramientas del SDK:
#   aapt2 (textos y pantallas) -> javac (SDLActivity de SDL3 y lo nuestro) -> d8 -> zip con las .so -> zipalign -> apksigner
# Necesita build\android-sdl3 (SDL3 compilado con el NDK), build\android (libdivart.so) y el paquete de scripts\package.ps1;
# ver docs/android.md.
# Sin -Keystore: APK de pruebas, firmada con la clave de depuración de ~/.android y depurable. Lo depurable deja
# copiar los datos con «adb shell run-as» (bench-android.ps1): lo que copia adb a la carpeta de la app es de «shell».
# Con -Keystore <archivo .jks>: APK para publicar, sin depurar, firmada con esa clave. apksigner pide la contraseña
# (o la lee de la variable DIVAEX_KS_PASS). Todas las actualizaciones deben llevar la misma clave.
param([string]$Sdk = $(if (Test-Path "$env:ANDROID_HOME\build-tools") { $env:ANDROID_HOME } else { "C:\AndroidSDK" }),
      [string]$Version = "",
      [string]$Keystore = "",
      [string]$Alias = "divaextend")
$ErrorActionPreference = "Stop"
$R = Split-Path $PSScriptRoot
if (-not $Version) { $Version = (git -C $R describe --tags --abbrev=0) -replace '^v' }
if ($Version -notmatch '^(\d+)\.(\d+)\.(\d+)$') { throw "versión no válida: $Version" }
$code = [int]$Matches[1] * 10000 + [int]$Matches[2] * 100 + [int]$Matches[3]   # 0.10.6 -> 1006: siempre crece
if ($Keystore -and -not (Test-Path $Keystore)) { throw "no existe la clave $Keystore" }
$bt = (Get-ChildItem "$Sdk\build-tools" | Sort-Object { [version]($_.Name -replace '-.*') } | Select-Object -Last 1).FullName
$jar = (Get-ChildItem "$Sdk\platforms" | Sort-Object { [int]($_.Name -replace '\D') } | Select-Object -Last 1).FullName + "\android.jar"
$sdl = (Get-ChildItem "$R\tools\sdl3-src" -Directory | Select-Object -First 1).FullName
$out = "$R\build\android-apk"
Remove-Item -Recurse -Force $out -ErrorAction SilentlyContinue
New-Item -ItemType Directory "$out\classes", "$out\lib\arm64-v8a" | Out-Null

# Los textos y la pantalla de ajustes, y el ícono, que es el del launcher (assets/icono.png, 256 px): Android lo escala a
# cada densidad. aapt2 escribe R.java, que usa AjustesActivity.
Copy-Item -Recurse "$R\src\android\res" "$out\res"
New-Item -ItemType Directory "$out\res\mipmap-xxxhdpi" | Out-Null
Copy-Item "$R\assets\icono.png" "$out\res\mipmap-xxxhdpi\ic_launcher.png"
# Lo que la app usa para armar los idiomas en el teléfono (android_build_lang, en main.c), y las huellas de lo que ella y
# el juego exportado tienen que compartir: si una versión las cambia, Actualizador.java avisa de que hay que exportar otra vez.
New-Item -ItemType Directory "$out\assets" | Out-Null
Copy-Item -Recurse "$R\lang", "$R\fonts" "$out\assets"
$pkg = "$R\build\package\DivaExtendRecomp\sdk"   # el del último scripts\package.ps1
(Get-FileHash "$pkg\include\psprecomp\*.h", "$pkg\hooks.txt").Hash | Set-Content "$out\assets\juego.txt"
& "$bt\aapt2.exe" compile --dir "$out\res" -o "$out\res.zip"
if ($LASTEXITCODE) { throw "aapt2 compile" }
& "$bt\aapt2.exe" link -o "$out\base.apk" "$out\res.zip" --manifest "$R\src\android\AndroidManifest.xml" -I $jar --java "$out\gen" `
    --min-sdk-version 30 --target-sdk-version 35 --version-code $code --version-name $Version $(if (-not $Keystore) { "--debug-mode" })
if ($LASTEXITCODE) { throw "aapt2" }

$java = @(Get-ChildItem -Recurse "$sdl\android-project\app\src\main\java", "$R\src\android\java", "$out\gen" -Filter *.java | ForEach-Object FullName)
& javac -nowarn -Xlint:-options --release 11 -encoding UTF-8 -classpath $jar -d "$out\classes" @java
if ($LASTEXITCODE) { throw "javac" }
& javac --release 11 -Xlint:-options -encoding UTF-8 -classpath "$out\classes;$jar" -d "$out\test" "$R\src\android\test\PruebaAjustesIni.java" "$R\src\android\test\PruebaActualizador.java"
if ($LASTEXITCODE) { throw "javac de las pruebas" }
foreach ($t in "PruebaAjustesIni", "PruebaActualizador") {
    & java -ea -classpath "$out\classes;$out\test;$jar" "io.github.abdicobos.divaextend.$t"
    if ($LASTEXITCODE) { throw $t }
}
& jar --create --file "$out\classes.jar" -C "$out\classes" .   # en un .jar: una por una no caben en la línea de órdenes
if ($LASTEXITCODE) { throw "jar" }
& "$bt\d8.bat" --release --min-api 30 --lib $jar --output $out "$out\classes.jar"
if ($LASTEXITCODE) { throw "d8" }

Copy-Item "$R\build\android-sdl3\libSDL3.so", "$R\build\android\libdivart.so" "$out\lib\arm64-v8a"
# FFmpeg para los videos (scripts/ffmpeg-android.sh); sin él, el juego corre sin videos
$ff = @(Get-ChildItem "$R\build\android-ffmpeg\lib\*.so" -ErrorAction SilentlyContinue)
$ff | Copy-Item -Destination "$out\lib\arm64-v8a"
# Sin símbolos: más pequeñas y sin las rutas de compilación (llevaban la carpeta del usuario)
& "$Sdk\ndk\$((Get-ChildItem "$Sdk\ndk" | Select-Object -Last 1).Name)\toolchains\llvm\prebuilt\windows-x86_64\bin\llvm-strip.exe" @(Get-ChildItem "$out\lib\arm64-v8a\*.so" | ForEach-Object FullName)
if ($LASTEXITCODE) { throw "llvm-strip" }
foreach ($so in Get-ChildItem "$out\lib\arm64-v8a\*.so") {
    if (Select-String -LiteralPath $so.FullName -SimpleMatch $env:USERNAME -Quiet) { throw "$($so.Name) lleva el nombre de usuario" }
}
python -I -c @"
import os, sys, zipfile
with zipfile.ZipFile(sys.argv[1], 'a', zipfile.ZIP_DEFLATED) as z:
    z.write(sys.argv[2] + '/classes.dex', 'classes.dex')
    for d, _, names in os.walk(sys.argv[2] + '/assets'):   # aapt2 -A guarda las subcarpetas con la barra de Windows
        for n in names: z.write(d + '/' + n, os.path.relpath(d + '/' + n, sys.argv[2]))
    for n in ['libSDL3.so', 'libdivart.so'] + sys.argv[3:]: z.write(sys.argv[2] + '/lib/arm64-v8a/' + n, 'lib/arm64-v8a/' + n)
"@ "$out\base.apk" $out @($ff | ForEach-Object Name)
if ($LASTEXITCODE) { throw "zip" }
& "$bt\zipalign.exe" -p -f 4 "$out\base.apk" "$out\aligned.apk"
if ($LASTEXITCODE) { throw "zipalign" }
$sign = if ($Keystore) { @("--ks", $Keystore, "--ks-key-alias", $Alias) + $(if ($env:DIVAEX_KS_PASS) { @("--ks-pass", "env:DIVAEX_KS_PASS") }) }
        else { @("--ks", "$HOME\.android\debug.keystore", "--ks-pass", "pass:android", "--ks-key-alias", "androiddebugkey") }
& "$bt\apksigner.bat" sign @sign --out "$out\DivaExtendRecomp.apk" "$out\aligned.apk"
if ($LASTEXITCODE) { throw "apksigner" }
Remove-Item "$out\DivaExtendRecomp.apk.idsig" -ErrorAction SilentlyContinue
Write-Host "APK $Version ($code)$(if (-not $Keystore) { ', de pruebas' }): $out\DivaExtendRecomp.apk ($([math]::Round((Get-Item "$out\DivaExtendRecomp.apk").Length / 1MB, 1)) MB)"
