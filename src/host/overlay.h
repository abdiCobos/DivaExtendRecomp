/* Archivos del disco con tramos sustituidos sin copiarlos: junto a «X» puede haber «X.divaex», y el
 * juego ve X con esos tramos cambiados (y, si el parche lo dice, más largo). Así el CPK de un idioma
 * pesa unos MB en vez de los 514 de una copia.
 *
 * Formato (little endian): "DIVAEXOV", u64 tamaño del original, u64 tamaño que ve el juego,
 * u32 número de tramos, y por tramo u64 posición y u64 largo, ordenados y sin solaparse. Después,
 * los datos de los tramos, seguidos. Lo que no cubre ningún tramo sale del original (ceros más allá
 * de su final). */
#ifndef DIVAEX_OVERLAY_H
#define DIVAEX_OVERLAY_H

#include <stddef.h>
#include <stdint.h>

#define OVERLAY_EXT ".divaex"
#define OVERLAY_EXT_W L".divaex"
#define OVERLAY_MAX_RANGES 16

typedef struct overlay overlay;

/* Abre `path` con su parche `path`.divaex. NULL si no hay parche o no corresponde a ese original. */
overlay *overlay_open(const char *path);
/* Lo mismo con el parche en otro sitio (`patch`), o sin parche si es NULL: el archivo tal cual. */
overlay *overlay_open_at(const char *path, const char *patch);
uint64_t overlay_size(const overlay *o);
size_t overlay_read(void *o, uint64_t pos, void *dst, size_t n);
void overlay_close(void *o);

#endif
