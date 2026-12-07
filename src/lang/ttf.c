#include "ttf.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static uint32_t u16(const ttf_font *f, size_t o) { return o + 2 <= f->n ? (uint32_t)f->d[o] << 8 | f->d[o + 1] : 0; }
static int s16(const ttf_font *f, size_t o) { return (int16_t)u16(f, o); }
static uint32_t u32(const ttf_font *f, size_t o) { return u16(f, o) << 16 | u16(f, o + 2); }

int ttf_open(ttf_font *f, const uint8_t *d, size_t n) {
    memset(f, 0, sizeof *f);
    f->d = d;
    f->n = n;
    if (n < 12 || (u32(f, 0) != 0x00010000u && u32(f, 0) != 0x74727565u)) return 0;
    uint32_t head = 0, maxp = 0, hhea = 0, os2 = 0;
    for (uint32_t i = 0, nt = u16(f, 4); i < nt; i++) {
        const size_t r = 12 + 16 * i;
        const uint32_t tag = u32(f, r), off = u32(f, r + 8);
        if (tag == 0x636D6170u) f->cmap = off;        /* cmap */
        else if (tag == 0x676C7966u) f->glyf = off;   /* glyf */
        else if (tag == 0x6C6F6361u) f->loca = off;   /* loca */
        else if (tag == 0x686D7478u) f->hmtx = off;   /* hmtx */
        else if (tag == 0x68656164u) head = off;
        else if (tag == 0x6D617870u) maxp = off;
        else if (tag == 0x68686561u) hhea = off;
        else if (tag == 0x4F532F32u) os2 = off;
    }
    if (!f->cmap || !f->glyf || !f->loca || !f->hmtx || !head || !maxp || !hhea) return 0;
    f->upem = (int)u16(f, head + 18);
    f->loca_long = s16(f, head + 50) != 0;
    f->glyphs = (int)u16(f, maxp + 4);
    f->hmetrics = (int)u16(f, hhea + 34);
    /* GDI mide con usWinAscent/usWinDescent (sin OS/2, con hhea) */
    f->ascent = os2 ? (int)u16(f, os2 + 74) : s16(f, hhea + 4);
    f->descent = os2 ? (int)u16(f, os2 + 76) : -s16(f, hhea + 6);
    /* la subtabla Unicode del cmap: 3/10 (formato 12) o 3/1 (formato 4) */
    uint32_t best = 0;
    for (uint32_t i = 0, nt = u16(f, f->cmap + 2); i < nt; i++) {
        const size_t r = f->cmap + 4 + 8 * i;
        const uint32_t pid = u16(f, r), eid = u16(f, r + 2), off = f->cmap + u32(f, r + 4);
        const uint32_t fmt = u16(f, off);
        if (pid == 3 && eid == 10 && fmt == 12) { best = off; break; }
        if (((pid == 3 && eid == 1) || pid == 0) && fmt == 4 && !best) best = off;
    }
    f->cmap = best;
    return f->upem > 0 && best != 0;
}

static int glyph_index(const ttf_font *f, uint32_t cp) {
    const size_t t = f->cmap;
    if (u16(f, t) == 12) {
        for (uint32_t i = 0, ng = u32(f, t + 12); i < ng; i++) {
            const size_t g = t + 16 + 12 * i;
            const uint32_t a = u32(f, g), b = u32(f, g + 4);
            if (cp >= a && cp <= b) return (int)(u32(f, g + 8) + (cp - a));
        }
        return 0;
    }
    if (cp > 0xFFFF) return 0;
    const uint32_t segs = u16(f, t + 6) / 2;
    const size_t ends = t + 14, starts = ends + 2 * segs + 2, deltas = starts + 2 * segs, ranges = deltas + 2 * segs;
    for (uint32_t i = 0; i < segs; i++) {
        if (cp > u16(f, ends + 2 * i)) continue;
        const uint32_t start = u16(f, starts + 2 * i);
        if (cp < start) return 0;
        const uint32_t delta = u16(f, deltas + 2 * i), ro = u16(f, ranges + 2 * i);
        if (!ro) return (int)((cp + delta) & 0xFFFF);
        const uint32_t g = u16(f, ranges + 2 * i + ro + 2 * (cp - start));
        return g ? (int)((g + delta) & 0xFFFF) : 0;
    }
    return 0;
}

static int advance(const ttf_font *f, int g) {
    const int i = g < f->hmetrics ? g : f->hmetrics - 1;
    return (int)u16(f, f->hmtx + 4 * (size_t)i);
}

static uint32_t glyph_at(const ttf_font *f, int g, uint32_t *len) {
    if (g < 0 || g >= f->glyphs) { *len = 0; return 0; }
    const uint32_t a = f->loca_long ? u32(f, f->loca + 4 * (size_t)g) : 2 * u16(f, f->loca + 2 * (size_t)g);
    const uint32_t b = f->loca_long ? u32(f, f->loca + 4 * (size_t)g + 4) : 2 * u16(f, f->loca + 2 * (size_t)g + 2);
    *len = b > a ? b - a : 0;
    return f->glyf + a;
}

/* ---- cobertura: acumulación de área con signo por segmento (como font-rs) ----------------------- */

typedef struct { float *acc; int w, h; } raster;

static void line(raster *r, float x0, float y0, float x1, float y1) {
    if (y0 == y1) return;
    float dir = 1;
    if (y0 > y1) { float t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; dir = -1; }
    const float dxdy = (x1 - x0) / (y1 - y0);
    float x = x0;
    if (y0 < 0) x -= y0 * dxdy;
    const int ys = y0 < 0 ? 0 : (int)y0, ye = (int)ceilf(y1) < r->h ? (int)ceilf(y1) : r->h;
    for (int y = ys; y < ye; y++) {
        float *row = r->acc + (size_t)y * r->w;
        const float dy = (y + 1 < y1 ? y + 1 : y1) - (y > y0 ? y : y0);
        const float xn = x + dxdy * dy, d = dy * dir;
        float a = x < xn ? x : xn, b = x < xn ? xn : x;
        if (a < 0) a = 0;
        if (b > r->w - 2) b = (float)(r->w - 2);
        if (a > b) a = b;
        const float af = floorf(a), bc = ceilf(b);
        const int ai = (int)af, bi = (int)bc;
        if (bi <= ai + 1) {
            const float xm = 0.5f * (a + b) - af;
            row[ai] += d - d * xm;
            row[ai + 1] += d * xm;
        } else {
            const float s = 1.0f / (b - a), a0f = a - af, b1f = b - bc + 1;
            const float a0 = 0.5f * s * (1 - a0f) * (1 - a0f), am = 0.5f * s * b1f * b1f;
            row[ai] += d * a0;
            if (bi == ai + 2) row[ai + 1] += d * (1 - a0 - am);
            else {
                const float a1 = s * (1.5f - a0f);
                row[ai + 1] += d * (a1 - a0);
                for (int xi = ai + 2; xi < bi - 1; xi++) row[xi] += d * s;
                const float a2 = a1 + (float)(bi - ai - 3) * s;
                row[bi - 1] += d * (1 - a2 - am);
            }
            row[bi] += d * am;
        }
        x = xn;
    }
}

static void quad(raster *r, float x0, float y0, float cx, float cy, float x1, float y1) {
    const float dd = fabsf(x0 - 2 * cx + x1) + fabsf(y0 - 2 * cy + y1);
    const int n = 1 + (int)sqrtf(dd * 4);
    float px = x0, py = y0;
    for (int i = 1; i <= n; i++) {
        const float t = (float)i / n, u = 1 - t;
        const float x = u * u * x0 + 2 * u * t * cx + t * t * x1, y = u * u * y0 + 2 * u * t * cy + t * t * y1;
        line(r, px, py, x, y);
        px = x; py = y;
    }
}

/* Transformación de unidades de la fuente a píxeles (y hacia abajo), con la de los compuestos. */
typedef struct { float a, b, c, d, e, f; } xform;

static void outline(const ttf_font *f, raster *r, int g, xform m, int depth) {
    uint32_t len;
    const uint32_t o = glyph_at(f, g, &len);
    if (!len || depth > 8) return;
    const int nc = s16(f, o);
    if (nc < 0) {   /* compuesto */
        size_t p = o + 10;
        for (uint32_t flags = 0x20; flags & 0x20;) {
            flags = u16(f, p);
            const int sub = (int)u16(f, p + 2);
            p += 4;
            float dx, dy;
            if (flags & 1) { dx = (float)s16(f, p); dy = (float)s16(f, p + 2); p += 4; }
            else { dx = (float)(int8_t)f->d[p]; dy = (float)(int8_t)f->d[p + 1]; p += 2; }
            if (!(flags & 2)) dx = dy = 0;   /* shortcut: anclaje por puntos sin implementar (no lo usan las letras latinas) */
            float a = 1, b = 0, c = 0, d = 1;
            if (flags & 8) { a = d = s16(f, p) / 16384.0f; p += 2; }
            else if (flags & 0x40) { a = s16(f, p) / 16384.0f; d = s16(f, p + 2) / 16384.0f; p += 4; }
            else if (flags & 0x80) { a = s16(f, p) / 16384.0f; b = s16(f, p + 2) / 16384.0f; c = s16(f, p + 4) / 16384.0f; d = s16(f, p + 6) / 16384.0f; p += 8; }
            const xform s = { m.a * a + m.c * b, m.b * a + m.d * b, m.a * c + m.c * d, m.b * c + m.d * d,
                              m.a * dx + m.c * dy + m.e, m.b * dx + m.d * dy + m.f };
            outline(f, r, sub, s, depth + 1);
        }
        return;
    }
    /* simple: puntos, banderas y coordenadas */
    const size_t ends = o + 10;
    const int npts = nc ? (int)u16(f, ends + 2 * (size_t)(nc - 1)) + 1 : 0;
    if (npts <= 0 || npts > 4096) return;
    size_t p = ends + 2 * (size_t)nc;
    p += 2 + u16(f, p);   /* instrucciones */
    uint8_t *fl = malloc((size_t)npts);
    float *px = malloc(sizeof(float) * (size_t)npts * 2), *py = px + npts;
    if (!fl || !px) { free(fl); free(px); return; }
    for (int i = 0; i < npts && p < f->n;) {
        const uint8_t v = f->d[p++];
        int rep = 1;
        if (v & 8) rep += f->d[p++];
        while (rep-- && i < npts) fl[i++] = v;
    }
    for (int k = 0; k < 2; k++) {   /* x y después y */
        const uint8_t sh = k ? 4 : 2, same = k ? 0x20 : 0x10;
        int v = 0;
        for (int i = 0; i < npts; i++) {
            if (fl[i] & sh) { const int dv = f->d[p++]; v += (fl[i] & same) ? dv : -dv; }
            else if (!(fl[i] & same)) { v += s16(f, p); p += 2; }
            (k ? py : px)[i] = (float)v;
        }
    }
    for (int i = 0; i < npts; i++) {
        const float x = px[i], y = py[i];
        px[i] = m.a * x + m.c * y + m.e;
        py[i] = m.b * x + m.d * y + m.f;
    }
    for (int c = 0, first = 0; c < nc; c++) {
        const int last = (int)u16(f, ends + 2 * (size_t)c);
        const int n = last - first + 1;
        if (n < 2 || last >= npts) { first = last + 1; continue; }
        /* empezar en un punto de la curva (o en el medio de dos de control) */
        int s = 0;
        while (s < n && !(fl[first + s] & 1)) s++;
        float sx, sy;
        if (s < n) { sx = px[first + s]; sy = py[first + s]; }
        else { s = 0; sx = (px[first] + px[first + 1]) / 2; sy = (py[first] + py[first + 1]) / 2; }
        float cx = sx, cy = sy, qx = 0, qy = 0;
        int ctl = 0;
        for (int k = 1; k <= n; k++) {
            const int i = first + (s + k) % n;
            const float x = px[i], y = py[i];
            if (fl[i] & 1) {
                if (ctl) quad(r, cx, cy, qx, qy, x, y); else line(r, cx, cy, x, y);
                cx = x; cy = y; ctl = 0;
            } else {
                if (ctl) { const float mx = (qx + x) / 2, my = (qy + y) / 2; quad(r, cx, cy, qx, qy, mx, my); cx = mx; cy = my; }
                qx = x; qy = y; ctl = 1;
            }
        }
        if (ctl) quad(r, cx, cy, qx, qy, sx, sy);
        else line(r, cx, cy, sx, sy);
        first = last + 1;
    }
    free(fl);
    free(px);
}

static uint32_t utf8_next(const char **s) {
    const uint8_t *p = (const uint8_t *)*s;
    uint32_t c = *p++;
    int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    if (more) c &= 0x3F >> more;
    while (more-- && (*p & 0xC0) == 0x80) c = c << 6 | (*p++ & 0x3F);
    *s = (const char *)p;
    return c;
}

uint8_t *ttf_text(const ttf_font *f, const char *utf8, int px, int sharp, int *w, int *h, int *base) {
    if (!utf8 || !*utf8 || px <= 0) return NULL;
    const float sc = (float)px / (float)f->upem;
    const int asc = (int)lroundf(f->ascent * sc), desc = (int)lroundf(f->descent * sc);
    int width = 0;
    for (const char *s = utf8; *s;) width += (int)lroundf(advance(f, glyph_index(f, utf8_next(&s))) * sc);
    const int W = width + 4, H = asc + desc + 2, B = 1 + asc;
    raster r = { calloc((size_t)W * H + 4, sizeof(float)), W, H };
    uint8_t *cov = malloc((size_t)W * H);
    if (!r.acc || !cov) { free(r.acc); free(cov); return NULL; }
    int pen = 1;
    for (const char *s = utf8; *s;) {
        const int g = glyph_index(f, utf8_next(&s));
        const xform m = { sc, 0, 0, -sc, (float)pen, (float)B };
        outline(f, &r, g, m, 0);
        pen += (int)lroundf(advance(f, g) * sc);
    }
    float a = 0;
    for (int i = 0; i < W * H; i++) {
        a += r.acc[i];
        float v = fabsf(a);
        if (v > 1) v = 1;
        cov[i] = sharp ? (v >= 0.5f ? 255 : 0) : (uint8_t)lroundf(powf(v, 0.75f) * 255);   /* gamma: GDI engorda los trazos con el hinting */
    }
    free(r.acc);
    *w = W; *h = H; *base = B;
    return cov;
}
