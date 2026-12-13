#include "overlay.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct overlay {
    FILE *orig, *ov;
    uint64_t base, size;
    uint32_t n;
    struct { uint64_t off, len, at; } r[OVERLAY_MAX_RANGES];
};

static int seek(FILE *f, uint64_t pos) {
#ifdef _WIN32
    return _fseeki64(f, (long long)pos, SEEK_SET);
#else
    return fseeko(f, (off_t)pos, SEEK_SET);
#endif
}

overlay *overlay_open(const char *path) {
    char p[1100];
    snprintf(p, sizeof p, "%s" OVERLAY_EXT, path);
    return overlay_open_at(path, p);
}

static overlay *open_plain(const char *path) {
    overlay *o = calloc(1, sizeof *o);
    if (o && (o->orig = fopen(path, "rb")) && !fseek(o->orig, 0, SEEK_END)) {
#ifdef _WIN32
        o->base = o->size = (uint64_t)_ftelli64(o->orig);
#else
        o->base = o->size = (uint64_t)ftello(o->orig);
#endif
        return o;
    }
    if (o && o->orig) fclose(o->orig);
    free(o);
    return NULL;
}

overlay *overlay_open_at(const char *path, const char *p) {
    if (!p) return open_plain(path);
    FILE *ov = fopen(p, "rb");
    if (!ov) return NULL;
    overlay *o = calloc(1, sizeof *o);
    char magic[8];
    uint64_t at = 8 + 8 + 8 + 4, orig_size = 0;
    int ok = o && fread(magic, 1, 8, ov) == 8 && !memcmp(magic, "DIVAEXOV", 8) && fread(&o->base, 8, 1, ov) == 1 &&
             fread(&o->size, 8, 1, ov) == 1 && fread(&o->n, 4, 1, ov) == 1 && o->n <= OVERLAY_MAX_RANGES;
    for (uint32_t i = 0; ok && i < o->n; i++) {
        ok = fread(&o->r[i].off, 8, 1, ov) == 1 && fread(&o->r[i].len, 8, 1, ov) == 1 &&
             (!i || o->r[i].off >= o->r[i - 1].off + o->r[i - 1].len) && o->r[i].off + o->r[i].len <= o->size;
        at += 16;
    }
    for (uint32_t i = 0; ok && i < o->n; i++) { o->r[i].at = at; at += o->r[i].len; }
    if (ok) {
        o->orig = fopen(path, "rb");
        ok = o->orig && !fseek(o->orig, 0, SEEK_END);
        if (ok) {
#ifdef _WIN32
            orig_size = (uint64_t)_ftelli64(o->orig);
#else
            orig_size = (uint64_t)ftello(o->orig);
#endif
        }
        /* un parche hecho para otro original serviría basura: mejor el original tal cual */
        ok = ok && orig_size == o->base;
    }
    if (!ok) {
        fprintf(stderr, "overlay: %s no corresponde a su original; se ignora.\n", p);
        if (o && o->orig) fclose(o->orig);
        free(o);
        fclose(ov);
        return NULL;
    }
    o->ov = ov;
    return o;
}

uint64_t overlay_size(const overlay *o) { return o->size; }

size_t overlay_read(void *ctx, uint64_t pos, void *dst, size_t n) {
    overlay *o = ctx;
    uint8_t *d = dst;
    size_t done = 0;
    while (done < n && pos < o->size) {
        uint64_t want = n - done;
        if (want > o->size - pos) want = o->size - pos;
        FILE *src = o->orig;
        uint64_t from = pos;
        for (uint32_t i = 0; i < o->n; i++) {
            if (pos >= o->r[i].off && pos < o->r[i].off + o->r[i].len) {
                src = o->ov;
                from = o->r[i].at + (pos - o->r[i].off);
                if (want > o->r[i].off + o->r[i].len - pos) want = o->r[i].off + o->r[i].len - pos;
                break;
            }
            if (o->r[i].off > pos && want > o->r[i].off - pos) want = o->r[i].off - pos;
        }
        size_t got;
        if (src == o->orig && pos >= o->base) {
            memset(d + done, 0, (size_t)want);
            got = (size_t)want;
        } else {
            if (src == o->orig && want > o->base - pos) want = o->base - pos;
            got = seek(src, from) ? 0 : fread(d + done, 1, (size_t)want, src);
        }
        done += got;
        pos += got;
        if (got < want) break;
    }
    return done;
}

void overlay_close(void *ctx) {
    overlay *o = ctx;
    fclose(o->orig);
    if (o->ov) fclose(o->ov);
    free(o);
}
