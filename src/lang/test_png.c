/* Prueba de src/lang/png.c y src/lang/cpk.c.
 *
 *   test_png                            PNG pequeño con los cinco filtros (ctest)
 *   test_png <in.png> <out.raw>         lee un PNG real y lo vuelca como scripts/fontraw.py, para comparar
 *   test_png --cpk <archivo.cpk> <nombre> <out>   saca un archivo de un CPK
 *   test_png --overlay <original> <copia>         compara el original leído con su .divaex y una copia
 */
#include "cpk.h"
#include "image.h"
#include "png.h"
#include "../host/overlay.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FALLA línea %d: %s\n", __LINE__, #c); fails++; } } while (0)

/* 9 × 5, 4 bits, filtro y % 5 en cada fila, zlib nivel 9 (hecho con Python); píxel (x, y) = (3x + 5y) % 16 */
static const unsigned char TINY[] = { 137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82,0,0,0,9,0,0,0,5,4,3,0,0,0,101,125,219,88,0,0,0,48,80,76,84,69,0,0,0,17,17,17,34,34,34,51,51,51,68,68,68,85,85,85,102,102,102,119,119,119,136,136,136,153,153,153,170,170,170,187,187,187,204,204,204,221,221,221,238,238,238,255,255,255,123,16,24,10,0,0,0,16,116,82,78,83,0,16,32,48,64,80,96,112,128,144,160,176,192,208,224,240,84,224,168,200,0,0,0,38,73,68,65,84,120,218,99,96,206,60,175,218,192,24,145,22,150,22,198,20,234,26,26,26,192,60,231,94,156,95,24,75,104,154,107,90,0,0,140,222,9,129,229,7,113,150,0,0,0,0,73,69,78,68,174,66,96,130 };

static uint8_t *slurp(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    *n = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *b = malloc(*n);
    if (b && fread(b, 1, *n, f) != *n) { free(b); b = NULL; }
    fclose(f);
    return b;
}

/* Lee todo `path` a través de su parche, en trozos de largo impar, y lo compara con `copy`. */
static int overlay_vs_copy(const char *path, const char *copy) {
    overlay *o = overlay_open(path);
    FILE *c = fopen(copy, "rb");
    if (!o || !c) { printf("no se pudo abrir\n"); return 1; }
    static uint8_t a[1 << 20], b[1 << 20];
    uint64_t pos = 0;
    size_t n = 4093;
    for (;;) {
        const size_t ga = overlay_read(o, pos, a, n), gb = fread(b, 1, n, c);
        if (ga != gb || memcmp(a, b, ga)) { printf("distinto cerca de 0x%llX\n", (unsigned long long)pos); return 1; }
        if (!ga) break;
        pos += ga;
        n = n * 7 % (sizeof a - 1) + 1;
    }
    printf("iguales: %llu bytes\n", (unsigned long long)pos);
    return pos != overlay_size(o);
}

/* Un original de 100 bytes con dos tramos: uno dentro (10..14) y otro que lo alarga hasta 130. */
static void test_overlay(void) {
    const char *orig = "test_overlay.bin", *ov = "test_overlay.bin" OVERLAY_EXT;
    uint8_t want[130];
    FILE *f = fopen(orig, "wb");
    for (int i = 0; i < 100; i++) { want[i] = (uint8_t)(i * 3); fputc(want[i], f); }
    fclose(f);
    f = fopen(ov, "wb");
    const uint64_t head[2] = { 100, 130 }, ranges[4] = { 10, 5, 100, 30 };
    const uint32_t nr = 2;
    fwrite("DIVAEXOV", 1, 8, f); fwrite(head, 8, 2, f); fwrite(&nr, 4, 1, f); fwrite(ranges, 8, 4, f);
    for (int i = 0; i < 35; i++) { const uint8_t v = (uint8_t)(200 + i); want[i < 5 ? 10 + i : 95 + i] = v; fputc(v, f); }
    fclose(f);
    overlay *o = overlay_open(orig);
    CHECK(o && overlay_size(o) == 130);
    int good = 1;
    for (int pos = 0; o && pos <= 130; pos++)
        for (int n = 1; n <= 40; n++) {
            uint8_t got[40];
            const int exp = pos + n > 130 ? 130 - pos : n;
            good &= (int)overlay_read(o, (uint64_t)pos, got, (size_t)n) == exp && !memcmp(got, want + pos, (size_t)exp);
        }
    CHECK(good);
    if (o) overlay_close(o);
    /* hecho para otro original: se ignora */
    f = fopen(orig, "ab"); fputc(0, f); fclose(f);
    o = overlay_open(orig);
    CHECK(!o);
    /* sin parche (un archivo propio de un idioma): el archivo tal cual */
    o = overlay_open_at(orig, NULL);
    uint8_t got[101];
    CHECK(o && overlay_size(o) == 101 && overlay_read(o, 95, got, 10) == 6 && got[0] == want[95]);
    if (o) overlay_close(o);
    remove(orig);
    remove(ov);
}

static int has_b(const void *ctx, const char *file) { (void)ctx; return !strcmp(file, "b_07.png") || !strcmp(file, "b_42.png"); }

int main(int argc, char **argv) {
    if (argc == 4 && !strcmp(argv[1], "--overlay")) return overlay_vs_copy(argv[2], argv[3]);
    if (argc == 5 && !strcmp(argv[1], "--cpk")) {
        FILE *f = fopen(argv[2], "rb");
        cpk c;
        cpk_entry e;
        if (!f || !cpk_open(f, &c) || !cpk_find(&c, argv[3], &e)) { printf("no está\n"); return 1; }
        uint8_t *b = cpk_read(f, &e);
        FILE *o = fopen(argv[4], "wb");
        fwrite(b, 1, e.size, o);
        fclose(o);
        printf("%s: %u bytes en 0x%llX\n", argv[3], e.size, (unsigned long long)e.offset);
        return 0;
    }
    if (argc == 3) {
        size_t n;
        uint8_t *b = slurp(argv[1], &n);
        png_indexed p;
        if (!b || !png_read(b, n, &p)) { printf("no se pudo leer\n"); return 1; }
        FILE *o = fopen(argv[2], "wb");
        const uint8_t hdr[4] = { (uint8_t)p.w, (uint8_t)(p.w >> 8), (uint8_t)p.h, (uint8_t)(p.h >> 8) };
        fwrite(hdr, 1, 4, o);
        fwrite(p.alpha, 1, 16, o);
        fwrite(p.gray, 1, 16, o);
        fwrite(p.px, 1, (size_t)p.w * p.h, o);
        fclose(o);
        return 0;
    }

    png_indexed p;
    CHECK(png_read(TINY, sizeof TINY, &p));
    CHECK(p.w == 9 && p.h == 5 && p.bits == 4 && p.alpha[3] == 48 && p.gray[15] == 255);
    int good = 1;
    for (int y = 0; y < 5; y++)
        for (int x = 0; x < 9; x++) good &= p.px[y * 9 + x] == (3 * x + 5 * y) % 16;
    CHECK(good);

    /* reescrito, se vuelve a leer igual */
    p.px[0] = 7;
    uint8_t *out;
    const size_t n = png_rewrite(TINY, sizeof TINY, &p, &out);
    png_indexed q;
    CHECK(n > 0 && png_read(out, n, &q));
    CHECK(q.w == 9 && q.h == 5 && q.bits == 4 && !memcmp(q.px, p.px, 45) && q.alpha[3] == 48);
    CHECK(png_read(TINY, sizeof TINY - 30, &q) == 0);   /* cortado */

    /* como RGBA: el píxel (1, 0) es el índice 3 → gris 51, alfa 48; y RGBA ida y vuelta */
    int w, h;
    uint8_t *rgba = png_read_rgba(TINY, sizeof TINY, &w, &h);
    CHECK(rgba && w == 9 && h == 5 && rgba[4] == 51 && rgba[7] == 48);
    uint8_t *png2;
    const size_t n2 = png_write_rgba(rgba, w, h, &png2);
    int w2, h2;
    uint8_t *back = n2 ? png_read_rgba(png2, n2, &w2, &h2) : NULL;
    CHECK(back && w2 == 9 && h2 == 5 && !memcmp(back, rgba, 9 * 5 * 4));

    /* con más de 256 colores: sigue con paleta, lo muy usado queda exacto y lo demás casi igual */
    static uint8_t big[64 * 64 * 4];
    for (int i = 0; i < 64 * 64; i++) {
        uint8_t *c = big + i * 4;
        if (i < 2048) { c[0] = 255; c[1] = 0; c[2] = 128; c[3] = 255; }
        else { c[0] = (uint8_t)(i % 64); c[1] = (uint8_t)(i / 64); c[2] = 40; c[3] = i % 2 ? 255 : 200; }
    }
    const size_t n3 = png_write_rgba(big, 64, 64, &png2);
    CHECK(n3 > 0 && png2[24] == 8 && png2[25] == 3);   /* IHDR: 8 bits, tipo 3 */
    CHECK(n3 < 256 * 4 + 64 * 32 * 9 / 8 + 200);   /* la mitad de un solo color casi no ocupa */
    back = n3 ? png_read_rgba(png2, n3, &w2, &h2) : NULL;
    CHECK(back && w2 == 64 && h2 == 64 && !memcmp(back, big, 2048 * 4));
    int worst = 0;
    for (int i = 0; back && i < 64 * 64 * 4; i++) { const int d = abs(back[i] - big[i]); if (d > worst) worst = d; }
    CHECK(worst <= 8);

    /* el pizarrón del tutorial: sin cambios queda idéntico; un color nuevo toma el más parecido de su lámina */
    enum { IGB = 2378992, PAGE = 512 * 256 };
    uint8_t *igb = calloc(IGB, 1), *copy = malloc(IGB);
    for (int k = 0; k < 256; k++) memset(igb + 0x59DC + 1024 + k * 4, k, 4);   /* la paleta de la segunda lámina */
    igb[0x9A5C + PAGE] = 77;   /* su esquina de abajo a la izquierda */
    memcpy(copy, igb, IGB);
    CHECK(!lang_board_read(igb, IGB - 1, &w2, &h2));
    uint8_t *board = lang_board_read(igb, IGB, &w2, &h2);
    CHECK(board && w2 == 512 && h2 == 17 * 256 && board[511 * 512 * 4] == 77 && board[511 * 512 * 4 + 4] == 0);
    lang_board_write(igb, board);
    CHECK(!memcmp(igb, copy, IGB));
    memcpy(board + PAGE * 4, (const uint8_t[]){ 201, 200, 200, 200 }, 4);   /* arriba a la izquierda */
    lang_board_write(igb, board);
    CHECK(igb[0x9A5C + PAGE + 255 * 512] == 200 && igb[0x9A5C + PAGE] == 77);

    /* el comodín: una copia de sus líneas, juntas, por cada número que haya, y las propias de ese archivo */
    static lang_image_item it[10];
    CHECK(lang_images_parse("b_42.png | 1,2,3,4 | 5,6 | boton | cuatro\na.png | 1,2,3,4 | 5,6 | boton | uno\nb_*.png | 1,2,3,4 | 5,6 | boton | dos\nb_*.png | 1,2,3,4 | 5,6 | boton | tres\n", it, 10, NULL, NULL) == 4);
    CHECK(lang_images_expand(it, 4, 10, has_b, NULL) == 6);
    CHECK(!strcmp(it[0].file, "a.png") && !strcmp(it[1].file, "b_07.png") && !strcmp(it[2].file, "b_07.png") && !strcmp(it[4].file, "b_42.png"));
    CHECK(!strcmp(it[3].text, "dos") && !strcmp(it[4].text, "tres"));
    CHECK(!strcmp(it[5].file, "b_42.png") && !strcmp(it[5].text, "cuatro"));   /* la propia, con las demás de su archivo */

    /* el índice de una hoja: crece la pieza que contiene el texto, las demás líneas quedan igual */
    const char *log = "menu/menu_help_01.png\r\n512 * 128\r\n2\r\nhp01_a.png 0 0 40 11\r\nhp01_b.png 94 0 38 11\r\n";
    const int texts[2][3] = { { 2, 9, 71 }, { 96, 9, 120 } };   /* el segundo cabe: no cambia */
    size_t ln;
    char *widened = lang_layout_widen(log, strlen(log), texts, 2, &ln);
    const char *want = "menu/menu_help_01.png\r\n512 * 128\r\n2\r\nhp01_a.png 0 0 71 11\r\nhp01_b.png 94 0 38 11\r\n";
    CHECK(widened && ln == strlen(want) && !memcmp(widened, want, ln));
    test_overlay();
    printf(fails ? "test_png: %d fallos\n" : "test_png: bien\n", fails);
    return fails != 0;
}
