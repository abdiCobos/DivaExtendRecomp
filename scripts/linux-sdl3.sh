#!/bin/sh
# libSDL3.so.0 para el paquete de Linux, compilada en Ubuntu 22.04 (glibc 2.35) para que funcione en las
# distribuciones que no traen SDL3 (SteamOS, Ubuntu 24.04, Debian 12...). Los sistemas de vídeo y audio
# (X11, Wayland, PipeWire, PulseAudio, ALSA) SDL los abre al vuelo, así que no hace falta tenerlos todos.
# Se corre en Docker desde Windows (ver scripts/package.ps1):
#   docker run --rm -v "<repo>/scripts:/s:ro" -v "<repo>/tools/linux-sdl3:/out" ubuntu:22.04 sh /s/linux-sdl3.sh
set -eu
VER=3.4.18
SHA=9c75cf16330322c217dedd2e0609f1124f1b54b8633e763467b4684d0f4334a3
export DEBIAN_FRONTEND=noninteractive
apt-get update -qq
apt-get install -y -qq --no-install-recommends ca-certificates curl cmake ninja-build gcc g++ pkg-config \
    libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxss-dev libxfixes-dev libxtst-dev \
    libwayland-dev libxkbcommon-dev wayland-protocols libdecor-0-dev libegl-dev libgl-dev libgles-dev \
    libdrm-dev libgbm-dev libpulse-dev libasound2-dev libpipewire-0.3-dev libdbus-1-dev libudev-dev >/dev/null
cd /tmp
curl -fsSL -o sdl.tar.gz "https://github.com/libsdl-org/SDL/releases/download/release-$VER/SDL3-$VER.tar.gz"
got=$(sha256sum sdl.tar.gz | cut -d' ' -f1)
echo "SHA256 SDL3-$VER.tar.gz: $got"
if [ "$got" != "$SHA" ]; then echo "ERROR: SHA256 distinto"; exit 1; fi
tar xzf sdl.tar.gz
cmake -S "SDL3-$VER" -B b -G Ninja -DCMAKE_BUILD_TYPE=Release -DSDL_SHARED=ON -DSDL_STATIC=OFF -DSDL_TESTS=OFF \
    -DSDL_EXAMPLES=OFF -DSDL_INSTALL=OFF >/dev/null
cmake --build b >/dev/null
strip --strip-unneeded b/libSDL3.so.0.*
cp b/libSDL3.so.0.* /out/libSDL3.so.0
cp "SDL3-$VER/LICENSE.txt" /out/SDL3-LICENSE.txt
objdump -p /out/libSDL3.so.0 | grep -E "NEEDED|GLIBC_2\.[0-9]+" | sort -u | tail -12
ls -l /out
