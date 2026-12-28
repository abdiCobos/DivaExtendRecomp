/* link_tree de divaex.c (la copia del juego para Android): lo viejo o cortado en el destino se reemplaza, lo que ya
 * está se salta, y lo que no se puede copiar es un error, no un «Listo». */
#undef NDEBUG   /* las pruebas se compilan en Release: sin esto assert no comprueba nada */
#define main divaex_main
#include "divaex.c"
#undef main
#include <assert.h>
#include <utime.h>

static int has(const char *p, const char *want) {
    uint8_t *b = read_all(p, NULL);
    const int ok = b && !strcmp((const char *)b, want);
    free(b);
    return ok;
}

int main(void) {
    assert(!system("rm -rf test_divaex && mkdir -p test_divaex/de/sub test_divaex/a && cd test_divaex/de && "
                   "printf uno > cortado && printf dos > viejo && printf tres > ya && printf cuatro > sub/nuevo"));
    assert(write_all("test_divaex/a/cortado", "u", 1) && write_all("test_divaex/a/viejo", "???", 3) && write_all("test_divaex/a/ya", "!!!!", 4));
    assert(!utime("test_divaex/a/viejo", &(struct utimbuf){ 1000000000, 1000000000 }));
    assert(link_tree("test_divaex/de", "test_divaex/a"));
    assert(has("test_divaex/a/cortado", "uno") && has("test_divaex/a/viejo", "dos") && has("test_divaex/a/sub/nuevo", "cuatro"));
    assert(has("test_divaex/a/ya", "!!!!"));   /* mismo tamaño y no más viejo: no se vuelve a copiar */

    assert(!system("rm test_divaex/a/cortado && mkdir test_divaex/a/cortado"));   /* ahí no se puede escribir */
    assert(!link_tree("test_divaex/de", "test_divaex/a"));
    assert(!link_tree("test_divaex/no_existe", "test_divaex/a"));
    puts("divaex: link_tree bien");
    return 0;
}
