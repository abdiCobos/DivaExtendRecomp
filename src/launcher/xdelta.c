/* Verificar un parche xdelta (VCDIFF, RFC 3284) ya aplicado; lo usa el launcher al instalar una traducción.
 * Cada ventana del parche trae la suma adler32 de lo que debe producir. Aplicado con -n sobre una
 * ISO que no es exactamente la del autor, lo que sale de una ventana que no cuadra puede tener
 * bytes mal (con la española 3.01 y una ISO de PSN: la zona del sistema, EBOOT incluido; los datos
 * del juego cuadran todos). Esos tramos se apuntan para no instalar lo que caiga en ellos. */
#include "xdelta.h"

#include <stdio.h>

#define MAX_BAD 256
static uint64_t g_bad_from[MAX_BAD], g_bad_to[MAX_BAD];
static int g_nbad;

static int vc_varint(FILE *f, uint64_t *v) {
    *v = 0;
    for (int i = 0; i < 10; i++) {
        const int c = fgetc(f);
        if (c < 0) return -1;
        *v = *v << 7 | (uint64_t)(c & 0x7F);
        if (!(c & 0x80)) return 0;
    }
    return -1;
}

/* Devuelve cuántas ventanas no cuadran, o -1 si no pudo leer el parche o el resultado. */
int xdelta_verify(const wchar_t *patch, const wchar_t *out) {
    FILE *p = _wfopen(patch, L"rb"), *o = _wfopen(out, L"rb");
    static uint8_t buf[1 << 20];
    uint8_t h[5];
    uint64_t n, at = 0;
    int bad = -1;
    g_nbad = 0;
    if (!p || !o || fread(h, 1, 5, p) != 5 || h[0] != 0xD6 || h[1] != 0xC3 || h[2] != 0xC4) goto end;
    if (h[4] & 1) fgetc(p);                                                          /* compresor secundario */
    if ((h[4] & 2) && (vc_varint(p, &n) || _fseeki64(p, (long long)n, SEEK_CUR))) goto end;   /* tabla de códigos */
    if ((h[4] & 4) && (vc_varint(p, &n) || _fseeki64(p, (long long)n, SEEK_CUR))) goto end;   /* cabecera de la aplicación */
    bad = 0;
    for (;;) {
        const int wi = fgetc(p);
        if (wi < 0) break;
        uint64_t seg, pos, dlen, tlen, dsz, isz, asz;
        if ((wi & 3) && (vc_varint(p, &seg) || vc_varint(p, &pos))) { bad = -1; break; }
        if (vc_varint(p, &dlen)) { bad = -1; break; }
        const long long start = _ftelli64(p);
        if (vc_varint(p, &tlen) || fgetc(p) < 0 || vc_varint(p, &dsz) || vc_varint(p, &isz) || vc_varint(p, &asz)) { bad = -1; break; }
        uint8_t a[4];
        const int has = (wi & 4) != 0;   /* VCD_ADLER32, extensión de xdelta3 */
        if (has && fread(a, 1, 4, p) != 4) { bad = -1; break; }
        _fseeki64(p, start + (long long)dlen, SEEK_SET);
        if (has) {
            uint32_t s1 = 1, s2 = 0;
            uint64_t left = tlen;
            _fseeki64(o, (long long)at, SEEK_SET);
            while (left) {
                size_t k = fread(buf, 1, left < sizeof buf ? (size_t)left : sizeof buf, o);
                if (!k) break;
                left -= k;
                for (const uint8_t *q = buf; k;) {   /* adler32 en tramos de 5552 (el de zlib) */
                    size_t c = k < 5552 ? k : 5552;
                    k -= c;
                    while (c--) { s1 += *q++; s2 += s1; }
                    s1 %= 65521; s2 %= 65521;
                }
            }
            const uint32_t want = (uint32_t)a[0] << 24 | (uint32_t)a[1] << 16 | (uint32_t)a[2] << 8 | a[3];
            if (left || (s2 << 16 | s1) != want) {
                bad++;
                if (g_nbad < MAX_BAD) { g_bad_from[g_nbad] = at; g_bad_to[g_nbad] = at + tlen; g_nbad++; }
                else g_bad_to[MAX_BAD - 1] = at + tlen;   /* lista llena: la última cubre hasta aquí (todo lo de en medio, dudoso) */
            }
        }
        at += tlen;
    }
end:
    if (p) fclose(p);
    if (o) fclose(o);
    return bad;
}

int xdelta_bad(uint64_t from, uint64_t size) {
    for (int i = 0; i < g_nbad; i++) if (from < g_bad_to[i] && from + size > g_bad_from[i]) return 1;
    return 0;
}

void xdelta_forget(void) { g_nbad = 0; }
