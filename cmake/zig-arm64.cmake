# Exploración de Android: compilar para arm64 (aarch64, glibc) con el Zig del toolchain, solo para ver
# si el código compila en ARM. No enlaza (no hay SDL3 ni GL de arm64); Android de verdad usará el NDK.
#   cmake -S . -B build/arm64 -G Ninja --toolchain cmake/zig-arm64.cmake -DPSPRECOMP_LINUX_INCLUDE=tools/linux-include \
#         -DPSPRECOMP_LINUX_LIB=tools/linux-lib
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR aarch64)
set(DIVAEX_TC "$ENV{LOCALAPPDATA}/DivaExtendRecomp/toolchain/Scripts")
file(TO_CMAKE_PATH "${DIVAEX_TC}" DIVAEX_TC)
set(CMAKE_C_COMPILER "${DIVAEX_TC}/zcc.cmd")
set(CMAKE_C_COMPILER_TARGET aarch64-linux-gnu.2.31)
set(CMAKE_AR "${DIVAEX_TC}/zar.cmd" CACHE FILEPATH "")
set(CMAKE_RANLIB "${DIVAEX_TC}/zranlib.cmd" CACHE FILEPATH "")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
