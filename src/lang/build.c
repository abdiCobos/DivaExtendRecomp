/* Ver build.h. El texto de las imágenes lo dibuja ttf.c.
 * shortcut: el orden de los pasos está repetido en launcher.c (rutas wchar_t, GDI); si cambia uno, el otro. */
#define _GNU_SOURCE
#include "build.h"

#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __ANDROID__
#include <SDL3/SDL_iostream.h>
#endif

#include "../host/overlay.h"    /* solo el nombre del parche del CPK: lo lee el juego */
#include "../host/settings.h"   /* settings_text */
#include "cpk.h"
#include "font.h"
#include "image.h"
#include "lang.h"
#include "png.h"
#include "ttf.h"

void say(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vprintf(settings_text ? settings_text(fmt) : fmt, ap);
    va_end(ap);
    putchar('\n');
}

void join(char *out, const char *a, const char *b) { snprintf(out, PATH_MAX, "%s/%s", a, b); }

void mkdirs(const char *path) {
    char t[PATH_MAX];
    snprintf(t, sizeof t, "%s", path);
    for (char *c = t + 1; *c; c++)
        if (*c == '/') { *c = 0; mkdir(t, 0755); *c = '/'; }
    mkdir(t, 0755);
}

uint8_t *read_all(const char *p, size_t *n) {
#ifdef __ANDROID__
    if (*p != '/') return SDL_LoadFile(p, n);   /* de dentro de la APK; SDL lo pide con malloc */
#endif
    FILE *f = fopen(p, "rb");
    if (!f) return NULL;
    fseeko(f, 0, SEEK_END);
    const off_t size = ftello(f);
    fseeko(f, 0, SEEK_SET);
    uint8_t *b = size < 0 ? NULL : malloc((size_t)size + 1);
    if (b && fread(b, 1, (size_t)size, f) != (size_t)size) { free(b); b = NULL; }
    fclose(f);
    if (b) b[size] = 0;
    if (n) *n = (size_t)size;
    return b;
}

int write_all(const char *p, const void *d, size_t n) {
    FILE *f = fopen(p, "wb");
    if (!f) return 0;
    const int ok = fwrite(d, 1, n, f) == n;
    return fclose(f) == 0 && ok;
}

static const char *g_res;   /* de dónde salen lang/ y fonts/ (el `res` de build_lang) */

static void lang_problem(void *ctx, int line, uint32_t addr, enum lang_problem p, uint32_t a, uint32_t b) {
    (void)ctx;
    switch (p) {
    case LANG_BAD_LINE:    say("  línea %d: no es «dirección = texto».", line); break;
    case LANG_BAD_ADDRESS: say("  línea %d: %08X no es el comienzo de una frase del EBOOT.", line, addr); break;
    case LANG_REPEATED:    say("  línea %d: %08X repetida.", line, addr); break;
    case LANG_BAD_CHAR:    say("  línea %d: la letra U+%04X no está en letras.txt ni en Shift-JIS.", line, a); break;
    case LANG_TOO_LONG:    say("  línea %d: %08X no cabe (%u bytes en un hueco de %u).", line, addr, a, b); break;
    }
}

static void image_bad_line(void *ctx, int line) { say("  %s_imagenes.txt, línea %d: no es «archivo | x,y,ancho,alto | x,base | estilo | texto».", (const char *)ctx, line); }

/* El texto con la fuente del estilo (fonts/): cobertura 0-255, *cw × *ch, línea base en *base. */
static uint8_t *ttf_style_text(const lang_image_style *s, const char *utf8, int *cw, int *ch, int *base) {
    static char loaded[64];
    static uint8_t *data;
    static ttf_font font;
    if (strcmp(loaded, s->font)) {
        char p[PATH_MAX];
        size_t n;
        snprintf(p, sizeof p, "%sfonts/%s", g_res, s->font);
        free(data);
        data = read_all(p, &n);
        loaded[0] = 0;
        if (!data || !ttf_open(&font, data, n)) { say("ERROR: no se pudo leer %s.", p); return NULL; }
        snprintf(loaded, sizeof loaded, "%s", s->font);
    }
    return ttf_text(&font, utf8, s->px, s->sharp, cw, ch, base);
}

/* Una imagen del CPK con sus textos redibujados: un PNG nuevo (o el modelo, si es el pizarrón), o NULL. */
static uint8_t *build_image(FILE *f, const cpk *c, const lang_image_item *items, int n, size_t *out_n, int (*texts)[3]) {
    cpk_entry e;
    uint8_t *orig = cpk_find(c, items[0].file, &e) && e.size == e.extract ? cpk_read(f, &e) : NULL, *png = NULL;
    int w, h;
    const int board = strstr(items[0].file, ".igb") != NULL;
    uint8_t *rgba = !orig ? NULL : board ? lang_board_read(orig, e.size, &w, &h) : png_read_rgba(orig, e.size, &w, &h);
    if (!rgba) { free(orig); say("  línea %d: no se pudo leer %s del CPK.", items[0].line, items[0].file); return NULL; }
    for (int i = 0; i < n; i++) {
        const lang_image_style *s = lang_image_style_find(items[i].style);
        int cw, ch, base;
        lang_image_erase(rgba, w, h, items[i].ex, items[i].ey, items[i].ew, items[i].eh);
        uint8_t *raw = ttf_style_text(s, items[i].text, &cw, &ch, &base);
        if (!raw) continue;
        int fw;
        uint8_t *cov = lang_image_fit(raw, cw, ch, items[i].ex + items[i].ew - items[i].x - s->edge_w, &fw);
        free(raw);
        if (!cov) continue;
        lang_image_draw(rgba, w, h, cov, fw, ch, items[i].x, items[i].base - base, base, s);
        free(cov);
        texts[i][0] = items[i].x; texts[i][1] = items[i].base - 1; texts[i][2] = items[i].x + fw + s->edge_w;
    }
    if (board) { lang_board_write(orig, rgba); *out_n = e.size; png = orig; }
    else { *out_n = png_write_rgba(rgba, w, h, &png); free(orig); }
    free(rgba);
    return png;
}

/* Diva2ExData.cpk del idioma: el de game/jp más el parche `out`.divaex que el juego superpone
 * (src/host/overlay.c), con la fuente redibujada y las imágenes con su texto. */
static int build_lang_cpk(const char *jp_cpk, const char *out, const lang_letters *letters, const char *code) {
    static const struct { const char *name; int cw, ch; } FONTS[] = { { "font01.png", 8, 16 }, { "font12dot_01.png", 6, 12 } };
    enum { NF = sizeof FONTS / sizeof FONTS[0], MAX_ITEMS = 1024, MAX_FILES = 256 };
    static lang_image_item items[MAX_ITEMS];
    const char *name[NF + MAX_FILES];
    uint8_t *png[NF + MAX_FILES] = { 0 };
    size_t png_n[NF + MAX_FILES] = { 0 };
    int nrep = 0, ok = 0, nitems = 0;
    char desc[PATH_MAX], ov[PATH_MAX], tmp[PATH_MAX];
    snprintf(desc, sizeof desc, "%slang/%s_imagenes.txt", g_res, code);
    snprintf(ov, sizeof ov, "%s" OVERLAY_EXT, out);
    snprintf(tmp, sizeof tmp, "%s.tmp", ov);
    char *desc_text = (char *)read_all(desc, NULL);
    if (desc_text) nitems = lang_images_parse(desc_text, items, MAX_ITEMS, image_bad_line, (void *)code);
    free(desc_text);

    FILE *f = fopen(jp_cpk, "rb");
    cpk c = { 0 };
    if (!f || !cpk_open(f, &c)) { say("ERROR: no se pudo leer %s.", jp_cpk); goto done; }
    nitems = lang_images_expand(items, nitems, MAX_ITEMS, cpk_has, &c);
    for (int i = 0; i < NF; i++) {
        cpk_entry e;
        png_indexed p;
        uint8_t *orig = cpk_find(&c, FONTS[i].name, &e) && e.size == e.extract ? cpk_read(f, &e) : NULL;
        if (!orig || !png_read(orig, e.size, &p)) { free(orig); say("ERROR: no se pudo leer %s del CPK.", FONTS[i].name); goto done; }
        const int n = lang_font_compose(p.px, p.w, p.h, FONTS[i].cw, FONTS[i].ch, p.alpha, p.gray, letters);
        if (n < 0) say("ERROR: no sé dibujar la letra U+%04X de letras.txt.", letters->cp[-n - 1]);
        if (n > 0) png_n[nrep] = png_rewrite(orig, e.size, &p, &png[nrep]);
        name[nrep++] = FONTS[i].name;
        png_free(&p);
        free(orig);
        if (n <= 0 || !png_n[nrep - 1]) goto done;
    }
    static char log_name[MAX_FILES][72];
    for (int i = 0; i < nitems && nrep + 1 < NF + MAX_FILES;) {
        int j = i + 1;
        while (j < nitems && !strcmp(items[j].file, items[i].file)) j++;
        static int texts[MAX_ITEMS][3];
        memset(texts, 0, sizeof texts);
        png[nrep] = build_image(f, &c, items + i, j - i, &png_n[nrep], texts);
        if (png[nrep]) {
            name[nrep++] = items[i].file;
            char *lg = log_name[nrep - NF - 1];
            cpk_entry e;
            for (int k = 0; k < 2; k++) {
                snprintf(lg, 72, "%.*s%s", (int)strlen(items[i].file) - 4, items[i].file, k ? ".txt" : "_log.txt");
                if (cpk_find(&c, lg, &e)) break;
                lg[0] = 0;
            }
            uint8_t *t = lg[0] && e.size == e.extract ? cpk_read(f, &e) : NULL;
            if (t) png[nrep] = (uint8_t *)lang_layout_widen((const char *)t, e.size, (const int (*)[3])texts, j - i, &png_n[nrep]);
            free(t);
            if (png[nrep]) name[nrep++] = lg;
        }
        i = j;
    }
    if (nitems) say("  imágenes: %d archivos con texto redibujado.", nrep - NF);
    unlink(out);   /* un enlace o una copia de versiones anteriores: el original no se toca */
    FILE *of = fopen(tmp, "wb");
    ok = of && cpk_write_overlay(f, &c, nrep, name, png, png_n, of);
    if (of && fclose(of)) ok = 0;
    ok = ok && !rename(tmp, ov);
    if (!ok) { say("ERROR: no se pudo escribir %s.", ov); unlink(tmp); }   /* queda el que hubiera */
done:
    cpk_close(&c);
    if (f) fclose(f);
    for (int i = 0; i < nrep; i++) free(png[i]);
    return ok;
}

int build_lang(const char *res, const char *root, const char *code, const char *id) {
    g_res = res;
    char table_path[PATH_MAX], letters_path[PATH_MAX], jp_elf[PATH_MAX], dir[PATH_MAX], elf[PATH_MAX], tmp[PATH_MAX], disc[PATH_MAX], jp[PATH_MAX], ini[PATH_MAX];
    snprintf(table_path, sizeof table_path, "%slang/%s.txt", res, code);
    snprintf(letters_path, sizeof letters_path, "%slang/letras.txt", res);
    join(jp_elf, root, "game/jp/PSP_GAME/SYSDIR/NPJH50465_EBOOT.reloc.elf");
    snprintf(dir, sizeof dir, "%s/game/lang/%s", root, code);
    join(elf, dir, "eboot.reloc.elf");
    snprintf(tmp, sizeof tmp, "%s.tmp", elf);
    join(disc, dir, "disc");
    join(jp, root, "game/jp");
    join(ini, dir, "lang.ini");

    int ok = 0;
    size_t elf_size = 0;
    char *table = (char *)read_all(table_path, NULL), *letters_text = (char *)read_all(letters_path, NULL);
    uint8_t *img = read_all(jp_elf, &elf_size);
    lang_letters letters;
    if (!table || !letters_text) { say("ERROR: falta %s o lang/letras.txt.", table_path); goto done; }
    if (!img) { say("ERROR: falta el EBOOT japonés reubicado: prepara el juego primero."); goto done; }
    if (lang_letters_parse(letters_text, &letters) < 0) { say("ERROR: lang/letras.txt está mal escrito."); goto done; }

    uint32_t seg_off = 0, seg_size = 0, seg_addr = 0;   /* el segmento cargable: ahí están las frases */
    if (elf_size >= 52 && !memcmp(img, "\x7f" "ELF", 4)) {
        uint32_t phoff;
        uint16_t phnum;
        memcpy(&phoff, img + 28, 4);
        memcpy(&phnum, img + 44, 2);
        for (int i = 0; i < phnum && phoff + (i + 1) * 32u <= elf_size; i++) {
            uint32_t ph[5];
            memcpy(ph, img + phoff + i * 32, sizeof ph);
            if (ph[0] == 1) { seg_off = ph[1]; seg_addr = ph[2]; seg_size = ph[4]; break; }
        }
    }
    if (!seg_size || seg_off + (size_t)seg_size > elf_size) { say("ERROR: el EBOOT reubicado no es válido."); goto done; }

    char name_u8[128];
    const int n = lang_apply(table, &letters, img + seg_off, seg_size, seg_addr, name_u8, sizeof name_u8, lang_problem, NULL);
    mkdirs(dir);
    if (!write_all(tmp, img, elf_size) || rename(tmp, elf)) { say("ERROR: no se pudo escribir %s.", elf); unlink(tmp); goto done; }
    int fonts;
    {
        char jp_cpk[PATH_MAX], afs[PATH_MAX], out_cpk[PATH_MAX];
        join(jp_cpk, jp, "PSP_GAME/USRDIR/media/afs/Diva2ExData.cpk");
        join(afs, disc, "PSP_GAME/USRDIR/media/afs");
        join(out_cpk, afs, "Diva2ExData.cpk");
        mkdirs(afs);
        say("  fuente: %d letras nuevas en Diva2ExData.cpk...", letters.n);
        fonts = build_lang_cpk(jp_cpk, out_cpk, &letters, code);
        if (!fonts) say("  Aviso: sin la fuente nueva, los acentos se verán como kana.");
    }
    FILE *f = fonts ? fopen(ini, "wb") : NULL;   /* si no, sigue desactualizado y se intenta otra vez */
    if (f) {
        fprintf(f, "# Generado desde lang/%s.txt. Se rehace al cambiar la traducción.\nnombre = %s\n%s", code, name_u8[0] ? name_u8 : "?", id);
        fclose(f);
    }
    say("Idioma %s: %d frases traducidas.", code, n);
    ok = 1;
done:
    free(table); free(letters_text); free(img);
    return ok;
}
