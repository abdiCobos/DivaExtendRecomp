/* settings_load y settings_save: los valores por defecto, guardar y leer cada campo, valores basura, y la
 * reparación de los settings.ini que creó la 0.10.4 con los valores corridos (sin tocar lo que el jugador
 * cambió después ni un archivo sano). Uso: test_settings <carpeta temporal> */
#undef NDEBUG   /* las pruebas se compilan en Release */
#include "settings.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
static DWORD WINAPI let_go(LPVOID file) { Sleep(60); CloseHandle(file); return 0; }
#endif

static void write_ini(const char *dir, const char *fps, const char *scale, const char *vol) {
    char p[1100];
    snprintf(p, sizeof p, "%s/settings.ini", dir);
    FILE *f = fopen(p, "w");
    assert(f);
    fprintf(f, "renderizador = d3d11\nescala = %s\nventana = sin_bordes\nsuavizado = 0\nmostrar_fps = %s\n"
               "volumen = %s\nvsync = 0\n60fps = 0\nidioma = es-MX\n", scale, fps, vol);
    fclose(f);
}

static void write_raw(const char *dir, const char *text) {
    char p[1100];
    snprintf(p, sizeof p, "%s/settings.ini", dir);
    FILE *f = fopen(p, "w");
    assert(f);
    fputs(text, f);
    fclose(f);
}

int main(int argc, char **argv) {
    assert(argc == 2);
    const char *dir = argv[1];

    /* instalación nueva, sin settings.ini: los valores por defecto (la 0.10.4 los tenía corridos) */
    char p[1100];
    snprintf(p, sizeof p, "%s/settings.ini", dir);
    remove(p);
    settings_load(dir);
    assert(g_settings.renderer == DIVAEX_GL && g_settings.scale == 2 && g_settings.window_mode == 0);
    assert(g_settings.smooth && !g_settings.show_fps && g_settings.volume == 100 && g_settings.vsync);
    assert(!g_settings.fps60 && !g_settings.wide && !g_settings.lang[0] && !g_settings.background && g_settings.touch_opacity == 50);

    /* guardar y leer devuelve cada campo */
    divaex_settings want = g_settings;
    want.renderer = DIVAEX_D3D11; want.scale = 5; want.window_mode = 2; want.smooth = 0; want.show_fps = 1; want.volume = 37;
    want.vsync = 0; want.fps60 = 2; want.tex_filter = 2; want.aniso = 8; want.wide = 1; want.touch_opacity = 80; want.background = 7;
    snprintf(want.lang, sizeof want.lang, "%s", "pt-BR");
    for (int i = 0; i < DIVAEX_BUTTONS; i++) { want.keys[i] = 10 + i; want.pads[i] = 1u << i; }
    g_settings = want;
    settings_save(dir);
    memset(&g_settings, 0, sizeof g_settings);
    settings_load(dir);
    assert(!memcmp(&g_settings, &want, sizeof want));
    for (int i = 0; i < DIVAEX_RENDERERS; i++) {   /* cada renderizador, con su nombre */
        g_settings.renderer = i;
        settings_save(dir);
        g_settings.renderer = -1;
        settings_load(dir);
        assert(g_settings.renderer == i);
    }
    assert(settings_renderer("vulkan") == DIVAEX_VULKAN && settings_renderer("otro") == DIVAEX_GL);

#ifdef _WIN32
    /* otro programa tiene abierto settings.ini un momento: se guarda igual */
    g_settings = want;
    HANDLE busy = CreateFileA(p, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    assert(busy != INVALID_HANDLE_VALUE);
    HANDLE t = CreateThread(NULL, 0, let_go, busy, 0, NULL);
    settings_save(dir);
    WaitForSingleObject(t, INFINITE);
    settings_load(dir);
    assert(!memcmp(&g_settings, &want, sizeof want));
#endif

    /* basura: cada clave se ignora y queda lo que había, no el mínimo; una lista de teclas incompleta tampoco cambia nada */
    write_raw(dir, "volumen = alto\nescala = dos\nvsync = quizá\nteclas = 1,2,3\n"
                   "idioma = un_idioma_con_un_nombre_demasiado_largo_para_caber\n");
    settings_load(dir);
    assert(g_settings.volume == 37 && g_settings.scale == 5 && !g_settings.vsync);
    assert(!strcmp(g_settings.lang, "pt-BR"));
    divaex_settings got = g_settings;   /* «teclas = 1,2,3» no entra: quedan las de siempre */
    settings_reset_controls();
    assert(!memcmp(got.keys, g_settings.keys, sizeof got.keys));

    /* tal cual la creó la 0.10.4 */
    write_ini(dir, "100", "0", "1");
    settings_load(dir);
    assert(g_settings.renderer == DIVAEX_GL && g_settings.scale == 2 && g_settings.window_mode == 0);
    assert(g_settings.smooth && !g_settings.show_fps && g_settings.volume == 100 && g_settings.vsync);
    assert(!strcmp(g_settings.lang, "es-MX"));
    settings_load(dir);   /* ya guardada: la segunda vez no es la de la 0.10.4 */
    assert(g_settings.volume == 100 && !g_settings.show_fps);

    /* rota, pero el jugador subió la escala y el volumen: eso se queda */
    write_ini(dir, "100", "4", "70");
    settings_load(dir);
    assert(g_settings.scale == 4 && g_settings.volume == 70 && g_settings.renderer == DIVAEX_GL && g_settings.vsync);

    /* sana (FPS a la vista): no se toca */
    write_ini(dir, "1", "1", "1");
    settings_load(dir);
    assert(g_settings.renderer == DIVAEX_D3D11 && g_settings.scale == 1 && g_settings.volume == 1 && !g_settings.vsync && g_settings.show_fps);

    puts("settings: ok");
    return 0;
}
