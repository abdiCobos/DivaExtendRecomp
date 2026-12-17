/* Reubicar el EBOOT (PRX) en 0x08804000: port de scripts/prxreloc.py, compartido por el launcher de
 * Windows y la orden divaex de Linux. C puro. */
#include "prxreloc.h"

#include <stdlib.h>
#include <string.h>

#define BASE_ADDR PRX_BASE_ADDR
#define RD16(p) (*(uint16_t *)(p))
#define RD32(p) (*(uint32_t *)(p))

/* Más que toda la memoria de usuario de la PSP: un segmento más grande viene de un ELF roto. */
#define MAX_IMAGE 0x4000000u

/* El ELF puede venir de una ISO de fans: cada desplazamiento y tamaño se comprueba contra el archivo y
 * la imagen antes de usarlo. Uno que no cabe hace que se devuelva NULL. */
uint8_t *prx_relocate(const uint8_t *d, uint32_t n, uint32_t *out_n, uint32_t *out_nrel, uint32_t *out_image) {
    if (!d || n < 52 || memcmp(d, "\x7f" "ELF", 4)) return NULL;
    const uint16_t e_type = RD16(d + 16);
    const uint32_t entry = RD32(d + 24), phoff = RD32(d + 28), shoff = RD32(d + 32);
    const uint16_t phentsize = RD16(d + 42), phnum = RD16(d + 44), shentsize = RD16(d + 46), shnum = RD16(d + 48);
    if (phentsize < 32 || (uint64_t)phoff + (uint64_t)phnum * phentsize > n) return NULL;
    if (shnum && (shentsize < 40 || (uint64_t)shoff + (uint64_t)shnum * shentsize > n)) return NULL;

    uint32_t seg_off[8], seg_va[8], seg_fs[8], seg_ms[8], modinfo = 0; int nseg = 0;
    uint32_t mem_end = 0, file_end = 0;
    for (int i = 0; i < phnum && nseg < 8; i++) {
        const uint8_t *ph = d + phoff + i * phentsize;
        if (i == 0) modinfo = RD32(ph + 12) & 0x7FFFFFFFu;
        if (RD32(ph) != 1) continue;
        seg_off[nseg] = RD32(ph + 4); seg_va[nseg] = RD32(ph + 8);
        seg_fs[nseg] = RD32(ph + 16); seg_ms[nseg] = RD32(ph + 20);
        if ((uint64_t)seg_off[nseg] + seg_fs[nseg] > n) return NULL;
        if ((uint64_t)seg_va[nseg] + (seg_ms[nseg] > seg_fs[nseg] ? seg_ms[nseg] : seg_fs[nseg]) > MAX_IMAGE) return NULL;
        uint32_t m = seg_va[nseg] + (seg_ms[nseg] > seg_fs[nseg] ? seg_ms[nseg] : seg_fs[nseg]);
        if (m > mem_end) mem_end = m;
        if (seg_va[nseg] + seg_fs[nseg] > file_end) file_end = seg_va[nseg] + seg_fs[nseg];
        nseg++;
    }
    if (!nseg) return NULL;
    uint8_t *img = (uint8_t *)calloc(1, mem_end + 4), *orig = (uint8_t *)malloc(mem_end + 4), *o = NULL;
    uint32_t nrel = 0, cap = 0, *rel_off = NULL, *rel_info = NULL, *abs_off = NULL;
    if (!img || !orig) goto fail;
    for (int i = 0; i < nseg; i++) memcpy(img + seg_va[i], d + seg_off[i], seg_fs[i]);
    memcpy(orig, img, mem_end + 4);

    /* Reubicaciones de tipo A (0x700000A0): R_MIPS_32/26/HI16/LO16, como el cargador. */
    for (int i = 0; i < shnum; i++) {
        const uint8_t *sh = d + shoff + i * shentsize;
        if (RD32(sh + 4) != 0x700000A0u) continue;
        uint32_t off = RD32(sh + 16), sz = RD32(sh + 20);
        if ((uint64_t)off + sz > n) goto fail;
        for (uint32_t r = 0; r + 8 <= sz; r += 8) {
            if (nrel == cap) {
                cap = cap ? cap * 2 : 4096;
                uint32_t *a = realloc(rel_off, cap * 4), *b = a ? realloc(rel_info, cap * 4) : NULL;
                if (a) rel_off = a;
                if (!b) goto fail;
                rel_info = b;
            }
            rel_off[nrel] = RD32(d + off + r); rel_info[nrel] = RD32(d + off + r + 4); nrel++;
        }
    }
    abs_off = (uint32_t *)calloc(nrel + 1, 4);
    if (!abs_off) goto fail;
    for (uint32_t i = 0; i < nrel; i++) {
        const uint32_t type = rel_info[i] & 0xFF, ob = (rel_info[i] >> 8) & 0xFF, ab = (rel_info[i] >> 16) & 0xFF;
        if (ob >= (uint32_t)nseg || ab >= (uint32_t)nseg) continue;
        const uint64_t at64 = (uint64_t)seg_va[ob] + rel_off[i];
        if (at64 > mem_end) goto fail;   /* img tiene mem_end + 4 bytes */
        const uint32_t at = (uint32_t)at64, to = BASE_ADDR + seg_va[ab];
        uint32_t op = RD32(img + at);
        if (type == 2) op += to;
        else if (type == 4) op = (op & 0xFC000000u) | (((op & 0x03FFFFFFu) + (to >> 2)) & 0x03FFFFFFu);
        else if (type == 5) {
            int16_t lo = 0;
            for (uint32_t t = i + 1; t < nrel; t++)
                if ((rel_info[t] & 0xFF) == 6) {
                    const uint32_t lob = (rel_info[t] >> 8) & 0xFF;
                    const uint64_t lat = lob < (uint32_t)nseg ? (uint64_t)seg_va[lob] + rel_off[t] : (uint64_t)-1;
                    if (lat > mem_end + 2u) goto fail;
                    lo = *(int16_t *)(orig + lat);
                    break;
                }
            const uint32_t full = ((op & 0xFFFFu) << 16) + (uint32_t)(int32_t)lo + to;
            op = (op & 0xFFFF0000u) | (((full + 0x8000u) >> 16) & 0xFFFFu);
        } else if (type == 6) op = (op & 0xFFFF0000u) | ((op + to) & 0xFFFFu);
        *(uint32_t *)(img + at) = op;
        abs_off[i] = BASE_ADDR + at;
    }

    /* ELF de salida: un solo PT_LOAD contiguo en 0x100 y las reubicaciones ya absolutas. */
    const uint32_t IMG = 0x100, rel_at = (IMG + file_end + 3) & ~3u, sh_at = (rel_at + nrel * 8 + 3) & ~3u;
    const uint32_t total = sh_at + 3 * 40 + 1;
    o = (uint8_t *)calloc(1, total);
    if (!o) goto fail;
    memcpy(o, "\x7f" "ELF\x01\x01\x01", 7);
    *(uint16_t *)(o + 16) = e_type; *(uint16_t *)(o + 18) = 8; *(uint32_t *)(o + 20) = 1;
    *(uint32_t *)(o + 24) = BASE_ADDR + entry; *(uint32_t *)(o + 28) = 52; *(uint32_t *)(o + 32) = sh_at;
    *(uint32_t *)(o + 36) = 0x10A23001u; *(uint16_t *)(o + 40) = 52; *(uint16_t *)(o + 42) = 32;
    *(uint16_t *)(o + 44) = 1; *(uint16_t *)(o + 46) = 40; *(uint16_t *)(o + 48) = 3; *(uint16_t *)(o + 50) = 1;
    uint32_t *ph = (uint32_t *)(o + 52);
    ph[0] = 1; ph[1] = IMG; ph[2] = BASE_ADDR; ph[3] = IMG + (modinfo - seg_off[0]);
    ph[4] = file_end; ph[5] = mem_end; ph[6] = 7; ph[7] = 0x40;
    memcpy(o + IMG, img, file_end);
    for (uint32_t i = 0; i < nrel; i++) { *(uint32_t *)(o + rel_at + i * 8) = abs_off[i]; *(uint32_t *)(o + rel_at + i * 8 + 4) = rel_info[i] & 0xFF; }
    uint32_t *sh = (uint32_t *)(o + sh_at);
    sh[10 + 1] = 3; sh[10 + 4] = sh_at + 120; sh[10 + 5] = 1; sh[10 + 8] = 1;            /* .shstrtab vacía */
    sh[20 + 1] = 0x700000A0u; sh[20 + 4] = rel_at; sh[20 + 5] = nrel * 8; sh[20 + 8] = 4; sh[20 + 9] = 8;

    *out_n = total;
    if (out_nrel) *out_nrel = nrel;
    if (out_image) *out_image = file_end;
    free(img); free(orig); free(rel_off); free(rel_info); free(abs_off);
    return o;
fail:
    free(img); free(orig); free(rel_off); free(rel_info); free(abs_off); free(o);
    return NULL;
}
