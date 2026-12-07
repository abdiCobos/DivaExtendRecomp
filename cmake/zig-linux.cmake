# Compilar para Linux (x86_64, glibc) con el Zig del toolchain, desde Windows:
#   cmake -S . -B build/linux -G Ninja --toolchain cmake/zig-linux.cmake -DPSPRECOMP_LINUX_INCLUDE=tools/linux-include \
#         -DPSPRECOMP_LINUX_LIB=tools/linux-lib
# (cabeceras de SDL3 y GL, y libSDL3.so y libGL.so solo para enlazar; se copian de una distribución)
# glibc 2.31 (Ubuntu 20.04, 2020): el binario sirve en esa y en todas las posteriores (Steam Deck incluida).
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
set(DIVAEX_TC "$ENV{LOCALAPPDATA}/DivaExtendRecomp/toolchain/Scripts")
file(TO_CMAKE_PATH "${DIVAEX_TC}" DIVAEX_TC)
set(CMAKE_C_COMPILER "${DIVAEX_TC}/zcc.cmd")
set(CMAKE_C_COMPILER_TARGET x86_64-linux-gnu.2.31)
set(CMAKE_AR "${DIVAEX_TC}/zar.cmd" CACHE FILEPATH "")
set(CMAKE_RANLIB "${DIVAEX_TC}/zranlib.cmd" CACHE FILEPATH "")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
