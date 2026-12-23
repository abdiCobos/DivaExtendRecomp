#include "extend_iso.h"

#include <string.h>

static int same_hex(const char *a, const char *b) {
    for (; *a && *b; a++, b++) {
        const char x = *a >= 'a' && *a <= 'z' ? *a - 32 : *a, y = *b >= 'a' && *b <= 'z' ? *b - 32 : *b;
        if (x != y) return 0;
    }
    return !*a && !*b;
}

int extend_known_sha1(const char *hex) { return same_hex(hex, EXPECTED_SHA1) || same_hex(hex, BAHAMUT_SHA1); }

void extend_code_mask(uint8_t *code) {
    static const uint32_t FAN_CODE[] = { 0x0887AC14u, 0x0887C120u, 0x0887D2A0u, 0x0891273Cu, 0x089C2DB0u };
    for (size_t i = 0; i < sizeof FAN_CODE / sizeof *FAN_CODE; i++) memset(code + FAN_CODE[i] - 0x08804000u, 0, 4);
}

int extend_undo_60fps(uint8_t *code) {
    uint8_t *w = code + 0x08ADC91Cu - 0x08804000u;
    if (memcmp(w, "\x01\x00\x04\x34", 4)) return 0;
    memcpy(w, "\xF8\x01\x04\x8E", 4);
    return 1;
}

static uint32_t le32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

int iso_record(const uint8_t *d, uint32_t size, uint32_t pos, uint32_t *next, iso_rec *r) {
    const uint32_t len = d[pos];
    if (!len) { *next = (pos / 2048 + 1) * 2048; return 0; }   /* relleno hasta el siguiente sector */
    *next = pos + len;
    if (len < 34 || (uint64_t)pos + len > size) return -1;
    const uint32_t nlen = d[pos + 32];
    if (33 + nlen > len) return -1;
    const char *name = (const char *)d + pos + 33;
    if (nlen == 1 && (name[0] == 0 || name[0] == 1)) return 0;   /* «.» y «..» del propio directorio */
    uint32_t k = 0;
    while (k < nlen && name[k] != ';') k++;
    memcpy(r->name, name, k);
    r->name[k] = 0;
    if (!k || !strcmp(r->name, ".") || !strcmp(r->name, "..") || memchr(r->name, 0, k) || strpbrk(r->name, "/\\:")) return -1;
    r->lba = le32(d + pos + 2);
    r->size = le32(d + pos + 10);
    r->dir = (d[pos + 25] & 2) != 0;
    return 1;
}
