#ifndef DIVAEX_PRXRELOC_H
#define DIVAEX_PRXRELOC_H

#include <stdint.h>

#define PRX_BASE_ADDR 0x08804000u

/* El PRX descifrado `d` (n bytes) como ELF con un solo PT_LOAD en PRX_BASE_ADDR y las reubicaciones ya
 * aplicadas (lo que carga el runtime). Devuelve el ELF (libera con free) y su tamaño en *out_n, o NULL.
 * *out_nrel y *out_image (opcionales): reubicaciones aplicadas y bytes de la imagen. */
uint8_t *prx_relocate(const uint8_t *d, uint32_t n, uint32_t *out_n, uint32_t *out_nrel, uint32_t *out_image);

#endif
