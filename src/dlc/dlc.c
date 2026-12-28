/* Lectura de los .EDAT de DLC (CPK): ver dlc.h. */
#include "dlc.h"

#include <stdlib.h>
#include <string.h>

#include "../lang/cpk.h"

int dlc_capacity(char category) {
    static const uint8_t CAP[12] = { 1, 25, 51, 25, 26, 26, 26, 26, 91, 31, 31, 31 };
    return category >= 'A' && category <= 'L' ? CAP[category - 'A'] : 0;
}

int dlc_digits(char category, int number, char out[3]) {
    if (number < 0 || number >= dlc_capacity(category)) return -1;
    out[0] = (char)('0' + number / 100);
    out[1] = (char)('0' + number / 10 % 10);
    out[2] = (char)('0' + number % 10);
    return 0;
}

int dlc_read(FILE *f, dlc_info *out) {
    cpk c;
    cpk_entry e;
    memset(out, 0, sizeof *out);
    if (!cpk_open(f, &c)) return -1;
    /* "C\r\n019", a veces con otro "\r\n" al final. */
    uint8_t *a = cpk_find(&c, "00_attest.txt", &e) && e.size >= 6 ? cpk_read(f, &e) : NULL;
    int ok = a && a[0] >= 'A' && a[0] <= 'L' && a[1] == '\r' && a[2] == '\n';
    for (int i = 3; ok && i < 6; i++) ok = a[i] >= '0' && a[i] <= '9';
    if (ok) {
        out->category = (char)a[0];
        out->number = (a[3] - '0') * 100 + (a[4] - '0') * 10 + (a[5] - '0');
        out->number_at = e.offset + 3;
        uint8_t *name = cpk_find(&c, "01_name.txt", &e) ? cpk_read(f, &e) : NULL;
        size_t n = !name ? 0 : e.size < sizeof out->name - 1 ? e.size : sizeof out->name - 1;
        if (n) memcpy(out->name, name, n);
        while (n && (out->name[n - 1] == '\r' || out->name[n - 1] == '\n' || out->name[n - 1] == ' ' || out->name[n - 1] == 0)) n--;
        out->name[n] = 0;
        free(name);
    }
    free(a);
    cpk_close(&c);
    return ok ? 0 : -1;
}
