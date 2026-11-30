#include "png.h"

#include <stdlib.h>
#include <string.h>

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static void put32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }

/* ---- inflate ---------------------------------------------------------------------------------- */

typedef struct { const uint8_t *in; size_t n, pos; uint32_t bit, nbit; int bad; } bits;

static uint32_t getbits(bits *s, int k) {
    while (s->nbit < (uint32_t)k) {
        if (s->pos >= s->n) { s->bad = 1; return 0; }
        s->bit |= (uint32_t)s->in[s->pos++] << s->nbit;
        s->nbit += 8;
    }
    const uint32_t v = s->bit & ((1u << k) - 1);
    s->bit >>= k;
    s->nbit -= (uint32_t)k;
    return v;
}

typedef struct { uint16_t count[16], sym[288]; } huff;

static void build(huff *h, const uint8_t *len, int n) {
    uint16_t offs[16];
    memset(h->count, 0, sizeof h->count);
    for (int i = 0; i < n; i++) h->count[len[i]]++;
    h->count[0] = 0;
    offs[1] = 0;
    for (int i = 1; i < 15; i++) offs[i + 1] = (uint16_t)(offs[i] + h->count[i]);
    for (int i = 0; i < n; i++) if (len[i]) h->sym[offs[len[i]]++] = (uint16_t)i;
}

/* Un símbolo: los códigos canónicos se leen bit a bit, del más corto al más largo. */
static int decode(bits *s, const huff *h) {
    int code = 0, first = 0, index = 0;
    for (int len = 1; len < 16; len++) {
        code |= (int)getbits(s, 1);
        const int count = h->count[len];
        if (code - first < count) return h->sym[index + code - first];
        index += count;
        first = (first + count) << 1;
        code <<= 1;
        if (s->bad) return -1;
    }
    return -1;
}

static const uint16_t LBASE[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
static const uint8_t LEXTRA[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
static const uint16_t DBASE[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
static const uint8_t DEXTRA[30] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 };

long zlib_inflate(const uint8_t *in, size_t n, uint8_t *out, size_t cap) {
    if (n < 2 || (in[0] & 0x0F) != 8 || ((in[0] << 8) | in[1]) % 31) return -1;
    bits s = { in, n, 2, 0, 0, 0 };
    size_t o = 0;
    int last;
    do {
        last = (int)getbits(&s, 1);
        const int type = (int)getbits(&s, 2);
        if (type == 0) {   /* sin comprimir */
            s.bit = s.nbit = 0;
            if (s.pos + 4 > n) return -1;
            const size_t len = in[s.pos] | in[s.pos + 1] << 8;
            s.pos += 4;
            if (s.pos + len > n || o + len > cap) return -1;
            memcpy(out + o, in + s.pos, len);
            s.pos += len;
            o += len;
            continue;
        }
        huff lit, dist;
        uint8_t lens[320];
        if (type == 1) {
            for (int i = 0; i < 288; i++) lens[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
            for (int i = 0; i < 30; i++) lens[288 + i] = 5;
            build(&lit, lens, 288);
            build(&dist, lens + 288, 30);
        } else if (type == 2) {
            const int hlit = (int)getbits(&s, 5) + 257, hdist = (int)getbits(&s, 5) + 1, hclen = (int)getbits(&s, 4) + 4;
            static const uint8_t ORDER[19] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };
            uint8_t cl[19] = { 0 };
            for (int i = 0; i < hclen; i++) cl[ORDER[i]] = (uint8_t)getbits(&s, 3);
            huff ch;
            build(&ch, cl, 19);
            for (int i = 0; i < hlit + hdist;) {
                const int sym = decode(&s, &ch);
                if (sym < 0) return -1;
                if (sym < 16) { lens[i++] = (uint8_t)sym; continue; }
                int rep, val = 0;
                if (sym == 16) { if (!i) return -1; val = lens[i - 1]; rep = 3 + (int)getbits(&s, 2); }
                else if (sym == 17) rep = 3 + (int)getbits(&s, 3);
                else rep = 11 + (int)getbits(&s, 7);
                if (i + rep > hlit + hdist) return -1;
                while (rep--) lens[i++] = (uint8_t)val;
            }
            build(&lit, lens, hlit);
            build(&dist, lens + hlit, hdist);
        } else return -1;
        for (;;) {
            int sym = decode(&s, &lit);
            if (sym < 0 || s.bad) return -1;
            if (sym < 256) { if (o >= cap) return -1; out[o++] = (uint8_t)sym; continue; }
            if (sym == 256) break;
            sym -= 257;
            if (sym >= 29) return -1;
            const size_t len = LBASE[sym] + getbits(&s, LEXTRA[sym]);
            const int d = decode(&s, &dist);
            if (d < 0 || d >= 30) return -1;
            const size_t back = DBASE[d] + getbits(&s, DEXTRA[d]);
            if (back > o || o + len > cap) return -1;
            for (size_t i = 0; i < len; i++, o++) out[o] = out[o - back];
        }
    } while (!last && !s.bad);
    return s.bad ? -1 : (long)o;
}

/* ---- PNG ---------------------------------------------------------------------------------------- */

static uint32_t crc32(const uint8_t *p, size_t n, uint32_t c) {
    c = ~c;
    for (size_t i = 0; i < n; i++) {
        c ^= p[i];
        for (int k = 0; k < 8; k++) c = c >> 1 ^ (0xEDB88320u & (0u - (c & 1)));
    }
    return ~c;
}

int png_read(const uint8_t *png, size_t n, png_indexed *out) {
    memset(out, 0, sizeof *out);
    memset(out->alpha, 255, sizeof out->alpha);
    if (n < 8 || memcmp(png, "\x89PNG\r\n\x1a\n", 8)) return 0;
    uint8_t *z = malloc(n);
    size_t zn = 0;
    int type = -1, interlace = 1;
    for (size_t i = 8; z && i + 12 <= n;) {
        const uint32_t len = be32(png + i);
        const uint8_t *t = png + i + 4, *d = png + i + 8;
        if (i + 12 + len > n) break;
        if (!memcmp(t, "IHDR", 4) && len >= 13) {
            out->w = (int)be32(d); out->h = (int)be32(d + 4); out->bits = d[8]; type = d[9]; interlace = d[12];
        } else if (!memcmp(t, "PLTE", 4)) {
            for (uint32_t k = 0; k * 3 + 2 < len && k < 256; k++) out->gray[k] = (uint8_t)((d[k * 3] + d[k * 3 + 1] + d[k * 3 + 2]) / 3);
        } else if (!memcmp(t, "tRNS", 4)) {
            memcpy(out->alpha, d, len < 256 ? len : 256);
        } else if (!memcmp(t, "IDAT", 4)) {
            memcpy(z + zn, d, len); zn += len;
        } else if (!memcmp(t, "IEND", 4)) break;
        i += 12 + len;
    }
    const int bits = out->bits;
    if (!z || type != 3 || interlace || (bits != 1 && bits != 2 && bits != 4 && bits != 8) || out->w <= 0 || out->h <= 0) { free(z); return 0; }
    const size_t stride = ((size_t)out->w * bits + 7) / 8, raw_n = (stride + 1) * out->h;
    uint8_t *raw = malloc(raw_n);
    out->px = malloc((size_t)out->w * out->h);
    const long got = raw && out->px ? zlib_inflate(z, zn, raw, raw_n) : -1;
    free(z);
    if (got != (long)raw_n) { free(raw); png_free(out); return 0; }
    /* filtros por fila (con 1 byte por píxel o menos, el «píxel anterior» es el byte anterior) */
    for (int y = 0; y < out->h; y++) {
        uint8_t *row = raw + y * (stride + 1) + 1, *up = y ? row - (stride + 1) : NULL;
        const int f = row[-1];
        for (size_t x = 0; x < stride; x++) {
            const int a = x ? row[x - 1] : 0, b = up ? up[x] : 0, c = x && up ? up[x - 1] : 0;
            int p = a + b - c, pa = abs(p - a), pb = abs(p - b), pc = abs(p - c);
            const int pred = f == 1 ? a : f == 2 ? b : f == 3 ? (a + b) / 2 : f == 4 ? (pa <= pb && pa <= pc ? a : pb <= pc ? b : c) : 0;
            row[x] = (uint8_t)(row[x] + pred);
        }
        for (int x = 0; x < out->w; x++) {
            const size_t bit = (size_t)x * bits;
            out->px[(size_t)y * out->w + x] = (uint8_t)(row[bit / 8] >> (8 - bits - bit % 8) & ((1 << bits) - 1));
        }
    }
    free(raw);
    return 1;
}

void png_free(png_indexed *p) { free(p->px); p->px = NULL; }

/* Añade un fragmento con su CRC. */
static uint8_t *chunk(uint8_t *o, const char *type, const uint8_t *d, uint32_t len) {
    put32(o, len);
    memcpy(o + 4, type, 4);
    if (len) memcpy(o + 8, d, len);
    put32(o + 8 + len, crc32(o + 4, 4 + len, 0));
    return o + 12 + len;
}

size_t png_rewrite(const uint8_t *orig, size_t n, const png_indexed *p, uint8_t **out) {
    const int bits = p->bits;
    const size_t stride = ((size_t)p->w * bits + 7) / 8, raw_n = (stride + 1) * p->h;
    const size_t blocks = (raw_n + 65534) / 65535, z_n = 2 + raw_n + blocks * 5 + 4;
    uint8_t *raw = calloc(1, raw_n), *z = malloc(z_n), *o = malloc(n + z_n + 64);
    *out = o;
    if (!raw || !z || !o) { free(raw); free(z); free(o); *out = NULL; return 0; }
    for (int y = 0; y < p->h; y++)   /* filtro 0 en todas las filas */
        for (int x = 0; x < p->w; x++) {
            const size_t bit = (size_t)x * bits;
            raw[y * (stride + 1) + 1 + bit / 8] |= (uint8_t)(p->px[(size_t)y * p->w + x] << (8 - bits - bit % 8));
        }
    /* zlib con bloques sin comprimir */
    uint8_t *q = z;
    *q++ = 0x78; *q++ = 0x01;
    uint32_t s1 = 1, s2 = 0;
    for (size_t i = 0; i < raw_n; i++) { s1 = (s1 + raw[i]) % 65521; s2 = (s2 + s1) % 65521; }
    for (size_t i = 0; i < raw_n; i += 65535) {
        const size_t len = raw_n - i < 65535 ? raw_n - i : 65535;
        *q++ = i + len == raw_n;
        *q++ = (uint8_t)len; *q++ = (uint8_t)(len >> 8); *q++ = (uint8_t)~len; *q++ = (uint8_t)(~len >> 8);
        memcpy(q, raw + i, len);
        q += len;
    }
    put32(q, s2 << 16 | s1);
    q += 4;
    /* los fragmentos del original salvo IDAT e IEND, después el IDAT nuevo y IEND */
    memcpy(o, orig, 8);
    uint8_t *w = o + 8;
    for (size_t i = 8; i + 12 <= n;) {
        const uint32_t len = be32(orig + i);
        if (i + 12 + len > n || !memcmp(orig + i + 4, "IEND", 4)) break;
        if (memcmp(orig + i + 4, "IDAT", 4)) { memcpy(w, orig + i, 12 + len); w += 12 + len; }
        i += 12 + len;
    }
    w = chunk(w, "IDAT", z, (uint32_t)(q - z));
    w = chunk(w, "IEND", NULL, 0);
    free(raw);
    free(z);
    return (size_t)(w - o);
}
