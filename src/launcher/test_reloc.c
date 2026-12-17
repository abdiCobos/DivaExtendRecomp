/* prx_relocate y cpk_open con archivos rotos o maliciosos (pueden venir de una ISO de fans): deben
 * rechazarlos, no leer ni escribir fuera. Y un ELF mínimo bien formado se reubica bien.
 *   test_reloc <carpeta temporal> */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "prxreloc.h"
#include "../lang/cpk.h"

static void w16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void w32(uint8_t *p, uint32_t v) { w16(p, v); w16(p + 2, v >> 16); }
static void b16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
static void b32(uint8_t *p, uint32_t v) { b16(p, v >> 16); b16(p + 2, v); }

/* Un PRX de un segmento (16 bytes en va 0) con una reubicación R_MIPS_32 en `rel_at`. */
static void make_elf(uint8_t *e, uint32_t rel_at) {
    memset(e, 0, 0x200);
    memcpy(e, "\x7f" "ELF\x01\x01\x01", 7);
    w16(e + 16, 0xFFA0); w32(e + 28, 52); w32(e + 32, 0x120);
    w16(e + 42, 32); w16(e + 44, 1); w16(e + 46, 40); w16(e + 48, 2);
    uint8_t *ph = e + 52;
    w32(ph, 1); w32(ph + 4, 0x100); w32(ph + 8, 0); w32(ph + 12, 0x100); w32(ph + 16, 16); w32(ph + 20, 16);
    w32(e + 0x104, 0x100);                              /* la palabra que se reubica */
    uint8_t *sh = e + 0x120 + 40;
    w32(sh + 4, 0x700000A0u); w32(sh + 16, 0x1A0); w32(sh + 20, 8);
    w32(e + 0x1A0, rel_at); w32(e + 0x1A4, 2);         /* tipo 2, segmentos 0 y 0 */
}

static uint8_t *reloc(const uint8_t *e) {
    uint32_t n;
    return prx_relocate(e, 0x200, &n, NULL, NULL);
}

static void test_reloc(void) {
    uint8_t e[0x200];
    make_elf(e, 4);
    uint8_t *o = reloc(e);
    assert(o && *(uint32_t *)(o + 0x104) == PRX_BASE_ADDR + 0x100);
    free(o);

    make_elf(e, 0x7FFFFFF0u);                      /* reubicación muy lejos de la imagen */
    assert(!reloc(e));
    make_elf(e, 0); w32(e + 28, 0xFFFFFF00u);      /* cabeceras de programa fuera del archivo */
    assert(!reloc(e));
    make_elf(e, 0); w32(e + 52 + 8, 0xFFFFF000u);  /* segmento al final de los 32 bits */
    assert(!reloc(e));
    make_elf(e, 0); w32(e + 52 + 4, 0x1F8);        /* datos del segmento más allá del archivo */
    assert(!reloc(e));
    make_elf(e, 0); w32(e + 0x120 + 40 + 20, 0x10000); /* tabla de reubicaciones más allá */
    assert(!reloc(e));
}

/* Una tabla @UTF: `ncols` columnas de 8 bytes en la fila, nombres en `names` (separados por \0). */
static uint32_t utf_table(uint8_t *t, int ncols, const char *names, uint32_t names_len, const uint64_t *row, uint32_t nrows, uint32_t row_w) {
    const uint32_t rows_off = 0x20 + 5 * ncols, str_off = rows_off + (nrows == 1 ? row_w : 0), len = str_off + names_len;
    memset(t, 0, len);
    memcpy(t, "@UTF", 4);
    b32(t + 4, len - 8); b16(t + 10, rows_off - 8); b32(t + 12, str_off - 8);
    b16(t + 24, ncols); b16(t + 26, row_w); b32(t + 28, nrows);
    uint32_t name = 0;
    for (int i = 0; i < ncols; i++) {
        t[0x20 + 5 * i] = 0x40 | 7;
        b32(t + 0x21 + 5 * i, name);
        name += (uint32_t)strlen(names + name) + 1;
        if (nrows == 1) { b32(t + rows_off + 8 * i, (uint32_t)(row[i] >> 32)); b32(t + rows_off + 8 * i + 4, (uint32_t)row[i]); }
    }
    memcpy(t + str_off, names, names_len);
    return len;
}

static int open_cpk(const char *dir, uint32_t toc_nrows, uint32_t toc_row_w) {
    char path[1024];
    snprintf(path, sizeof path, "%s/test_reloc.cpk", dir);
    uint8_t f[0x200] = "CPK ";
    const uint64_t toc = 0x100;
    utf_table(f + 0x10, 1, "TocOffset", 10, &toc, 1, 8);
    utf_table(f + 0x110, 0, "", 1, NULL, toc_nrows, toc_row_w);
    FILE *o = fopen(path, "wb");
    assert(o && fwrite(f, 1, sizeof f, o) == sizeof f);
    fclose(o);
    FILE *in = fopen(path, "rb");
    cpk c;
    const int ok = cpk_open(in, &c);
    cpk_close(&c);
    fclose(in);
    remove(path);
    return ok;
}

int main(int argc, char **argv) {
    assert(argc == 2);
    test_reloc();
    assert(open_cpk(argv[1], 0, 0));                 /* TOC vacío pero bien formado */
    assert(!open_cpk(argv[1], 0x10000000u, 0x10));   /* filas que salen de la tabla */
    puts("test_reloc: ok");
    return 0;
}
