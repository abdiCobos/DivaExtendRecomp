/* Prueba de src/lang/ttf.c con la fuente del paquete.
 *
 *   test_ttf <fonts/MPLUSRounded1c-Bold.ttf> [carpeta]
 *
 * En todas partes: que dibuje y mida como se espera. En Windows además lo compara con GDI (lo que dibuja
 * el launcher de Windows) y, con [carpeta], guarda cada texto de los dos en un .pgm para mirarlos. */
#include "ttf.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>

static uint8_t *gdi(const char *utf8, int px, int weight, int sharp, int *w, int *h, int *base) {
    wchar_t text[256];
    const int len = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, text, 256) - 1;
    HDC dc = CreateCompatibleDC(NULL);
    HFONT f = CreateFontW(-px, 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_ONLY_PRECIS, CLIP_DEFAULT_PRECIS,
                          sharp ? NONANTIALIASED_QUALITY : ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Rounded Mplus 1c");
    HGDIOBJ of = SelectObject(dc, f);
    TEXTMETRICW tm;
    SIZE sz;
    GetTextMetricsW(dc, &tm);
    GetTextExtentPoint32W(dc, text, len, &sz);
    const int W = sz.cx + 4, H = tm.tmHeight + 2;
    BITMAPINFO bi = { { sizeof(BITMAPINFOHEADER), W, -H, 1, 32, BI_RGB } };
    uint32_t *bits = NULL;
    HBITMAP bm = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void **)&bits, NULL, 0);
    uint8_t *cov = malloc((size_t)W * H);
    HGDIOBJ ob = SelectObject(dc, bm);
    memset(bits, 0, (size_t)W * H * 4);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    TextOutW(dc, 1, 1, text, len);
    GdiFlush();
    for (int i = 0; i < W * H; i++) cov[i] = (uint8_t)(bits[i] >> 8);
    SelectObject(dc, ob); DeleteObject(bm); SelectObject(dc, of); DeleteObject(f); DeleteDC(dc);
    *w = W; *h = H; *base = 1 + tm.tmAscent;
    return cov;
}
#endif

static uint8_t *slurp(const char *p, size_t *n) {
    FILE *f = fopen(p, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    *n = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *b = malloc(*n);
    if (b && fread(b, 1, *n, f) != *n) { free(b); b = NULL; }
    fclose(f);
    return b;
}

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "uso: test_ttf <fuente.ttf> [carpeta]\n"); return 2; }
    size_t n;
    uint8_t *data = slurp(argv[1], &n);
    ttf_font f;
    if (!data || !ttf_open(&f, data, n)) { fprintf(stderr, "no se pudo leer %s\n", argv[1]); return 1; }
    static const struct { const char *text; int px, weight, sharp; } T[] = {
        { "OPCIONES", 16, 700, 0 }, { "Canción · Ñandú", 12, 700, 0 }, { "Pulsa ○ para elegir", 10, 700, 0 },
        { "PERFECT ¿Qué? ¡Sí!", 14, 700, 0 }, { "Página siguiente", 8, 400, 1 }, { "Configuración", 13, 700, 0 },
    };
    int bad = 0;
#ifdef _WIN32
    if (!AddFontResourceExA(argv[1], FR_PRIVATE, 0)) { fprintf(stderr, "GDI no cargó %s\n", argv[1]); return 1; }
#endif
    for (size_t i = 0; i < sizeof T / sizeof *T; i++) {
        int w, h, base;
        uint8_t *c = ttf_text(&f, T[i].text, T[i].px, T[i].sharp, &w, &h, &base);
        long ink = 0;
        for (int k = 0; c && k < w * h; k++) ink += c[k];
        /* tinta, y nada en el borde de 1 px que deja TextOut(1, 1) arriba e izquierda */
        int edge = 0;
        for (int x = 0; c && x < w; x++) edge |= c[x];
        for (int y = 0; c && y < h; y++) edge |= c[y * w];
        const int ok = c && ink > 0 && h > T[i].px && base < h && !edge;
        printf("%-24s %2d px: %3d x %2d, base %2d, tinta %6ld %s", T[i].text, T[i].px, w, h, base, ink, ok ? "" : "MAL");
        bad += !ok;
#ifdef _WIN32
        int gw, gh, gb;
        uint8_t *g = gdi(T[i].text, T[i].px, T[i].weight, T[i].sharp, &gw, &gh, &gb);
        long gink = 0, diff = 0;
        for (int k = 0; k < gw * gh; k++) gink += g[k];
        const int cw = w < gw ? w : gw, ch = h < gh ? h : gh;
        for (int y = 0; y < ch; y++)
            for (int x = 0; x < cw; x++) diff += abs((int)c[y * w + x] - (int)g[y * gw + x]);
        printf("  | GDI %3d x %2d, base %2d, tinta %6ld (%+.0f%%), diferencia media %.1f", gw, gh, gb, gink,
               gink ? 100.0 * (ink - gink) / gink : 0.0, (double)diff / (cw * ch));
        if (abs(w - gw) > 2 + (int)strlen(T[i].text) / 4 || gh != h || gb != base) { printf(" MAL (medidas)"); bad++; }
        if (argc > 2) {   /* el nuestro encima y el de GDI debajo */
            char p[512];
            snprintf(p, sizeof p, "%s/ttf_%zu.pgm", argv[2], i);
            FILE *o = fopen(p, "wb");
            const int W = w > gw ? w : gw;
            fprintf(o, "P5\n%d %d\n255\n", W, h + gh);
            for (int y = 0; y < h + gh; y++)
                for (int x = 0; x < W; x++) {
                    const int v = y < h ? (x < w ? c[y * w + x] : 0) : (x < gw ? g[(y - h) * gw + x] : 0);
                    fputc(v, o);
                }
            fclose(o);
        }
        free(g);
#endif
        printf("\n");
        free(c);
    }
    free(data);
    printf(bad ? "test_ttf: %d MAL\n" : "test_ttf: bien\n", bad);
    return bad != 0;
}
