cmake_minimum_required(VERSION 3.16)
project(DivaExtendRecomp C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# El código generado depende de la aritmética de MIPS: enteros que desbordan y
# memoria accedida con cualquier tipo.
add_compile_options(-fno-sanitize=undefined -fwrapv -fno-strict-aliasing)

# psprecomp: de momento la copia parcheada en refs/ (ver patches/). Más adelante,
# un submódulo en third_party/psprecomp.
set(PSPRECOMP_DIR "${CMAKE_SOURCE_DIR}/refs/Rhalekey_psprecomp-diva" CACHE PATH "psprecomp")
set(PSPRECOMP_REAL_THREADS ON CACHE BOOL "El juego necesita hilos reales" FORCE)
add_subdirectory(${PSPRECOMP_DIR} psprecomp)

# Launcher (Win32 nativo): pide la ISO, prepara el juego, edita settings.ini y lo lanza.
if(WIN32)
    add_executable(diva_launcher WIN32 src/launcher/launcher.c)
    target_compile_definitions(diva_launcher PRIVATE UNICODE _UNICODE)
    target_link_options(diva_launcher PRIVATE -municode)
    target_link_libraries(diva_launcher PRIVATE comdlg32 shell32 bcrypt user32 gdi32 ole32 windowscodecs uuid)
endif()

# C generado desde tu EBOOT: nunca va a git.
set(DIVAEX_GEN_DIR "${CMAKE_SOURCE_DIR}/build/generated" CACHE PATH "C generado")
file(GLOB DIVAEX_GEN CONFIGURE_DEPENDS "${DIVAEX_GEN_DIR}/*.c")

# DIVAEX_TRACE=ON: traza y perfil de funciones (más lento; build aparte).
option(DIVAEX_TRACE "Compilar el código generado con PSPRECOMP_TRACE" OFF)

if(DIVAEX_GEN)
    add_executable(diva_extend src/host/main.c src/host/audio_out.c src/host/settings.c src/host/sampler.c ${DIVAEX_GEN})
    target_include_directories(diva_extend PRIVATE "${DIVAEX_GEN_DIR}")
    target_link_libraries(diva_extend PRIVATE psprecomp winmm gdi32 user32 dbghelp)
    # DIVAEX_PROFILE=ON: símbolos (.pdb) para el perfilador por muestreo (DIVAEX_SAMPLE=1).
    option(DIVAEX_PROFILE "Compilar con símbolos para perfilar" OFF)
    if(DIVAEX_PROFILE)
        add_compile_options(-g)
        target_compile_options(diva_extend PRIVATE -g)
        target_link_options(diva_extend PRIVATE -g)
    endif()
    set_source_files_properties(${DIVAEX_GEN} PROPERTIES
        COMPILE_OPTIONS "-O2;-w"
        COMPILE_DEFINITIONS "$<$<NOT:$<BOOL:${DIVAEX_TRACE}>>:PSPRECOMP_FAST_MEMORY>;$<$<BOOL:${DIVAEX_TRACE}>:PSPRECOMP_TRACE>")
    # Las llamadas del juego se anidan como llamadas del host: la pila del hilo
    # de arranque necesita el mismo tamaño que la de los hilos del juego.
    target_link_options(diva_extend PRIVATE -Wl,--stack,67108864)
endif()
