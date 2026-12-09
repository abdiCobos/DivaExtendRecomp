/* Prueba de version_cmp (src/launcher/version.h): la que decide si el launcher ofrece una actualización. */
#undef NDEBUG   /* las pruebas se compilan en Release: sin esto assert no comprueba nada */
#include <assert.h>
#include <stdio.h>

#include "version.h"

int main(void) {
    assert(version_cmp("v0.9", "0.8") > 0);
    assert(version_cmp("v0.10", "0.9") > 0);             /* por números, no como texto */
    assert(version_cmp("v0.10.1", "0.10") > 0);
    assert(version_cmp("v0.8", "0.8") == 0);
    assert(version_cmp("v0.8", "0.9") < 0);
    assert(version_cmp("v0.9", "0.9-prueba") > 0);       /* la final, a quien tiene la de prueba */
    assert(version_cmp("v0.9-prueba", "0.9") < 0);       /* y la de prueba no, a quien tiene la final */
    assert(version_cmp("v0.9-linux-prueba", "0.9-prueba") == 0);
    assert(version_cmp("v1.0", "0.9-prueba") > 0);
    puts("version: ok");
    return 0;
}
