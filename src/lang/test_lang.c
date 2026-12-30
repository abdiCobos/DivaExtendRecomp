/* Prueba de src/lang con una imagen inventada (ctest). */
#include "lang.h"

#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FALLA línea %d: %s\n", __LINE__, #c); fails++; } } while (0)

static int problems[8], last_a, last_b;
static void report(void *ctx, int line, uint32_t addr, enum lang_problem p, uint32_t a, uint32_t b) {
    (void)ctx; (void)line; (void)addr;
    problems[p]++; last_a = (int)a; last_b = (int)b;
}

int main(void) {
    lang_letters L;
    CHECK(lang_letters_parse("# letras\nA1 á\nA2 ñ\r\nA3 ¿\n", &L) == 3);
    CHECK(L.byte[1] == 0xA2 && L.cp[1] == 0xF1);
    CHECK(lang_letters_parse("E0 á\n", &L) == -1);   /* fuera de A1–DF */
    CHECK(lang_letters_parse("A1 á\nA2 ñ\nA3 ¿\n", &L) == 3);

    uint8_t out[16];
    uint32_t bad = 0;
    CHECK(lang_encode("¿Año?", &L, out, sizeof out, NULL) == 5 && !memcmp(out, "\xA3" "A\xA2o?", 5));
    CHECK(lang_encode("○ Sí", &L, out, sizeof out, &bad) == -1 && bad == 0xED);   /* í no está */
    CHECK(lang_encode("○×", &L, out, sizeof out, NULL) == 4 && !memcmp(out, "\x81\x9B\x81\x7E", 4));
    CHECK(lang_encode("a\\nb", &L, out, sizeof out, NULL) == 3 && out[1] == '\n');
    CHECK(lang_encode("abcdef", &L, out, 4, NULL) == -2);

    /* imagen en 0x1000: «AAAA» (0) y 3 ceros; «BB» (7) y 1 cero; «CCCCCC» (10) y 2 ceros */
    uint8_t img[] = "AAAA\0\0\0BB\0CCCCCC\0";
    const size_t size = sizeof img;   /* incluye el cero final de la cadena C */
    CHECK(lang_slot(img, size, 0) == 6 && lang_slot(img, size, 7) == 2 && lang_slot(img, size, 10) == 7);

    char name[32];
    const char *table =
        "nombre = Prueba\n"
        "00001000 = ¿Año?\n"       /* 5 bytes en un hueco de 6: cabe y usa el relleno */
        "00001007 = b\n"           /* más corta: el resto de la original se borra */
        "0000100B = x\n"           /* no empieza frase (es su segundo byte) */
        "00001000 = otra\n"        /* repetida */
        "0000100B\n"               /* mal escrita */
        "00001007 = muy larga\n"   /* repetida */
        "00001009 = Sí\n";         /* mala dirección: es un cero */
    const int n = lang_apply(table, &L, img, size, 0x1000, name, sizeof name, report, NULL);
    CHECK(n == 2);
    CHECK(!strcmp(name, "Prueba"));
    CHECK(!memcmp(img, "\xA3" "A\xA2o?", 5) && img[5] == 0 && img[6] == 0);
    CHECK(img[7] == 'b' && img[8] == 0 && img[9] == 0 && img[10] == 'C');
    CHECK(problems[LANG_BAD_ADDRESS] == 2 && problems[LANG_REPEATED] == 2 && problems[LANG_BAD_LINE] == 1);

    /* no cabe: «CCCCCC» tiene 7 de hueco (6 + 1 cero sobrante) */
    memset(problems, 0, sizeof problems);
    CHECK(lang_apply("0000100A = 12345678\n", &L, img, size, 0x1000, NULL, 0, report, NULL) == 0);
    CHECK(problems[LANG_TOO_LONG] == 1 && last_a == 8 && last_b == 7);
    CHECK(lang_apply("0000100A = 1234567\n", &L, img, size, 0x1000, NULL, 0, report, NULL) == 1);
    CHECK(!memcmp(img + 10, "1234567", 7) && img[17] == 0);

    /* una frase precedida por un byte de control de otro dato: se admite y ese byte no se toca */
    uint8_t ctl[] = "\0\1Tuto\0\0";
    CHECK(lang_apply("00002002 = Tut\n", &L, ctl, sizeof ctl, 0x2000, NULL, 0, report, NULL) == 1);
    CHECK(ctl[1] == 1 && !memcmp(ctl + 2, "Tut", 3) && ctl[5] == 0);

    /* pegada a otro dato (un float): se admite si el juego apunta a ella o si ese dato acaba en FF; si no, no */
    uint8_t glued[] = "\x08\x20\0\0" "\0\0\x80\x3F" "Menu\0\0\0\0" "\0\0\x80\x3F" "Otro\0\0\0\xFF" "Fin";
    memset(problems, 0, sizeof problems);
    CHECK(lang_apply("00002008 = Si\n00002014 = No\n0000201C = Ya\n", &L, glued, sizeof glued, 0x2000, NULL, 0, report, NULL) == 2);
    CHECK(problems[LANG_BAD_ADDRESS] == 1 && glued[7] == 0x3F && glued[10] == 0 && !memcmp(glued + 20, "Otro", 4));
    CHECK(glued[27] == 0xFF && !memcmp(glued + 28, "Ya\0", 3));

    /* ceros que no son relleno: un puntero lleva a 0x3006, y un lui + lw, a 0x3016 */
    uint8_t ref[40] = "AA\0\0\0\0\0\0\x06\x30\0\0\0\0\0\0BB";
    memcpy(ref + 24, "\0\0\x04\x3C\x16\x30\x87\x8C", 8);   /* lui a0,0; lw a3,0x3016(a0) */
    memset(problems, 0, sizeof problems);
    CHECK(lang_apply("00003000 = 1234567\n00003010 = 1234567\n", &L, ref, sizeof ref, 0x3000, NULL, 0, report, NULL) == 0);
    CHECK(problems[LANG_TOO_LONG] == 2 && last_a == 7 && last_b == 6);
    CHECK(lang_apply("00003000 = 123456\n00003010 = 123456\n", &L, ref, sizeof ref, 0x3000, NULL, 0, report, NULL) == 2);
    CHECK(!memcmp(ref, "123456\0\0\x06\x30", 10) && !memcmp(ref + 16, "123456\0\0\0\0\x04", 11));

    /* letra sin byte */
    memset(problems, 0, sizeof problems);
    CHECK(lang_apply("00001000 = ü\n", &L, img, size, 0x1000, NULL, 0, report, NULL) == 0);
    CHECK(problems[LANG_BAD_CHAR] == 1 && last_a == 0xFC);

    printf(fails ? "test_lang: %d fallos\n" : "test_lang: bien\n", fails);
    return fails != 0;
}
