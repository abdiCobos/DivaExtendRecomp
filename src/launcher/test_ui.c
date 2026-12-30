/* Cada traducción de la interfaz conserva los %s, %d... y los saltos de línea de su clave
 * (uno de más o de menos rompe el printf), y japonés y portugués traducen todas las claves.
 * Además, cada mensaje de divaex.c, build.c, settings.c, launcher.c y dlc_lib.c está en la tabla y pasa por T(), say() o logf_().
 * Uso: test_ui <carpeta src> */
#include "ui_textos.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void huella(const wchar_t *s, wchar_t *out) {   /* los formatos y \n, en orden */
    for (; *s; s++) {
        if (*s == L'\n') *out++ = L'n';
        else if (*s == L'%') { do *out++ = *s++; while (*s && !wcschr(L"sdcuX%", *s)); *out++ = *s; if (!*s) break; }
    }
    *out = 0;
}
static int check(const char *nombre, const wchar_t *const (*t)[2], size_t n) {
    int mal = 0;
    for (size_t i = 0; i < n; i++) {
        wchar_t a[64], b[64];
        huella(t[i][0], a); huella(t[i][1], b);
        if (wcscmp(a, b)) { fprintf(stderr, "%s %zu: formatos distintos (%ls / %ls)\n", nombre, i, a, b); mal++; }
    }
    for (size_t i = 0; i < sizeof UI_EN / sizeof UI_EN[0]; i++) {
        size_t j = 0;
        while (j < n && wcscmp(UI_EN[i][0], t[j][0])) j++;
        if (j == n) { fprintf(stderr, "%s: falta «%ls»\n", nombre, UI_EN[i][0]); mal++; }
    }
    return mal;
}

/* ---- los mensajes en el código: se comparan tal como están escritos, con sus escapes ---- */
static char *g_tabla;   /* ui_textos.h */
static int g_mal, g_mensajes;

static char *leer(const char *src, const char *nombre) {
    char p[1024];
    snprintf(p, sizeof p, "%s/%s", src, nombre);
    FILE *f = fopen(p, "rb");
    if (!f) { fprintf(stderr, "no se pudo leer %s\n", p); exit(1); }
    char *b = calloc(1, 1 << 20);
    const size_t n = fread(b, 1, (1 << 20) - 1, f);
    fclose(f);
    if (n == (1 << 20) - 1) { fprintf(stderr, "%s no cabe\n", p); exit(1); }
    return b;
}
static void mensaje(const char *s, int traducido) {
    char clave[4200];
    snprintf(clave, sizeof clave, "{ L\"%s\",", s);
    g_mensajes += traducido;
    if (traducido && strstr(g_tabla, clave)) return;
    for (const char *c = s; *c; c++) {   /* sin traducir solo vale lo que no lleva palabras («%s (%u KB)\n») */
        if (*c == '%') { while (c[1] && !strchr("sdcuxX%", *++c)) ; }
        else if (*c == '\\' && c[1]) c++;
        else if (islower((unsigned char)*c)) { fprintf(stderr, traducido ? "falta en ui_textos.h: «%s»\n" : "sin T() ni say(): «%s»\n", s); g_mal++; return; }
    }
}
static int palabra(const char *ini, const char *p, const char *w) {   /* w en p, y no como final de otro nombre */
    return !strncmp(p, w, strlen(w)) && (p == ini || (!isalnum((unsigned char)p[-1]) && p[-1] != '_'));
}
/* Los textos de una llamada desde detrás de su paréntesis; devuelve dónde acaba. */
static const char *llamada(const char *p, int traducido) {
    char s[4096];
    size_t n = 0;
    int hay = 0;
    const char *const ini = p;
    for (; *p; p++) {
        if (*p == '"') {   /* "a" "b" es un solo texto */
            for (hay = 1, p++; *p && *p != '"'; p++) {
                if (n + 3 > sizeof s) { fprintf(stderr, "texto demasiado largo\n"); exit(1); }
                if (*p == '\\') s[n++] = *p++;
                s[n++] = *p;
            }
            if (!*p) break;
            continue;
        }
        if (isspace((unsigned char)*p) || (*p == 'L' && p[1] == '"')) continue;
        if (hay) { s[n] = 0; mensaje(s, traducido); n = 0; hay = 0; }
        if (*p == ')') return p;
        if (*p == ',') traducido = 0;   /* say() traduce el formato, no lo que va dentro */
        if (palabra(ini, p, "T(")) p = llamada(p + 2, 1);
        else if (*p == '(') p = llamada(p + 1, traducido);
        else if (*p == '\'') { p += p[1] == '\\' ? 3 : 2; }
        if (!*p) break;
    }
    return p;
}
static void revisar(const char *src, const char *nombre) {
    char *b = leer(src, nombre);
    const int antes = g_mensajes;
    for (const char *p = b; *p; p++) {
        if (palabra(b, p, "say(")) p = llamada(p + 4, 1);
        else if (palabra(b, p, "T(")) p = llamada(p + 2, 1);
        else if (palabra(b, p, "logf_(")) p = llamada(p + 6, 1);
        else if (palabra(b, p, "printf(")) p = llamada(p + 7, 0);
        else if (palabra(b, p, "fprintf(stderr")) p = llamada(p + 14, 0);
        if (!*p) break;
    }
    if (g_mensajes == antes) { fprintf(stderr, "%s: ningún mensaje encontrado\n", nombre); g_mal++; }
    free(b);
}

int main(int argc, char **argv) {
    if (argc != 2) { fprintf(stderr, "Uso: test_ui <carpeta src>\n"); return 2; }
    g_tabla = leer(argv[1], "launcher/ui_textos.h");
    revisar(argv[1], "launcher/divaex.c");
    revisar(argv[1], "lang/build.c");
    revisar(argv[1], "host/settings.c");
    revisar(argv[1], "launcher/launcher.c");
    revisar(argv[1], "launcher/dlc_lib.c");
    const int mal = g_mal + check("en", UI_EN, sizeof UI_EN / sizeof UI_EN[0])
                  + check("ja", UI_JA, sizeof UI_JA / sizeof UI_JA[0])
                  + check("pt", UI_PT, sizeof UI_PT / sizeof UI_PT[0]);
    if (!mal) printf("ui: %zu textos en 3 idiomas, formatos OK; %d mensajes en el código, todos traducidos\n", sizeof UI_EN / sizeof UI_EN[0], g_mensajes);
    return mal != 0;
}
