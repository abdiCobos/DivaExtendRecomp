#include "image.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Los estilos, medidos sobre las imágenes del juego. */
static const lang_image_style STYLES[] = {
    /* cabeceras de pantalla (menu_title_*): cian claro a gris azulado, sin borde, ~12 px de alto */
    { "cabecera", "MPLUSRounded1c-Bold.ttf", "Rounded Mplus 1c", 700, 16, 0xDBFEFF, 0x9BB2B3, 0, 0 },
    /* ayudas de botones (menu_base_01: ○:決定 ×:戻る…): blanco a gris con borde oscuro de 1 px, ~11 px */
    { "boton", "MPLUSRounded1c-Bold.ttf", "Rounded Mplus 1c", 700, 12, 0xF2FDFF, 0x909799, 0x3D3C48, 1, 0 },
    /* etiquetas diminutas de píxeles (POINT en las cabeceras): 5 px de alto, sin suavizado */
    { "mini", "MPLUSRounded1c-Bold.ttf", "Rounded Mplus 1c", 400, 8, 0xDBFEFF, 0xDBFEFF, 0, 0, 1 },
};

uint8_t *lang_image_fit(const uint8_t *cov, int cw, int ch, int max_w, int *out_w) {
    int x0 = cw, x1 = -1;
    for (int j = 0; j < ch; j++)
        for (int k = 0; k < cw; k++)
            if (cov[j * cw + k]) { if (k < x0) x0 = k; if (k > x1) x1 = k; }
    const int ink = x1 >= x0 ? x1 - x0 + 1 : 1, w = max_w > 0 && ink > max_w ? max_w : ink;
    uint8_t *o = calloc((size_t)w * ch, 1);
    if (!o || x1 < x0) { *out_w = w; return o; }
    for (int j = 0; j < ch; j++)
        for (int k = 0; k < w; k++) {   /* cada columna nueva promedia las de la tinta que cubre */
            const int a = x0 + k * ink / w, b = x0 + ((k + 1) * ink + w - 1) / w;
            int sum = 0, n = 0;
            for (int s = a; s < b && s <= x1; s++, n++) sum += cov[j * cw + s];
            o[j * w + k] = (uint8_t)(n ? sum / n : 0);
        }
    *out_w = w;
    return o;
}

const lang_image_style *lang_image_style_find(const char *name) {
    for (size_t i = 0; i < sizeof STYLES / sizeof STYLES[0]; i++)
        if (!strcmp(STYLES[i].name, name)) return &STYLES[i];
    return NULL;
}

/* Copia el campo de `s` hasta `|` o fin de línea, sin espacios en los extremos. */
static const char *field(const char *s, const char *end, char *out, size_t cap) {
    while (s < end && *s == ' ') s++;
    const char *e = s;
    while (e < end && *e != '|') e++;
    const char *t = e;
    while (t > s && (t[-1] == ' ' || t[-1] == '\r')) t--;
    size_t n = (size_t)(t - s);
    if (n >= cap) n = cap - 1;
    memcpy(out, s, n);
    out[n] = 0;
    return e < end ? e + 1 : NULL;
}

int lang_images_parse(const char *text, lang_image_item *out, int max, void (*bad)(void *ctx, int line), void *ctx) {
    int n = 0, line = 0;
    for (const char *s = text; *s && n < max;) {
        const char *eol = strchr(s, '\n'), *end = eol ? eol : s + strlen(s);
        line++;
        if (*s != '#' && end > s && !(end - s == 1 && *s == '\r')) {
            lang_image_item *it = &out[n];
            char rect[64], at[32];
            const char *p = field(s, end, it->file, sizeof it->file);
            p = p ? field(p, end, rect, sizeof rect) : NULL;
            p = p ? field(p, end, at, sizeof at) : NULL;
            p = p ? field(p, end, it->style, sizeof it->style) : NULL;
            if (p) field(p, end, it->text, sizeof it->text);
            if (p && sscanf(rect, "%d,%d,%d,%d", &it->ex, &it->ey, &it->ew, &it->eh) == 4 &&
                sscanf(at, "%d,%d", &it->x, &it->base) == 2 && it->file[0] && lang_image_style_find(it->style)) {
                it->line = line;
                n++;
            } else if (bad) bad(ctx, line);
        }
        s = eol ? eol + 1 : end;
    }
    return n;
}

void lang_image_erase(uint8_t *rgba, int w, int h, int x, int y, int ew, int eh) {
    for (int r = y < 0 ? 0 : y; r < y + eh && r < h; r++) {
        /* cada fila se rellena con el píxel de justo a la derecha: transparente si el texto estaba sobre
         * nada, o el fondo (una franja horizontal, como la de «POINT») si no */
        uint8_t fill[4] = { 0 };
        if (x + ew < w) memcpy(fill, rgba + ((size_t)r * w + x + ew) * 4, 4);
        for (int k = x < 0 ? 0 : x; k < x + ew && k < w; k++) memcpy(rgba + ((size_t)r * w + k) * 4, fill, 4);
    }
}

/* Mezcla un color con alfa `a` (0–255) sobre el píxel (alfa premultiplicado no: RGBA normal). */
static void blend(uint8_t *p, uint32_t rgb, int a) {
    if (a <= 0) return;
    const int da = p[3], oa = a + da * (255 - a) / 255;
    if (!oa) return;
    const int c[3] = { (int)(rgb >> 16 & 255), (int)(rgb >> 8 & 255), (int)(rgb & 255) };
    for (int i = 0; i < 3; i++) p[i] = (uint8_t)((c[i] * a + p[i] * da * (255 - a) / 255) / oa);
    p[3] = (uint8_t)oa;
}

static uint32_t lerp(uint32_t a, uint32_t b, int t /* 0–256 */) {
    uint32_t o = 0;
    for (int sh = 0; sh <= 16; sh += 8) {
        const int x = (int)(a >> sh & 255), y = (int)(b >> sh & 255);
        o |= (uint32_t)(x + (y - x) * t / 256) << sh;
    }
    return o;
}

void lang_image_draw(uint8_t *rgba, int w, int h, const uint8_t *cov, int cw, int ch, int x, int y, int base_row,
                     const lang_image_style *s) {
    /* el degradado va de la primera fila con tinta a la línea base */
    int top = -1;
    for (int j = 0; j < ch && top < 0; j++)
        for (int k = 0; k < cw; k++)
            if (cov[j * cw + k] > 64) { top = j; break; }
    if (top < 0) top = 0;
    const int span = base_row - top > 0 ? base_row - top : 1;
    const int r = s->edge_w;
    if (r > 0)   /* el borde: la cobertura más alta en un radio r, debajo de la letra */
        for (int j = -r; j < ch + r; j++)
            for (int k = -r; k < cw + r; k++) {
                int m = 0;
                for (int dj = -r; dj <= r; dj++)
                    for (int dk = -r; dk <= r; dk++) {
                        const int jj = j + dj, kk = k + dk;
                        if (jj >= 0 && jj < ch && kk >= 0 && kk < cw && dj * dj + dk * dk <= r * r + r && cov[jj * cw + kk] > m) m = cov[jj * cw + kk];
                    }
                const int X = x + k, Y = y + j;
                if (m && X >= 0 && X < w && Y >= 0 && Y < h) blend(rgba + ((size_t)Y * w + X) * 4, s->edge, m);
            }
    for (int j = 0; j < ch; j++) {
        const int t = j <= top ? 0 : j >= base_row ? 256 : (j - top) * 256 / span;
        const uint32_t c = lerp(s->top, s->bottom, t);
        for (int k = 0; k < cw; k++) {
            const int X = x + k, Y = y + j;
            if (cov[j * cw + k] && X >= 0 && X < w && Y >= 0 && Y < h) blend(rgba + ((size_t)Y * w + X) * 4, c, cov[j * cw + k]);
        }
    }
}
