# Arma la APK mínima de Android (An1) sin Gradle, con las herramientas del SDK:
#   javac (SDLActivity de SDL3 y DivaActivity) -> d8 -> aapt2 -> zip con las .so -> zipalign -> apksigner
# Necesita build\android-sdl3 (SDL3 compilado con el NDK) y build\android (libdivart.so); ver docs/android.md.
# Firma con la clave de depuración de ~/.android y es depurable: es una APK de pruebas. Lo depurable deja
# copiar los datos con «adb shell run-as»: lo que copia adb a la carpeta de la app es de «shell» y la app no lo lee.
param([string]$Sdk = $(if (Test-Path "$env:ANDROID_HOME\build-tools") { $env:ANDROID_HOME } else { "C:\AndroidSDK" }),
      [string]$Version = "0.10.4")
$ErrorActionPreference = "Stop"
$R = Split-Path $PSScriptRoot
$bt = (Get-ChildItem "$Sdk\build-tools" | Sort-Object { [version]($_.Name -replace '-.*') } | Select-Object -Last 1).FullName
$jar = (Get-ChildItem "$Sdk\platforms" | Sort-Object { [int]($_.Name -replace '\D') } | Select-Object -Last 1).FullName + "\android.jar"
$sdl = (Get-ChildItem "$R\tools\sdl3-src" -Directory | Select-Object -First 1).FullName
$out = "$R\build\android-apk"
Remove-Item -Recurse -Force $out -ErrorAction SilentlyContinue
New-Item -ItemType Directory "$out\classes", "$out\lib\arm64-v8a" | Out-Null

$java = @(Get-ChildItem -Recurse "$sdl\android-project\app\src\main\java", "$R\src\android\java" -Filter *.java | ForEach-Object FullName)
& javac -nowarn -Xlint:-options --release 11 -encoding UTF-8 -classpath $jar -d "$out\classes" @java
if ($LASTEXITCODE) { throw "javac" }
$classes = @(Get-ChildItem -Recurse "$out\classes" -Filter *.class | ForEach-Object FullName)
& "$bt\d8.bat" --release --min-api 29 --lib $jar --output $out @classes
if ($LASTEXITCODE) { throw "d8" }
& "$bt\aapt2.exe" link -o "$out\base.apk" --manifest "$R\src\android\AndroidManifest.xml" -I $jar `
    --min-sdk-version 29 --target-sdk-version 35 --version-code 1 --version-name $Version --debug-mode
if ($LASTEXITCODE) { throw "aapt2" }

Copy-Item "$R\build\android-sdl3\libSDL3.so", "$R\build\android\libdivart.so" "$out\lib\arm64-v8a"
# FFmpeg para los videos (scripts/ffmpeg-android.sh); sin él, el juego corre sin videos
$ff = @(Get-ChildItem "$R\build\android-ffmpeg\lib\*.so" -ErrorAction SilentlyContinue)
$ff | Copy-Item -Destination "$out\lib\arm64-v8a"
& "$Sdk\ndk\$((Get-ChildItem "$Sdk\ndk" | Select-Object -Last 1).Name)\toolchains\llvm\prebuilt\windows-x86_64\bin\llvm-strip.exe" "$out\lib\arm64-v8a\libdivart.so"
python -I -c @"
import sys, zipfile
with zipfile.ZipFile(sys.argv[1], 'a', zipfile.ZIP_DEFLATED) as z:
    z.write(sys.argv[2] + '/classes.dex', 'classes.dex')
    for n in ['libSDL3.so', 'libdivart.so'] + sys.argv[3:]: z.write(sys.argv[2] + '/lib/arm64-v8a/' + n, 'lib/arm64-v8a/' + n)
"@ "$out\base.apk" $out @($ff | ForEach-Object Name)
& "$bt\zipalign.exe" -p -f 4 "$out\base.apk" "$out\aligned.apk"
if ($LASTEXITCODE) { throw "zipalign" }
& "$bt\apksigner.bat" sign --ks "$HOME\.android\debug.keystore" --ks-pass pass:android --ks-key-alias androiddebugkey `
    --out "$out\DivaExtendRecomp.apk" "$out\aligned.apk"
if ($LASTEXITCODE) { throw "apksigner" }
Write-Host "APK: $out\DivaExtendRecomp.apk ($([math]::Round((Get-Item "$out\DivaExtendRecomp.apk").Length / 1MB, 1)) MB)"
