#!/bin/bash
# FFmpeg 8.1.3 para Android arm64, en WSL con clang + el sysroot del NDK de Windows.
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
NDK=/mnt/c/AndroidSDK/ndk/28.2.13676358/toolchains/llvm/prebuilt/windows-x86_64
SYSROOT=$NDK/sysroot
RES=$NDK/lib/clang/19
SRC=$HOME/ffmpeg-android/ffmpeg-8.1.3
OUT=$HOME/ffmpeg-android/out
mkdir -p $HOME/ffmpeg-android
cd $HOME/ffmpeg-android
[ -d $SRC ] || tar -xf "$ROOT/tools/ffmpeg-src/ffmpeg-8.1.3.tar.xz"
cd $SRC
T="--target=aarch64-linux-android29 --sysroot=$SYSROOT"
# El prefijo queda escrito en la biblioteca (avutil_configuration): uno neutro, sin la carpeta del usuario
./configure --prefix=/ffmpeg --target-os=android --arch=aarch64 --enable-cross-compile \
  --cc="clang $T" --cxx="clang++ $T" --ld="clang $T" --nm=llvm-nm --ar=llvm-ar --ranlib=llvm-ranlib --strip=llvm-strip \
  --extra-ldflags="-fuse-ld=lld -resource-dir=$RES -rtlib=compiler-rt -unwindlib=libunwind" \
  --enable-shared --disable-static --disable-programs --disable-doc --disable-everything --disable-debug \
  --disable-avdevice --disable-avfilter --disable-swscale --disable-network --disable-autodetect \
  --enable-decoder=h264,atrac3p,mp3,mp3float,aac,vorbis,opus,flac,alac,pcm_s16le,pcm_s24le,pcm_f32le \
  --enable-parser=h264,mpegaudio,aac,flac,opus,vorbis \
  --enable-demuxer=mp3,ogg,wav,flac,mov,aac \
  --enable-protocol=file
make -j16
make install DESTDIR=$OUT
ls -la $OUT/ffmpeg/lib/*.so
