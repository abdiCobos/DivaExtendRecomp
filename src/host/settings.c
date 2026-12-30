/* Opciones del port: un INI sencillo, "clave = valor", con # para comentarios. */
#include "settings.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#endif

static const char *const RENDERER[DIVAEX_RENDERERS] = { "gl", "vulkan", "d3d11", "software" };
#define RENDERER_NAME RENDERER[clampi(g_settings.renderer, 0, DIVAEX_RENDERERS - 1)]

#define PAD(n) (1u << (n))
static const int DEFAULT_KEYS[DIVAEX_BUTTONS] = { 0x26, 0x27, 0x28, 0x25, 'Z', 'X', 'A', 'S', 'Q', 'W', 0x0D, 0x08 };
static const unsigned DEFAULT_PADS[DIVAEX_BUTTONS] = {
    PAD(11), PAD(14), PAD(12), PAD(13), PAD(0), PAD(1), PAD(2), PAD(3), PAD(9) | PAD(21), PAD(10) | PAD(22), PAD(6), PAD(4) };

/* con nombres: en la 0.10.4 se añadió d3d11 detrás de software y estos valores se corrieron un campo
 * (una instalación nueva salía con Direct3D 11, escala 0, volumen 1 % y sin VSync) */
divaex_settings g_settings = { .scale = 2, .smooth = 1, .volume = 100, .vsync = 1, .touch_opacity = 50 };   /* los controles, en settings_load */

const char *(*settings_text)(const char *es);
#define T(es) (settings_text ? settings_text(es) : (es))

void settings_reset_controls(void) {
    memcpy(g_settings.keys, DEFAULT_KEYS, sizeof DEFAULT_KEYS);
    memcpy(g_settings.pads, DEFAULT_PADS, sizeof DEFAULT_PADS);
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

int settings_renderer(const char *name) {
    int i = DIVAEX_RENDERERS - 1;
    while (i > 0 && strcmp(name, RENDERER[i])) i--;
    return i;
}

void settings_save(const char *data_dir) {
    static const char *const WIN[] = { "ventana", "sin_bordes", "completa" };
    static const char *const TEX[] = { "juego", "suave", "pixel" };
    char path[1100];
    snprintf(path, sizeof path, "%s/settings.ini", data_dir);
    char keys[DIVAEX_BUTTONS * 12] = "", pads[DIVAEX_BUTTONS * 12] = "";
    for (int i = 0; i < DIVAEX_BUTTONS; i++) {
        snprintf(keys + strlen(keys), sizeof keys - strlen(keys), i ? ",%d" : "%d", g_settings.keys[i]);
        snprintf(pads + strlen(pads), sizeof pads - strlen(pads), i ? ",%u" : "%u", g_settings.pads[i]);
    }
    /* a un .tmp y luego se reemplaza: si falla a medias (disco lleno, se cierra el programa), el settings.ini
     * anterior sigue entero en vez de quedar cortado y volver a los valores por defecto */
    char tmp[1110];
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *f = fopen(tmp, "w");
    if (!f) { fprintf(stderr, T("[ajustes] no se pudo escribir %s\n"), tmp); return; }
    fprintf(f,
        "# DivaExtendRecomp: opciones (las usa el juego al arrancar; el launcher las edita).\n"
        "\n"
        "# Renderizador: gl (OpenGL 3.3, recomendado), vulkan (en pruebas), d3d11 (Direct3D 11, Windows, en pruebas) o software (sin GPU, más lento).\n"
        "renderizador = %s\n"
        "# Resolución interna, de 1 a 8 veces la de la PSP (480x272). 1 para equipos modestos.\n"
        "escala = %d\n"
        "# Ventana: ventana, sin_bordes o completa. F11 o Alt+Enter cambian durante el juego.\n"
        "ventana = %s\n"
        "# Suavizar la imagen al escalarla: 1 sí, 0 no (píxeles nítidos).\n"
        "suavizado = %d\n"
        "# Mostrar el contador de FPS: 1 sí, 0 no.\n"
        "mostrar_fps = %d\n"
        "# Volumen general, de 0 a 100.\n"
        "volumen = %d\n"
        "# Sincronizar con el monitor (VSync): 1 sí (sin cortes en la imagen), 0 no.\n"
        "vsync = %d\n"
        "# FPS: 0 = 30 (como la PSP); 1 = 60 (experimental; casi duplica el trabajo de la gráfica);\n"
        "# 2 = 60, y en las canciones los del monitor (120, 144...; aún más trabajo).\n"
        "60fps = %d\n"
        "# Filtro de texturas (solo OpenGL): juego (el que pide el juego, como la PSP), suave o pixel.\n"
        "texturas = %s\n"
        "# Filtrado anisotrópico (solo OpenGL; el suelo y el escenario vistos en ángulo): 0 no, o 2, 4, 8, 16.\n"
        "anisotropico = %d\n"
        "# Pantalla ancha (experimental, solo OpenGL): 1 la imagen sigue la forma de la ventana (21:9, 32:9...)\n"
        "# y las canciones muestran más escenario a los lados; 0 la pantalla de la PSP con franjas.\n"
        "pantalla_ancha = %d\n"
        "# Opacidad de los botones táctiles (solo Android), de 10 a 100. El que se toca se ve entero.\n"
        "opacidad_botones = %d\n"
        "# Idioma: vacío para el japonés original, o el nombre de una traducción instalada (game\\lang).\n"
        "idioma = %s\n"
        "# Controles (los edita el launcher), en este orden: arriba, derecha, abajo, izquierda, cruz, círculo,\n"
        "# cuadrado, triángulo, L, R, START, SELECT. Teclas: código virtual de Windows. Mando: bits de los\n"
        "# botones con la numeración de SDL3 (21 y 22 son los gatillos). 0 = ninguno.\n"
        "teclas = %s\n"
        "mando = %s\n"
        "# Fondo del launcher: 0 portada, -1 una pantalla de carga al azar, 1 a 32 esa pantalla de carga.\n"
        "fondo = %d\n",
        RENDERER_NAME, g_settings.scale, WIN[clampi(g_settings.window_mode, 0, 2)],
        g_settings.smooth, g_settings.show_fps, g_settings.volume, g_settings.vsync, g_settings.fps60,
        TEX[clampi(g_settings.tex_filter, 0, 2)], g_settings.aniso, g_settings.wide, g_settings.touch_opacity, g_settings.lang, keys, pads, g_settings.background);
    const int ok = !ferror(f) & !fclose(f);
#ifdef _WIN32
    int tries = ok ? 10 : 0;   /* un antivirus o el indexador puede tenerlo abierto un instante */
    while (tries && !MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING)) if (--tries) Sleep(20);
    if (!tries) {
#else
    if (!ok || rename(tmp, path)) {
#endif
        fprintf(stderr, T("[ajustes] no se pudo guardar %s\n"), path);
        remove(tmp);
    }
}

static char *trim(char *s) {
    while (isspace((unsigned char)*s)) s++;
    char *e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1])) *--e = 0;
    return s;
}

/* La 0.10.4 creaba settings.ini con los valores corridos un campo (ver g_settings arriba). Se reconoce
 * por «mostrar_fps = 100»: el launcher solo guarda 0 o 1. Lo que todavía tenga el valor del fallo vuelve
 * al bueno; lo que el jugador cambió después se queda. */
static int g_broken_0104;
static int repair_0104(void) {
    if (!g_broken_0104) return 0;
    g_settings.renderer = DIVAEX_GL;                          /* «d3d11» */
    if (g_settings.scale <= 1) g_settings.scale = 2;          /* «escala = 0», 1 al leerla */
    if (g_settings.window_mode == 1) g_settings.window_mode = 0;   /* «sin_bordes» */
    g_settings.smooth = 1;
    g_settings.show_fps = 0;
    if (g_settings.volume == 1) g_settings.volume = 100;
    g_settings.vsync = 1;
    return 1;
}

/* El número de una clave. Con basura («volumen = alto») avisa y la clave se ignora: queda su valor por
 * defecto en vez del mínimo que daría atoi (volumen 0, el juego mudo). */
static int num(const char *key, const char *val, int *v) {
    char *end;
    const long n = strtol(val, &end, 10);
    if (end == val || *end) { fprintf(stderr, T("[ajustes] %s: «%s» no es un número; se ignora\n"), key, val); return 0; }
    *v = n < -1000000 ? -1000000 : n > 1000000 ? 1000000 : (int)n;
    return 1;
}

static void apply(const char *key, const char *val) {
    int v;
    if (!strcmp(key, "renderizador")) g_settings.renderer = settings_renderer(val);
    else if (!strcmp(key, "escala")) { if (num(key, val, &v)) g_settings.scale = clampi(v, 1, 8); }
    else if (!strcmp(key, "ventana"))
        g_settings.window_mode = !strcmp(val, "completa") ? 2 : !strcmp(val, "sin_bordes") ? 1 : 0;
    else if (!strcmp(key, "suavizado")) { if (num(key, val, &v)) g_settings.smooth = v != 0; }
    else if (!strcmp(key, "mostrar_fps")) { if (num(key, val, &v)) { g_settings.show_fps = v != 0; g_broken_0104 = v > 1; } }
    else if (!strcmp(key, "volumen")) { if (num(key, val, &v)) g_settings.volume = clampi(v, 0, 100); }
    else if (!strcmp(key, "vsync")) { if (num(key, val, &v)) g_settings.vsync = v != 0; }
    else if (!strcmp(key, "60fps")) { if (num(key, val, &v)) g_settings.fps60 = clampi(v, 0, 2); }
    else if (!strcmp(key, "pantalla_ancha")) { if (num(key, val, &v)) g_settings.wide = v != 0; }
    else if (!strcmp(key, "opacidad_botones")) { if (num(key, val, &v)) g_settings.touch_opacity = clampi(v, 10, 100); }
    else if (!strcmp(key, "texturas")) g_settings.tex_filter = !strcmp(val, "suave") ? 1 : !strcmp(val, "pixel") ? 2 : 0;
    else if (!strcmp(key, "anisotropico")) {   /* una potencia de 2 hasta 16; lo demás, el escalón de abajo */
        if (!num(key, val, &v)) return;
        v = clampi(v, 0, 16);
        g_settings.aniso = v >= 16 ? 16 : v >= 8 ? 8 : v >= 4 ? 4 : v >= 2 ? 2 : 0;
    }
    else if (!strcmp(key, "teclas") || !strcmp(key, "mando")) {
        /* una lista incompleta o con basura no cambia nada: mejor los controles de siempre que unos rotos */
        unsigned v[DIVAEX_BUTTONS];
        char *end = (char *)val;
        int n = 0;
        while (n < DIVAEX_BUTTONS) {
            char *p = end;
            v[n++] = (unsigned)strtoul(p, &end, 10);
            if (end == p) return;
            while (isspace((unsigned char)*end)) end++;
            if (*end != ',') break;
            end++;
        }
        if (n != DIVAEX_BUTTONS || *end) { fprintf(stderr, T("[ajustes] %s: se esperaban %d números\n"), key, DIVAEX_BUTTONS); return; }
        for (int i = 0; i < DIVAEX_BUTTONS; i++)
            if (key[0] == 't') g_settings.keys[i] = (int)(v[i] & 0xFF);
            else g_settings.pads[i] = v[i] & 0x7FFFFFu;   /* 23 bits: los 21 botones de SDL y los gatillos */
    }
    else if (!strcmp(key, "fondo")) { if (num(key, val, &v)) g_settings.background = clampi(v, -1, 32); }
    else if (!strcmp(key, "idioma")) {   /* cortado no se encontraría: mejor el japonés */
        if (strlen(val) < sizeof g_settings.lang) snprintf(g_settings.lang, sizeof g_settings.lang, "%s", val);
        else fprintf(stderr, T("[ajustes] idioma: «%s» es demasiado largo; se ignora\n"), val);
    }
    else fprintf(stderr, T("[ajustes] clave desconocida: %s\n"), key);
}

void settings_load(const char *data_dir) {
    settings_reset_controls();   /* un settings.ini de antes no los trae */
    char path[1100];
    snprintf(path, sizeof path, "%s/settings.ini", data_dir);
    FILE *f = fopen(path, "r");
    if (!f) {
        settings_save(data_dir);
        fprintf(stderr, T("[ajustes] creado %s con los valores por defecto\n"), path);
        return;
    }
    char line[256];
    g_broken_0104 = 0;
    while (fgets(line, sizeof line, f)) {
        char *s = trim(line);
        if (!*s || *s == '#' || *s == ';') continue;
        char *eq = strchr(s, '=');
        if (!eq) continue;
        *eq = 0;
        apply(trim(s), trim(eq + 1));
    }
    fclose(f);
    if (repair_0104()) {
        settings_save(data_dir);
        fprintf(stderr, T("[ajustes] %s venía de la 0.10.4 con los valores corridos: reparado\n"), path);
    }
    fprintf(stderr, T("[ajustes] %s: renderizador %s, escala %d, ventana %d, suavizado %d, fps %d, volumen %d, vsync %d, 60fps %d, texturas %d, anisotropico %d\n"),
            path, RENDERER_NAME, g_settings.scale, g_settings.window_mode,
            g_settings.smooth, g_settings.show_fps, g_settings.volume, g_settings.vsync, g_settings.fps60, g_settings.tex_filter, g_settings.aniso);
}
