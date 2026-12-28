/* Prueba de src/dlc: CPK mínimos hechos aquí (cabecera + TOC + 00_attest + 01_name), con la
 * TOC al principio y al final del archivo. En Windows, también la biblioteca del launcher
 * (src/launcher/dlc_lib.c). Con una carpeta como argumento, además lee cada
 * .EDAT que haya debajo (datos locales, fuera de git) y cuenta cuántos son válidos.
 *
 *   test_dlc [carpeta]   -> código 0 si todo pasa */
#ifdef _WIN32
#define UNICODE
#include <windows.h>
static int g_no_links;   /* 1: como un disco exFAT o FAT32 */
static BOOL link_file(const wchar_t *to, const wchar_t *from, SECURITY_ATTRIBUTES *sa) {
    if (!g_no_links) return CreateHardLinkW(to, from, sa);
    SetLastError(ERROR_INVALID_FUNCTION);
    return FALSE;
}
#define CreateHardLinkW link_file
#include "../launcher/dlc_lib.c"
#endif
#include "dlc.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(c, ...) do { if (!(c)) { printf("FALLA %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); failures++; } } while (0)

static void put32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }
static void put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
static void put64(uint8_t *p, uint64_t v) { put32(p, (uint32_t)(v >> 32)); put32(p + 4, (uint32_t)v); }

/* Tabla @UTF con columnas por fila: cols[i] = {nombre, tipo}; vals[r*ncols+i] = número o índice de cadena. */
typedef struct { const char *name; int type; } col;
static size_t utf_table(uint8_t *t, const col *cols, int ncols, const uint64_t *vals, int nrows, const char **strs) {
    static const int SZ[16] = { 1, 1, 2, 2, 4, 4, 8, 8, 4, 8, 4, 8, 16 };
    char strings[512] = "<NULL>";
    size_t slen = 7;
    int row_w = 0;
    for (int c = 0; c < ncols; c++) row_w += SZ[cols[c].type];
    const size_t rows_off = 0x18 + (size_t)ncols * 5, str_off = rows_off + (size_t)row_w * (size_t)nrows;
    memcpy(t, "@UTF", 4);
    put16(t + 10, (uint16_t)rows_off);
    put32(t + 16, 0);
    put16(t + 24, (uint16_t)ncols);
    put16(t + 26, (uint16_t)row_w);
    put32(t + 28, (uint32_t)nrows);
    for (int c = 0; c < ncols; c++) {
        uint8_t *e = t + 0x20 + c * 5;
        e[0] = (uint8_t)(0x50 | cols[c].type);
        put32(e + 1, (uint32_t)slen);
        strcpy(strings + slen, cols[c].name);
        slen += strlen(cols[c].name) + 1;
    }
    for (int r = 0; r < nrows; r++) {
        uint8_t *f = t + 8 + rows_off + (size_t)r * row_w;
        for (int c = 0; c < ncols; c++) {
            const uint64_t v = vals[r * ncols + c];
            if (cols[c].type == 0xA) { put32(f, (uint32_t)slen); strcpy(strings + slen, strs[v]); slen += strlen(strs[v]) + 1; }
            else if (cols[c].type == 6) put64(f, v);
            else put32(f, (uint32_t)v);
            f += SZ[cols[c].type];
        }
    }
    memcpy(t + 8 + str_off, strings, slen);
    put32(t + 12, (uint32_t)str_off);
    put32(t + 20, (uint32_t)(str_off + slen));
    put32(t + 4, (uint32_t)(str_off + slen));
    return 8 + str_off + slen;
}

/* CPK con los dos textos en 0x1000 y 0x1800, y la TOC en `toc` (0x800, o al final). */
#define CPK_SIZE 0x4000
static uint8_t g_cpk[CPK_SIZE];
static size_t g_cpk_len;
static void make_cpk(uint64_t toc, const char *attest, const char *name) {
    memset(g_cpk, 0, sizeof g_cpk);
    memcpy(g_cpk, "CPK ", 4);
    const uint64_t content = 0x1000;
    memcpy(g_cpk + toc, "TOC ", 4);
    const char *names[] = { "00_attest.txt", "01_name.txt" };
    const col tc[] = { { "FileName", 0xA }, { "FileOffset", 6 }, { "FileSize", 4 } };
    /* Desplazamientos relativos al menor de TocOffset y ContentOffset, como en los .EDAT reales. */
    const uint64_t base = toc < content ? toc : content;
    const uint64_t tv[] = { 0, 0x1000 - base, strlen(attest), 1, 0x1800 - base, strlen(name) };
    const size_t toc_size = 0x10 + utf_table(g_cpk + toc + 0x10, tc, 3, tv, 2, names);
    const col hc[] = { { "TocOffset", 6 }, { "TocSize", 6 }, { "ContentOffset", 6 } };
    const uint64_t hv[] = { toc, toc_size, content };
    utf_table(g_cpk + 0x10, hc, 3, hv, 1, NULL);
    memcpy(g_cpk + 0x1000, attest, strlen(attest));
    memcpy(g_cpk + 0x1800, name, strlen(name));
    g_cpk_len = toc > 0x1800 ? toc + toc_size : 0x1800 + strlen(name);
}

#define TMP "test_dlc.EDAT"
static int read_cpk(dlc_info *d) {
    FILE *f = fopen(TMP, "wb");
    fwrite(g_cpk, 1, g_cpk_len, f);
    fclose(f);
    f = fopen(TMP, "rb");
    const int r = dlc_read(f, d);
    fclose(f);
    remove(TMP);
    return r;
}

static void synthetic(void) {
    dlc_info d;
    make_cpk(0x800, "C\r\n019", "Miku Cyber Nation  \r\n");
    CHECK(read_cpk(&d) == 0, "un CPK válido no se lee");
    CHECK(d.category == 'C' && d.number == 19, "leído %c/%03d en vez de C/019", d.category, d.number);
    CHECK(!strcmp(d.name, "Miku Cyber Nation"), "nombre «%s»", d.name);
    CHECK(d.number_at == 0x1003, "dígitos en 0x%llX", (unsigned long long)d.number_at);

    char digits[3];
    CHECK(dlc_digits('C', 40, digits) == 0, "C/040 no cabe");
    memcpy(g_cpk + d.number_at, digits, 3);
    CHECK(read_cpk(&d) == 0 && d.number == 40, "tras renumerar se lee %d", d.number);
    CHECK(dlc_digits('C', 51, digits) == -1, "C solo tiene 51 números (000–050)");
    CHECK(dlc_capacity('B') == 25 && dlc_capacity('E') == 26 && dlc_capacity('M') == 0, "cupos");

    /* La TOC al final del archivo (así viene un .EDAT de 13 MB del paquete de la comunidad). */
    make_cpk(0x3000, "D\r\n011", "Edit song");
    CHECK(read_cpk(&d) == 0 && d.category == 'D' && d.number == 11, "TOC al final no se lee");

    make_cpk(0x800, "X\r\n001", "x");
    CHECK(read_cpk(&d) == -1, "categoría X aceptada");
    make_cpk(0x800, "B\r\n0a1", "x");
    CHECK(read_cpk(&d) == -1, "número no decimal aceptado");
    make_cpk(0x800, "B\r\n001", "x");
    g_cpk_len = 0x900;
    CHECK(read_cpk(&d) == -1, "archivo cortado aceptado");
    make_cpk(0x800, "B\r\n001", "x");
    memcpy(g_cpk, "NPD\0", 4);
    CHECK(read_cpk(&d) == -1, "un EDAT cifrado (NPD) no es un CPK");
}

#ifdef _WIN32
/* El panel del launcher no puede sacar un DLC de donde el juego lo lee, tampoco en un disco sin enlaces duros. */
static void library(void) {
    wchar_t root[MAX_PATH], act[MAX_PATH], dir[MAX_PATH], msg[320] = L"";
    GetFullPathNameW(L"test_dlc_lib", MAX_PATH, root, NULL);
    del_tree(root, 0);
    dlc_lib_init(root);
    active_path('C', 19, act);
    wcscpy(dir, act);
    *wcsrchr(dir, L'\\') = 0;
    SHCreateDirectoryExW(NULL, dir, NULL);
    make_cpk(0x800, "C\r\n019", "Miku Cyber Nation");
    FILE *f = _wfopen(act, L"wb");
    fwrite(g_cpk, 1, g_cpk_len, f);
    fclose(f);

    g_no_links = 1;
    CHECK(dlc_lib_scan() == 0 && file_exists_w(act), "sin enlaces, abrir el panel se lleva el DLC");
    g_no_links = 0;
    CHECK(dlc_lib_scan() == 1 && g_it[0].enabled && file_exists_w(act), "no se adopta");
    CHECK(dlc_lib_scan() == 1, "se adopta dos veces");
    CHECK(dlc_lib_enable(0, 0, msg, 320) == 0 && !file_exists_w(act), "no se desactiva");
    g_no_links = 1;
    CHECK(dlc_lib_enable(0, 1, msg, 320) == -1 && wcsstr(msg, L"NTFS"), "sin enlaces no dice qué hace falta");
    g_no_links = 0;
    CHECK(dlc_lib_enable(0, 1, msg, 320) == 0 && file_exists_w(act), "no se activa");
    del_tree(root, 0);
}

static int g_valid, g_total;
static void scan(const char *dir) {
    char pat[1024];
    snprintf(pat, sizeof pat, "%s\\*", dir);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (fd.cFileName[0] == '.') continue;
        char p[1024];
        snprintf(p, sizeof p, "%s\\%s", dir, fd.cFileName);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { scan(p); continue; }
        const size_t l = strlen(fd.cFileName);
        if (l < 5 || _stricmp(fd.cFileName + l - 5, ".EDAT")) continue;
        FILE *f = fopen(p, "rb");
        if (!f) continue;
        dlc_info d;
        g_total++;
        if (dlc_read(f, &d) == 0) g_valid++;
        else printf("  no válido: %s\n", p);
        fclose(f);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
}
#endif

int main(int argc, char **argv) {
    synthetic();
#ifdef _WIN32
    library();
    if (argc > 1) { scan(argv[1]); printf("%d de %d .EDAT válidos en %s\n", g_valid, g_total, argv[1]); }
#endif
    printf(failures ? "dlc: %d fallo(s)\n" : "dlc: todo bien\n", failures);
    return failures ? 1 : 0;
}
