/* Prueba de xdelta_verify (src/launcher/xdelta.c) con parches VCDIFF hechos a mano: solo cabeceras de
 * ventana con su adler32, que es lo único que lee. */
#undef NDEBUG   /* las pruebas se compilan en Release: sin esto assert no comprueba nada */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "xdelta.h"

static uint32_t adler32(const char *s, size_t n) {
    uint32_t a = 1, b = 0;
    while (n--) { a = (a + (uint8_t)*s++) % 65521; b = (b + a) % 65521; }
    return b << 16 | a;
}

/* Una ventana sin origen (VCD_ADLER32) que dice producir n bytes con esta suma. n < 128: un byte cada varint. */
static void window(FILE *f, size_t n, uint32_t sum) {
    const unsigned char w[] = { 4, 9, (unsigned char)n, 0, 0, 0, 0,
                                (unsigned char)(sum >> 24), (unsigned char)(sum >> 16), (unsigned char)(sum >> 8), (unsigned char)sum };
    fwrite(w, 1, sizeof w, f);
}

static void write_file(const wchar_t *path, const char *s) {
    FILE *f = _wfopen(path, L"wb");
    fwrite(s, 1, strlen(s), f);
    fclose(f);
}

int main(void) {
    const wchar_t *patch = L"test_xdelta.vcdiff", *out = L"test_xdelta.out";
    static const unsigned char head[] = { 0xD6, 0xC3, 0xC4, 0, 0 };
    FILE *f = _wfopen(patch, L"wb");
    fwrite(head, 1, 5, f);
    window(f, 10, adler32("hola mundo", 10));
    window(f, 5, adler32("adios", 5));
    window(f, 3, adler32("fin", 3));
    fclose(f);

    write_file(out, "hola mundoadiosfin");
    assert(xdelta_verify(patch, out) == 0);
    assert(!xdelta_bad(0, 18));

    write_file(out, "hola mundoADIOSfin");            /* la segunda ventana no cuadra */
    assert(xdelta_verify(patch, out) == 1);
    assert(!xdelta_bad(0, 10) && xdelta_bad(9, 2) && xdelta_bad(12, 1) && !xdelta_bad(15, 3));

    write_file(out, "hola mundoadios");               /* el resultado se corta: la última no cuadra */
    assert(xdelta_verify(patch, out) == 1);
    assert(xdelta_bad(15, 1));

    xdelta_forget();
    assert(!xdelta_bad(15, 1));

    write_file(patch, "no es un parche");
    assert(xdelta_verify(patch, out) == -1);
    assert(xdelta_verify(L"no_existe.vcdiff", out) == -1);

    _wremove(patch);
    _wremove(out);
    puts("xdelta: ok");
    return 0;
}
