/* Verificar un parche xdelta (VCDIFF) aplicado con -n: qué tramos del resultado no cuadran. Solo Windows. */
#ifndef DIVAEX_XDELTA_H
#define DIVAEX_XDELTA_H

#include <stdint.h>
#include <wchar.h>

/* Cuántas ventanas del parche no cuadran con out (y las apunta), o -1 si no pudo leer uno de los dos. */
int xdelta_verify(const wchar_t *patch, const wchar_t *out);
/* 1 si [from, from+size) toca una ventana que no cuadró en la última verificación. */
int xdelta_bad(uint64_t from, uint64_t size);
/* Olvida las ventanas apuntadas (una ISO ya traducida no se verifica). */
void xdelta_forget(void);

#endif
