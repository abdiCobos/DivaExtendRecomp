/* Cada traducción de la interfaz conserva los %s, %d... y los saltos de línea de su clave
 * (uno de más o de menos rompe el printf), y japonés y portugués traducen todas las claves. */
#include "ui_textos.h"
#include <stdio.h>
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
int main(void) {
    const int mal = check("en", UI_EN, sizeof UI_EN / sizeof UI_EN[0])
                  + check("ja", UI_JA, sizeof UI_JA / sizeof UI_JA[0])
                  + check("pt", UI_PT, sizeof UI_PT / sizeof UI_PT[0]);
    if (!mal) printf("ui: %zu textos en 3 idiomas, formatos OK\n", sizeof UI_EN / sizeof UI_EN[0]);
    return mal != 0;
}
