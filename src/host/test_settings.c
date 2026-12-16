/* settings_load repara los settings.ini que creó la 0.10.4 con los valores corridos, sin tocar
 * lo que el jugador cambió después ni un archivo sano. Uso: test_settings <carpeta temporal> */
#undef NDEBUG   /* las pruebas se compilan en Release */
#include "settings.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void write_ini(const char *dir, const char *fps, const char *scale, const char *vol) {
    char p[1100];
    snprintf(p, sizeof p, "%s/settings.ini", dir);
    FILE *f = fopen(p, "w");
    assert(f);
    fprintf(f, "renderizador = d3d11\nescala = %s\nventana = sin_bordes\nsuavizado = 0\nmostrar_fps = %s\n"
               "volumen = %s\nvsync = 0\n60fps = 0\nidioma = es-MX\n", scale, fps, vol);
    fclose(f);
}

int main(int argc, char **argv) {
    assert(argc == 2);
    const char *dir = argv[1];

    /* tal cual la creó la 0.10.4 */
    write_ini(dir, "100", "0", "1");
    settings_load(dir);
    assert(!g_settings.d3d11 && !g_settings.software && g_settings.scale == 2 && g_settings.window_mode == 0);
    assert(g_settings.smooth && !g_settings.show_fps && g_settings.volume == 100 && g_settings.vsync);
    assert(!strcmp(g_settings.lang, "es-MX"));
    settings_load(dir);   /* ya guardada: la segunda vez no es la de la 0.10.4 */
    assert(g_settings.volume == 100 && !g_settings.show_fps);

    /* rota, pero el jugador subió la escala y el volumen: eso se queda */
    write_ini(dir, "100", "4", "70");
    settings_load(dir);
    assert(g_settings.scale == 4 && g_settings.volume == 70 && !g_settings.d3d11 && g_settings.vsync);

    /* sana (FPS a la vista): no se toca */
    write_ini(dir, "1", "1", "1");
    settings_load(dir);
    assert(g_settings.d3d11 && g_settings.scale == 1 && g_settings.volume == 1 && !g_settings.vsync && g_settings.show_fps);

    puts("settings: ok");
    return 0;
}
