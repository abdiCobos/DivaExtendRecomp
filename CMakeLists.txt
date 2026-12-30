cmake_minimum_required(VERSION 3.16)
project(DivaExtendRecomp C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# El código generado depende de la aritmética de MIPS: enteros que desbordan y
# memoria accedida con cualquier tipo.
add_compile_options(-fno-sanitize=undefined -fwrapv -fno-strict-aliasing)
# Sin información de depuración ni rutas absolutas en los objetos: el paquete lleva el runtime y el
# host compilados, y si no, llevarían las carpetas (y el usuario de Windows) de quien lo arma.
# DIVAEX_PROFILE vuelve a poner -g en sus objetivos.
add_compile_options(-g0 "-ffile-prefix-map=${CMAKE_SOURCE_DIR}=.")
# Zig compila por defecto para la CPU de quien compila: el runtime, el host y el launcher del paquete
# llevaban GFNI/VAES/AVX-VNNI y se cerraban con 0xC000001D en CPUs más viejas (issue #1, Coffee Lake).
# x86-64-v2 (SSE4.2) sirve desde 2009. El C del juego lo compila el launcher en cada PC (nativo).
if(CMAKE_SYSTEM_PROCESSOR STREQUAL "aarch64")
    # ARM (exploración de Android, cmake/zig-arm64.cmake): sin -mcpu, el genérico de arm64
elseif(CMAKE_C_COMPILER MATCHES "zcc")   # Zig (Windows, o Linux desde Windows)
    add_compile_options(-mcpu=x86_64_v2)
    add_link_options(-mcpu=x86_64_v2)
else()
    add_compile_options(-march=x86-64-v2)   # lo mismo con gcc o clang (Linux)
endif()
# Linux con Zig: sin símbolos ni depuración en los binarios (Zig los deja, con las rutas de quien compila).
if(NOT WIN32 AND CMAKE_C_COMPILER MATCHES "zcc")
    add_link_options(-s)
endif()

# psprecomp: de momento la copia parcheada en refs/ (ver patches/). Más adelante,
# un submódulo en third_party/psprecomp.
set(PSPRECOMP_DIR "${CMAKE_SOURCE_DIR}/refs/Rhalekey_psprecomp-diva" CACHE PATH "psprecomp")
set(PSPRECOMP_REAL_THREADS ON CACHE BOOL "El juego necesita hilos reales" FORCE)
# Vulkan solo necesita sus cabeceras, y el código de SDL3 (tools/, el de Android y Linux) las trae. Sin
# ellas se compila sin Vulkan; otra carpeta con vulkan/vulkan.h, con -DPSPRECOMP_VULKAN_INCLUDE.
file(GLOB DIVAEX_VULKAN "${CMAKE_SOURCE_DIR}/tools/sdl3-src/*/src/video/khronos")
set(PSPRECOMP_VULKAN_INCLUDE "${DIVAEX_VULKAN}" CACHE PATH "Carpeta con vulkan/vulkan.h")
add_subdirectory(${PSPRECOMP_DIR} psprecomp)

# Android: el runtime y el host en libdivart.so, que la APK carga con SDL. El C del juego no va aquí:
# es libdivagame.so, que arma el launcher del PC (--export-android) y que pide los psp_* de esta.
if(ANDROID)
    add_library(divart SHARED src/host/main.c src/host/audio_out.c src/host/settings.c src/host/sampler.c src/host/overlay.c src/host/dialogos.c
        src/lang/build.c src/lang/png.c src/lang/lang.c src/lang/cpk.c src/lang/font.c src/lang/image.c src/lang/ttf.c)   # los idiomas se arman en el teléfono
    target_link_libraries(divart PRIVATE "$<LINK_LIBRARY:WHOLE_ARCHIVE,psprecomp>" android)
    return()
endif()

# Ícono del launcher y del juego (assets/icono.ico, de scripts/icono.py) y su manifiesto, como recursos de Windows.
# Lo compila «zig rc»; el Python del toolchain está junto a zcc.cmd.
if(WIN32)
    get_filename_component(DIVAEX_TC_DIR "${CMAKE_C_COMPILER}" DIRECTORY)
    set(DIVAEX_ICON_RES "${CMAKE_BINARY_DIR}/icono.res")
    add_custom_command(OUTPUT ${DIVAEX_ICON_RES}
        COMMAND "${DIVAEX_TC_DIR}/python.exe" -m ziglang rc /fo "${DIVAEX_ICON_RES}" icono.rc
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/src/recursos"
        DEPENDS "${CMAKE_SOURCE_DIR}/src/recursos/icono.rc" "${CMAKE_SOURCE_DIR}/src/recursos/utf8.manifest" "${CMAKE_SOURCE_DIR}/assets/icono.ico"
        VERBATIM)
    set_source_files_properties(${DIVAEX_ICON_RES} PROPERTIES EXTERNAL_OBJECT TRUE GENERATED TRUE)
endif()

# Launcher (Win32 nativo): pide la ISO, prepara el juego, edita settings.ini y lo lanza.
if(WIN32)
    add_executable(diva_launcher WIN32 src/launcher/launcher.c src/launcher/xdelta.c src/launcher/prxreloc.c src/launcher/extend_iso.c src/launcher/dlc_lib.c src/host/settings.c src/dlc/dlc.c src/lang/lang.c src/lang/font.c src/lang/png.c src/lang/cpk.c src/lang/image.c ${DIVAEX_ICON_RES})
    # La versión que muestra el launcher y compara con los Releases; scripts\package.ps1 la fija.
    set(DIVAEX_VERSION "dev" CACHE STRING "Versión del paquete (dev: sin buscar actualizaciones)")
    target_compile_definitions(diva_launcher PRIVATE UNICODE _UNICODE "DIVAEX_VERSION=\"${DIVAEX_VERSION}\"")
    # zig cc ignora el -mwindows que pone WIN32: sin el subsistema explícito sale una terminal al abrirlo
    target_link_options(diva_launcher PRIVATE -municode -Wl,--subsystem,windows)
    target_link_libraries(diva_launcher PRIVATE comdlg32 shell32 bcrypt user32 gdi32 ole32 windowscodecs uuid urlmon xinput9_1_0 dwmapi)
endif()

# divaex (Linux): preparar y jugar desde la terminal, el mismo flujo que el launcher de Windows.
if(NOT WIN32)
    set(DIVAEX_SRC src/launcher/prxreloc.c src/launcher/extend_iso.c src/host/settings.c
                   src/lang/build.c src/lang/png.c src/lang/lang.c src/lang/cpk.c src/lang/font.c src/lang/image.c src/lang/ttf.c)
    add_executable(divaex src/launcher/divaex.c ${DIVAEX_SRC})
    target_link_libraries(divaex PRIVATE m)
endif()

# Prueba de src/dlc (ctest, o test_dlc <carpeta> para revisar .EDAT reales).
enable_testing()
add_executable(test_dlc src/dlc/test_dlc.c src/dlc/dlc.c src/lang/cpk.c)
if(WIN32)   # incluye src/launcher/dlc_lib.c
    target_link_libraries(test_dlc PRIVATE shell32)
endif()
add_test(NAME dlc COMMAND test_dlc)
add_executable(test_lang src/lang/test_lang.c src/lang/lang.c)
add_test(NAME lang COMMAND test_lang)
add_executable(test_font src/lang/test_font.c src/lang/font.c src/lang/lang.c)
add_test(NAME font COMMAND test_font)
add_executable(test_png src/lang/test_png.c src/lang/png.c src/lang/cpk.c src/lang/image.c src/host/overlay.c)
add_test(NAME png COMMAND test_png)
add_executable(test_ttf src/lang/test_ttf.c src/lang/ttf.c)
if(WIN32)
    target_link_libraries(test_ttf PRIVATE gdi32)
else()
    target_link_libraries(test_ttf PRIVATE m)
endif()
add_test(NAME ttf COMMAND test_ttf "${CMAKE_SOURCE_DIR}/fonts/MPLUSRounded1c-Bold.ttf")
add_executable(test_version src/launcher/test_version.c)
add_test(NAME version COMMAND test_version)
add_executable(test_ui src/launcher/test_ui.c)
add_test(NAME ui COMMAND test_ui "${CMAKE_SOURCE_DIR}/src")
if(NOT WIN32)   # sin sdk/ al lado, divaex solo da ese error: aquí, en japonés
    add_test(NAME divaex_idioma COMMAND divaex)
    set_tests_properties(divaex_idioma PROPERTIES ENVIRONMENT "LC_ALL=ja_JP.UTF-8" PASS_REGULAR_EXPRESSION "プログラムと同じ場所にsdk/がありません")
    add_executable(test_divaex src/launcher/test_divaex.c ${DIVAEX_SRC})   # incluye divaex.c
    target_link_libraries(test_divaex PRIVATE m)
    add_test(NAME divaex COMMAND test_divaex)
endif()
add_executable(test_settings src/host/test_settings.c src/host/settings.c)
add_test(NAME settings COMMAND test_settings "${CMAKE_CURRENT_BINARY_DIR}")
add_executable(test_dialogos src/host/test_dialogos.c)
target_include_directories(test_dialogos PRIVATE "${PSPRECOMP_DIR}/include")
add_test(NAME dialogos COMMAND test_dialogos "${CMAKE_SOURCE_DIR}/lang/letras.txt")
add_executable(test_reloc src/launcher/test_reloc.c src/launcher/prxreloc.c src/launcher/extend_iso.c src/lang/cpk.c)
add_test(NAME reloc COMMAND test_reloc "${CMAKE_CURRENT_BINARY_DIR}")
if(WIN32)
    add_executable(test_xdelta src/launcher/test_xdelta.c src/launcher/xdelta.c)
    add_test(NAME xdelta COMMAND test_xdelta)
endif()

# C generado desde tu EBOOT: nunca va a git.
set(DIVAEX_GEN_DIR "${CMAKE_SOURCE_DIR}/build/generated" CACHE PATH "C generado")
file(GLOB DIVAEX_GEN CONFIGURE_DEPENDS "${DIVAEX_GEN_DIR}/*.c")

# DIVAEX_TRACE=ON: traza y perfil de funciones (más lento; build aparte).
option(DIVAEX_TRACE "Compilar el código generado con PSPRECOMP_TRACE" OFF)

if(DIVAEX_GEN)
    # El código generado, compilado una vez y enlazado en las variantes del ejecutable.
    add_library(divaex_gen OBJECT ${DIVAEX_GEN})
    target_include_directories(divaex_gen PRIVATE "${DIVAEX_GEN_DIR}")
    target_link_libraries(divaex_gen PRIVATE psprecomp)
    set_source_files_properties(${DIVAEX_GEN} PROPERTIES
        COMPILE_OPTIONS "-O2;-w"
        COMPILE_DEFINITIONS "$<$<NOT:$<BOOL:${DIVAEX_TRACE}>>:PSPRECOMP_FAST_MEMORY>;$<$<BOOL:${DIVAEX_TRACE}>:PSPRECOMP_TRACE>")

    # DIVAEX_PROFILE=ON: símbolos (.pdb) para el perfilador por muestreo (DIVAEX_SAMPLE=<ms>).
    option(DIVAEX_PROFILE "Compilar con símbolos para perfilar" OFF)
    if(DIVAEX_PROFILE)
        target_compile_options(divaex_gen PRIVATE -g)
    endif()

    function(divaex_game name)
        add_executable(${name} src/host/main.c src/host/audio_out.c src/host/settings.c src/host/sampler.c src/host/overlay.c src/host/dialogos.c ${DIVAEX_ICON_RES}
                       $<TARGET_OBJECTS:divaex_gen>)
        target_include_directories(${name} PRIVATE "${DIVAEX_GEN_DIR}")
        target_link_libraries(${name} PRIVATE psprecomp)
        if(WIN32)
            target_link_libraries(${name} PRIVATE winmm gdi32 user32 dbghelp shell32)
        endif()
        if(DIVAEX_PROFILE)
            target_compile_options(${name} PRIVATE -g)
            target_link_options(${name} PRIVATE -g)
        endif()
        # Las llamadas del juego se anidan como llamadas del host: la pila del hilo
        # de arranque necesita el mismo tamaño que la de los hilos del juego.
        if(WIN32)
            target_link_options(${name} PRIVATE -Wl,--stack,67108864)
        endif()   # en Linux la pila del hilo principal la da ulimit (8 MB): ver main.c
    endfunction()

    divaex_game(diva_extend)
    # Para pruebas: la misma build sin pedir la GPU dedicada (usa la integrada en
    # un portátil con dos). Solo se compila si se pide: --target diva_extend_igpu.
    divaex_game(diva_extend_igpu)
    set_target_properties(diva_extend_igpu PROPERTIES EXCLUDE_FROM_ALL ON)
    target_compile_definitions(diva_extend_igpu PRIVATE DIVAEX_INTEGRATED_GPU)
endif()
