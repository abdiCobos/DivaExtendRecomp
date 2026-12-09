/* Comparar versiones de los Releases ("v0.10.1", "0.9-prueba"). Solo cabecera: la usa el launcher y su prueba. */
#ifndef DIVAEX_VERSION_H
#define DIVAEX_VERSION_H

#include <ctype.h>

/* Por números, no como texto ("0.10" > "0.9"), hasta tres. Con los números iguales, una versión con
 * sufijo ("0.9-prueba") es anterior a la que no lo tiene ("0.9"): así una de prueba recibe la final. */
static int version_cmp(const char *a, const char *b) {
    if (*a == 'v') a++;
    if (*b == 'v') b++;
    for (int i = 0; i < 3; i++) {
        long x = 0, y = 0;
        while (isdigit((unsigned char)*a)) x = x * 10 + (*a++ - '0');
        while (isdigit((unsigned char)*b)) y = y * 10 + (*b++ - '0');
        if (x != y) return x < y ? -1 : 1;
        if (*a == '.') a++;
        if (*b == '.') b++;
    }
    const int sa = *a == '-', sb = *b == '-';
    return sa == sb ? 0 : sa ? -1 : 1;
}

#endif
