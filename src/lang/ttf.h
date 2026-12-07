/* Texto con una fuente TrueType (contornos glyf), sin GDI ni FreeType: lo usa Linux para las imágenes
 * traducidas (en Windows las dibuja GDI). Sin hinting ni kerning, como TextOut. C puro. */
#ifndef DIVAEX_LANG_TTF_H
#define DIVAEX_LANG_TTF_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    const uint8_t *d;
    size_t n;
    uint32_t cmap, glyf, loca, hmtx;
    int loca_long, glyphs, hmetrics, upem, ascent, descent;   /* ascent/descent: usWinAscent/usWinDescent */
} ttf_font;

/* Lee las tablas de `d` (n bytes, que deben seguir vivos). Devuelve 1 si es una fuente TrueType válida. */
int ttf_open(ttf_font *f, const uint8_t *d, size_t n);

/* Dibuja `utf8` con el em de `px` píxeles, como CreateFont(-px) + TextOut(1, 1) de GDI: devuelve la
 * cobertura (0-255, w × h, libera con free), con w = ancho + 4, h = alto + 2 y la línea base en *base.
 * `sharp`: sin suavizado (cada píxel, tinta o no). NULL si no hay texto. */
uint8_t *ttf_text(const ttf_font *f, const char *utf8, int px, int sharp, int *w, int *h, int *base);

#endif
