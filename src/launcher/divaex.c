/* divaex: preparar y jugar en Linux desde la terminal (Fase F4).
 *
 *   divaex prepare <iso>   verifica la ISO, la extrae, descifra y reubica el EBOOT, genera el C y lo
 *                          compila (pspdecrypt y Zig se descargan la primera vez, como en Windows)
 *   divaex graphics <cuál> gl, vulkan (en pruebas) o software
 *   divaex play            abre el juego (también sin argumentos, si ya está preparado)
 *
 * Es el mismo flujo que «Preparar» y «JUGAR» del launcher de Windows, con rutas UTF-8 y POSIX.
 * La carpeta es la del paquete: bin/allegrexrecomp, sdk/ (runtime y host ya compilados), lang/...
 * Usa sha256sum, sha1sum, curl (o wget) y tar (para el .tar.xz de Zig), que trae cualquier distribución. */
#define _GNU_SOURCE
#include <dirent.h>
#include <limits.h>
#include <spawn.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <fcntl.h>
#include <unistd.h>

#include "../host/overlay.h"    /* solo el nombre del parche del CPK: lo lee el juego */
#include "../host/settings.h"   /* el idioma elegido: lo lee el juego del mismo settings.ini */
#include "../lang/cpk.h"
#include "../lang/font.h"
#include "../lang/image.h"
#include "../lang/lang.h"
#include "../lang/png.h"        /* también raw_inflate, para el .zip de pspdecrypt */
#include "../lang/ttf.h"        /* el texto de las imágenes (en Windows lo dibuja GDI) */
#include "prxreloc.h"
#include "ui_textos.h"        /* los mensajes en cada idioma, los mismos del launcher */
#include "extend_iso.h"

extern char **environ;

/* pspdecrypt (GPL-3, lleva las claves de PSP) en código fuente: su binario de Linux pide OpenSSL 1.1,
 * que las distribuciones actuales ya no traen. Se compila aquí, con Zig, solo lo que descifra un PRX
 * (PrxDecrypter y libkirk) y nuestro sdk/prxdec.cpp, igual que el prxdec del equipo de desarrollo. */
#define PSPDECRYPT_COMMIT "c156627db7634d395c380c0a9589130f603307fc"
#define PSPDECRYPT_URL "https://github.com/John-K/pspdecrypt/archive/" PSPDECRYPT_COMMIT ".zip"
#define PSPDECRYPT_SHA256 "0d01400abf40260a12c41cfb201ca0d326767f5b5c9374c5fbeb0504fd6a6db2"
#define ZIG_URL "https://ziglang.org/download/0.17.1/zig-x86_64-linux-0.17.1.tar.xz"
#define ZIG_SHA256 "3581863e3cbcfd0fce0efc682ce7e9e93da96668a977791d356a26d2a7e9b17a"
#define ZIG_DIR "tools/zig/zig-x86_64-linux-0.17.1"
#define ZIG_FILE "zig-x86_64-linux-0.17.1.tar.xz"
#define ZIG_MIRRORS_URL "https://ziglang.org/download/community-mirrors.txt"
/* FFmpeg 8.1 LGPL de BtbN, el mismo lanzamiento que usa el launcher de Windows. El de las distribuciones
 * no sirve: casi ninguna trae aún libavcodec 62, y Fedora quita el H.264 de los vídeos. Pide glibc 2.28. */
#define FFMPEG_NAME "ffmpeg-n8.1.3-9-g29e619e767-linux64-lgpl-shared-8.1"
#define FFMPEG_URL "https://github.com/BtbN/FFmpeg-Builds/releases/download/autobuild-2026-09-30-13-08/" FFMPEG_NAME ".tar.xz"
#define FFMPEG_SHA256 "d4d7b6936f492c0b866b1cb4a29a1bbae09d6a064b4ec4eb90c95bed7969535a"
/* El nombre con el que el juego las abre (dlopen) y el archivo real dentro del .tar.xz. */
static const char *const FFMPEG_LIBS[][2] = {
    { "libavcodec.so.62", "libavcodec.so.62.28.103" }, { "libavutil.so.60", "libavutil.so.60.26.103" },
    { "libswresample.so.6", "libswresample.so.6.3.103" }, { "libavformat.so.62", "libavformat.so.62.12.103" },
};
#define FFMPEG_NLIBS (sizeof FFMPEG_LIBS / sizeof *FFMPEG_LIBS)
/* El mismo destino con el que se compilan el runtime y el host del paquete (cmake/zig-linux.cmake). */
#define TARGET "x86_64-linux-gnu.2.31"

static char g_root[PATH_MAX];

/* ---- mensajes en el idioma del sistema --------------------------------------------------------- */

/* El idioma del sistema, entre los que hay: el de los mensajes y, la primera vez, el del juego. */
static const char *sys_lang(void) {
    const char *l = getenv("LC_ALL");
    if (!l || !*l) l = getenv("LC_MESSAGES");
    if (!l || !*l) l = getenv("LANG");
    return !l ? "en" : !strncmp(l, "es", 2) ? "es-MX" : !strncmp(l, "pt", 2) ? "pt-BR" : !strncmp(l, "ja", 2) ? "ja" : "en";
}

/* Un texto de ui_textos.h en UTF-8 (en Linux, cada wchar_t es un carácter entero). */
static void to_utf8(const wchar_t *s, char *out, size_t n) {
    static const unsigned LEAD[] = { 0, 0xC0, 0xE0, 0xF0 };
    for (; *s && n > 4; s++) {
        const uint32_t c = (uint32_t)*s;
        const int more = c < 0x80 ? 0 : c < 0x800 ? 1 : c < 0x10000 ? 2 : 3;
        *out++ = (char)(LEAD[more] | c >> 6 * more);
        for (int i = more - 1; i >= 0; i--) *out++ = (char)(0x80 | (c >> 6 * i & 0x3F));
        n -= (size_t)more + 1;
    }
    *out = 0;
}

/* Como T() en launcher.c: la clave es el texto en español. test_ui (ctest) falla si a un mensaje de aquí o de
 * settings.c le falta la traducción. */
__attribute__((format_arg(1))) static const char *T(const char *es) {
    static char buf[4][4096];   /* varios en un mismo printf */
    static int k;
    const char *l = sys_lang();
    if (!strcmp(l, "es-MX")) return es;
    const wchar_t *const (*t)[2] = !strcmp(l, "ja") ? UI_JA : !strcmp(l, "pt-BR") ? UI_PT : UI_EN;
    const size_t n = t == UI_JA ? sizeof UI_JA / sizeof *UI_JA : t == UI_PT ? sizeof UI_PT / sizeof *UI_PT : sizeof UI_EN / sizeof *UI_EN;
    char *b = buf[k++ % 4];
    for (size_t i = 0; i < n; i++) {
        to_utf8(t[i][0], b, sizeof buf[0]);
        if (!strcmp(b, es)) { to_utf8(t[i][1], b, sizeof buf[0]); return b; }
    }
    return es;
}

/* Un mensaje, traducido y con su salto de línea. */
__attribute__((format(printf, 1, 2))) static void say(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vprintf(T(fmt), ap);
    va_end(ap);
    putchar('\n');
}

/* ---- utilidades ------------------------------------------------------------------------------ */

/* out no puede ser a ni b (snprintf con origen y destino iguales no está definido). */
static void join(char *out, const char *a, const char *b) { snprintf(out, PATH_MAX, "%s/%s", a, b); }

static int file_exists(const char *p) { struct stat st; return stat(p, &st) == 0 && S_ISREG(st.st_mode); }

static void mkdirs(const char *path) {
    char t[PATH_MAX];
    snprintf(t, sizeof t, "%s", path);
    for (char *c = t + 1; *c; c++)
        if (*c == '/') { *c = 0; mkdir(t, 0755); *c = '/'; }
    mkdir(t, 0755);
}

/* Un archivo entero en memoria, terminado en cero. n (su tamaño) puede ser NULL. */
static uint8_t *read_all(const char *p, size_t *n) {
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

static int write_all(const char *p, const void *d, size_t n) {
    FILE *f = fopen(p, "wb");
    if (!f) return 0;
    const int ok = fwrite(d, 1, n, f) == n;
    return fclose(f) == 0 && ok;
}

/* Ejecuta argv (buscando en PATH) y espera. La salida va a la terminal. Devuelve el código de salida. */
static int run(char *const argv[]) {
    pid_t pid;
    if (posix_spawnp(&pid, argv[0], NULL, NULL, argv, environ)) return -1;
    int st;
    if (waitpid(pid, &st, 0) < 0) return -1;
    return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

/* SHA de un archivo con sha1sum o sha256sum (coreutils), en minúsculas. */
static int hash_file(const char *tool, const char *path, char *hex, size_t n) {
    int fd[2];
    if (pipe(fd)) return 0;
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_adddup2(&fa, fd[1], 1);
    posix_spawn_file_actions_addclose(&fa, fd[0]);
    char *argv[] = { (char *)tool, "-b", (char *)path, NULL };
    pid_t pid;
    const int bad = posix_spawnp(&pid, tool, &fa, NULL, argv, environ);
    posix_spawn_file_actions_destroy(&fa);
    close(fd[1]);
    size_t got = 0;
    ssize_t r;
    while (!bad && got < n - 1 && (r = read(fd[0], hex + got, n - 1 - got)) > 0) got += (size_t)r;
    close(fd[0]);
    hex[got] = 0;
    char *sp = strpbrk(hex, " \n");
    if (sp) *sp = 0;
    int st = 1;
    if (!bad) waitpid(pid, &st, 0);
    return !bad && WIFEXITED(st) && !WEXITSTATUS(st) && hex[0];
}

/* ---- descargas: curl o wget, con la huella comprobada ------------------------------------------- */

/* mode 1: un espejo, que se deja si tras 20 s va a menos de 150 KB/s (hay otro después); 2: sin barra. */
static int download(const char *url, const char *to, int mode) {
    char *curl[12] = { "curl", "-fL", "--connect-timeout", "20", mode == 2 ? "-s" : "--progress-bar", "-o", (char *)to };
    int n = 7;
    if (mode == 1) { curl[n++] = "--speed-limit"; curl[n++] = "150000"; curl[n++] = "--speed-time"; curl[n++] = "20"; }
    curl[n++] = (char *)url;
    curl[n] = NULL;
    int rc = run(curl);
    if (rc == -1) {   /* sin curl */
        char *wget[] = { "wget", "-q", "--timeout=20", "-O", (char *)to, (char *)url, mode == 2 ? NULL : "--show-progress", NULL };
        rc = run(wget);
    }
    return rc == 0;
}

/* Un .zip (solo «stored» y deflate) en dir. Sin rutas absolutas ni «..». */
static int zip_extract(const char *zip, const char *dir) {
    size_t n;
    uint8_t *z = read_all(zip, &n);
    if (!z) return 0;
#define U16(p) ((uint32_t)(p)[0] | (uint32_t)(p)[1] << 8)
#define U32(p) (U16(p) | U16((p) + 2) << 16)
    long eocd = -1;
    for (long i = (long)n - 22; i >= 0 && i >= (long)n - 22 - 65535; i--)
        if (U32(z + i) == 0x06054b50u) { eocd = i; break; }
    int ok = eocd >= 0;
    uint32_t count = ok ? U16(z + eocd + 10) : 0, cd = ok ? U32(z + eocd + 16) : 0;
    for (uint32_t k = 0; ok && k < count; k++) {
        if (cd + 46 > n || U32(z + cd) != 0x02014b50u) { ok = 0; break; }
        const uint32_t method = U16(z + cd + 10), csize = U32(z + cd + 20), usize = U32(z + cd + 24);
        const uint32_t nlen = U16(z + cd + 28), elen = U16(z + cd + 30), clen = U16(z + cd + 32);
        const uint32_t mode = U32(z + cd + 38) >> 16, loc = U32(z + cd + 42);
        char name[512], out[PATH_MAX];
        if (nlen >= sizeof name || cd + 46 + nlen > n) { ok = 0; break; }
        memcpy(name, z + cd + 46, nlen);
        name[nlen] = 0;
        cd += 46 + nlen + elen + clen;
        if (name[0] == '/' || strstr(name, "..")) { ok = 0; break; }
        join(out, dir, name);
        if (nlen && name[nlen - 1] == '/') { mkdirs(out); continue; }
        char parent[PATH_MAX];
        snprintf(parent, sizeof parent, "%s", out);
        *strrchr(parent, '/') = 0;
        mkdirs(parent);
        if (loc + 30 > n || U32(z + loc) != 0x04034b50u) { ok = 0; break; }
        const size_t data = loc + 30 + U16(z + loc + 26) + U16(z + loc + 28);
        if (data + csize > n) { ok = 0; break; }
        uint8_t *u = malloc(usize ? usize : 1);
        long got = -1;
        if (u && method == 0 && csize == usize) { memcpy(u, z + data, usize); got = usize; }
        else if (u && method == 8) got = raw_inflate(z + data, csize, u, usize);
        ok = got == (long)usize && write_all(out, u, usize);
        free(u);
        if (ok && (mode & 0111)) chmod(out, 0755);
    }
#undef U16
#undef U32
    free(z);
    return ok;
}

/* Descarga en dir/name (si no está ya con la huella correcta) desde el primero de `urls` que funcione
 * (los de antes del último son espejos) y la descomprime en dir: todo, o solo los miembros de la lista
 * (terminada en NULL) si es un .tar.xz. */
static int fetch_tool(const char *const *urls, int nurls, const char *sha256, const char *dir, const char *name, char *const *members) {
    char file[PATH_MAX], hex[129];
    mkdirs(dir);
    join(file, dir, name);
    if (!file_exists(file) || !hash_file("sha256sum", file, hex, sizeof hex) || strcmp(hex, sha256)) {
        int ok = 0;
        for (int i = 0; i < nurls && !ok; i++) {
            const int last = i == nurls - 1;
            say("  descargando %s ...", urls[i]);
            fflush(stdout);
            if (!download(urls[i], file, !last)) {
                say(last ? "ERROR: no se pudo descargar (¿hay internet? ¿curl o wget?)." : "  ese servidor falló o iba lento; se prueba con otro.");
                continue;
            }
            ok = hash_file("sha256sum", file, hex, sizeof hex) && !strcmp(hex, sha256);
            if (!ok) {
                unlink(file);
                say(last ? "ERROR: el archivo descargado no es el esperado (SHA256 distinto); no se usa." : "  ese servidor falló o iba lento; se prueba con otro.");
            }
        }
        if (!ok) return 0;
    }
    const size_t len = strlen(name);
    if (len > 4 && !strcmp(name + len - 4, ".zip")) return zip_extract(file, dir);
    char *tar[16] = { "tar", "-xJf", file, "-C", (char *)dir };
    int n = 5;
    for (; members && *members && n < 15; members++) tar[n++] = *members;
    tar[n] = NULL;
    return run(tar) == 0;
}

/* ---- paso 2: extraer la ISO (ISO9660) ------------------------------------------------------------ */

static FILE *g_iso;

static int iso_read(uint32_t lba, uint32_t bytes, void *out) {
    return fseeko(g_iso, (off_t)lba * 2048, SEEK_SET) == 0 && fread(out, 1, bytes, g_iso) == bytes;
}

static int iso_copy(uint32_t lba, uint32_t size, const char *dst) {
    FILE *o = fopen(dst, "wb");
    if (!o) return 0;
    static uint8_t buf[1 << 20];
    int ok = fseeko(g_iso, (off_t)lba * 2048, SEEK_SET) == 0;
    for (uint32_t left = size; ok && left;) {
        const size_t want = left > sizeof buf ? sizeof buf : left;
        ok = fread(buf, 1, want, g_iso) == want && fwrite(buf, 1, want, o) == want;
        left -= (uint32_t)want;
    }
    return fclose(o) == 0 && ok;
}

static int iso_walk(uint32_t lba, uint32_t size, const char *dir, int depth) {
    if (depth > 8) return 1;
    uint8_t *d = malloc(size);
    if (!d || !iso_read(lba, size, d)) { free(d); return 0; }
    mkdirs(dir);
    iso_rec r;
    char child[PATH_MAX];
    for (uint32_t pos = 0, next; pos < size; pos = next) {
        const int k = iso_record(d, size, pos, &next, &r);   /* validado: sin «..» ni «/» */
        if (k < 0) { say("ERROR: la ISO trae un nombre de archivo no válido; no se usa."); free(d); return 0; }
        if (k == 0) continue;
        join(child, dir, r.name);
        if (r.dir) { if (!iso_walk(r.lba, r.size, child, depth + 1)) { free(d); return 0; } }
        else {
            printf("  %s (%u KB)\n", child + strlen(g_root) + 1, r.size / 1024);
            if (!iso_copy(r.lba, r.size, child)) { free(d); return 0; }
        }
    }
    free(d);
    return 1;
}

static int extract_iso(const char *iso, const char *outdir) {
    g_iso = fopen(iso, "rb");
    if (!g_iso) return 0;
    uint8_t pvd[2048];
    int ok = iso_read(16, 2048, pvd) && pvd[0] == 1 && !memcmp(pvd + 1, "CD001", 5);
    if (ok) {
        uint32_t lba, size;
        memcpy(&lba, pvd + 156 + 2, 4);
        memcpy(&size, pvd + 156 + 10, 4);
        ok = iso_walk(lba, size, outdir, 0);
    }
    fclose(g_iso);
    return ok;
}

/* Un archivo suelto de la ISO (ruta con /), sin extraerla entera. */
static int iso_lookup(uint32_t lba, uint32_t size, const char *path, uint32_t *flba, uint32_t *fsize) {
    const char *slash = strchr(path, '/');
    const size_t want = slash ? (size_t)(slash - path) : strlen(path);
    uint8_t *d = malloc(size);
    if (!d || !iso_read(lba, size, d)) { free(d); return 0; }
    int ok = 0;
    iso_rec r;
    for (uint32_t pos = 0, next; pos < size; pos = next) {
        const int k = iso_record(d, size, pos, &next, &r);
        if (k < 0) break;
        if (k == 0 || strlen(r.name) != want || strncasecmp(r.name, path, want)) continue;
        if (slash && r.dir) ok = iso_lookup(r.lba, r.size, slash + 1, flba, fsize);
        else if (!slash && !r.dir) { *flba = r.lba; *fsize = r.size; ok = 1; }
        break;
    }
    free(d);
    return ok;
}

static int iso_extract_file(const char *iso, const char *path, const char *dst) {
    g_iso = fopen(iso, "rb");
    if (!g_iso) return 0;
    uint8_t pvd[2048];
    uint32_t lba, size, flba, fsize;
    int ok = iso_read(16, 2048, pvd) && pvd[0] == 1 && !memcmp(pvd + 1, "CD001", 5);
    if (ok) {
        memcpy(&lba, pvd + 156 + 2, 4);
        memcpy(&size, pvd + 156 + 10, 4);
        ok = iso_lookup(lba, size, path, &flba, &fsize) && iso_copy(flba, fsize, dst);
    }
    fclose(g_iso);
    return ok;
}

/* Una ISO traducida o modificada se prepara con ella si es este juego y su código es el japonés (ver
 * extend_iso.h). */

static int is_elf(const char *path) {
    uint8_t m[4] = { 0 };
    FILE *f = fopen(path, "rb");
    if (f) { if (fread(m, 1, 4, f) != 4) m[0] = 0; fclose(f); }
    return !memcmp(m, "\x7f" "ELF", 4);
}

static int relocate(const char *in, const char *out, int quiet) {
    size_t n;
    uint32_t total, nrel, image;
    uint8_t *d = read_all(in, &n), *o = d ? prx_relocate(d, (uint32_t)n, &total, &nrel, &image) : NULL;
    free(d);
    if (o && total >= 0x100 + CODE_SIZE && extend_undo_60fps(o + 0x100) && !quiet)
        say("  sin el parche de 60 FPS de la traducción (el port tiene el suyo)");
    const int ok = o && write_all(out, o, total);
    free(o);
    if (ok && !quiet) say("  %u reubicaciones aplicadas, imagen de %u bytes", nrel, image);
    return ok;
}

static int code_is_extend(const char *rel) {
    char tmp[PATH_MAX], hex[129];
    snprintf(tmp, sizeof tmp, "%s.code", rel);
    size_t n;
    uint8_t *d = read_all(rel, &n);
    int ok = d && n >= 0x100 + CODE_SIZE;
    if (ok) {
        extend_code_mask(d + 0x100);
        ok = write_all(tmp, d + 0x100, CODE_SIZE) && hash_file("sha256sum", tmp, hex, sizeof hex) && !strcasecmp(hex, CODE_SHA256);
    }
    free(d);
    unlink(tmp);
    return ok;
}

/* Antes de tocar game/jp: 1 es extend con el código japonés, 0 no es este juego, -1 cambia el código. */
static int modded_iso(const char *iso) {
    char dir[PATH_MAX], sfo[PATH_MAX], eb[PATH_MAX], rel[PATH_MAX];
    join(dir, g_root, "game/data");
    mkdirs(dir);
    join(sfo, dir, "PARAM.SFO.tmp");
    join(eb, dir, "EBOOT.BIN.tmp");
    join(rel, dir, "EBOOT.reloc.tmp");
    int r = 0;
    if (iso_extract_file(iso, "PSP_GAME/PARAM.SFO", sfo)) {   /* el Title ID */
        size_t n;
        uint8_t *b = read_all(sfo, &n);
        for (size_t i = 0; b && i + 9 <= n && !r; i++) r = !memcmp(b + i, "NPJH50465", 9);
        free(b);
    }
    unlink(sfo);
    /* un EBOOT cifrado va firmado por Sony: su código se comprueba después de descifrarlo */
    if (r && iso_extract_file(iso, "PSP_GAME/SYSDIR/EBOOT.BIN", eb) && is_elf(eb))
        r = relocate(eb, rel, 1) && code_is_extend(rel) ? 1 : -1;
    unlink(eb); unlink(rel);
    return r;
}

/* Preparado desde una ISO traducida, game/jp es esa traducción: su nombre queda en game/data/base.txt,
 * y los idiomas incluidos no se arman (traducen el texto japonés: saldrían a medias). */
static int translated_base(void) {
    char p[PATH_MAX];
    join(p, g_root, "game/data/base.txt");
    return file_exists(p);
}

/* ---- pasos 5 y 6: generar el C y compilarlo ------------------------------------------------------ */

/* En build/generated. Lo que sale igual que estaba conserva su fecha, así que no se compila otra vez. */
static int emit_c(void) {
    char hooks[PATH_MAX], tool[PATH_MAX], elf[PATH_MAX], out[PATH_MAX], line[256];
    join(elf, g_root, "game/jp/PSP_GAME/SYSDIR/NPJH50465_EBOOT.reloc.elf");
    join(hooks, g_root, "sdk/hooks.txt");
    join(tool, g_root, "bin/allegrexrecomp");
    join(out, g_root, "build/generated");
    mkdirs(out);
    FILE *f = fopen(hooks, "r");
    if (!f) { say("ERROR: falta sdk/hooks.txt."); return 0; }
    static char addr[1024][16];
    static char *argv[2 * 1024 + 8];
    int n = 0, h = 0;
    argv[n++] = tool; argv[n++] = "emit"; argv[n++] = elf; argv[n++] = out; argv[n++] = "divaex";
    while (fgets(line, sizeof line, f) && h < 1024) {
        char *c = strchr(line, '#');
        if (c) *c = 0;
        if (sscanf(line, " %15[0-9A-Fa-f]", addr[h]) == 1) { argv[n++] = "--hook"; argv[n++] = addr[h++]; }
    }
    fclose(f);
    argv[n] = NULL;
    return run(argv) == 0;
}

/* La biblioteca del sistema por su nombre completo (libSDL3.so.0): el .so sin número solo viene con
 * los paquetes -dev, y el juego la necesita igual para arrancar. */
static int find_lib(const char *name, char *out) {
    static const char *const DIRS[] = { "/usr/lib/x86_64-linux-gnu", "/lib/x86_64-linux-gnu", "/usr/lib64", "/lib64",
                                        "/usr/lib", "/lib", "/usr/local/lib", "/usr/local/lib64" };
    for (size_t i = 0; i < sizeof DIRS / sizeof *DIRS; i++) {
        join(out, DIRS[i], name);
        if (file_exists(out)) return 1;
    }
    return 0;
}

static int by_name(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }

/* Añade a out la huella de <dir>/<name> (64 bits: basta para notar un cambio). */
static int stamp_file(const char *dir, const char *name, char *out, size_t n) {
    char p[PATH_MAX], hex[129];
    join(p, dir, name);
    if (!hash_file("sha256sum", p, hex, sizeof hex)) return 0;
    snprintf(out + strlen(out), n - strlen(out), " %.16s", hex);
    return 1;
}

/* La de cada archivo de una carpeta del paquete (rel, bajo g_root), en orden de nombre. */
static int stamp_dir(const char *rel, char *out, size_t n) {
    char dir[PATH_MAX];
    join(dir, g_root, rel);
    static char *names[64];
    int k = 0;
    DIR *d = opendir(dir);
    if (!d) return 0;
    for (struct dirent *e; (e = readdir(d)) && k < 64;) if (e->d_name[0] != '.') names[k++] = strdup(e->d_name);
    closedir(d);
    qsort(names, (size_t)k, sizeof *names, by_name);   /* readdir no da un orden fijo */
    int ok = 1;
    for (int i = 0; i < k; i++) {
        ok = ok && stamp_file(dir, names[i], out, n);
        free(names[i]);
    }
    return ok;
}

/* Lo que decide el C generado, además del EBOOT: la lista de hooks y allegrexrecomp. */
static int emit_stamp(char *out, size_t n) {
    return stamp_file(g_root, "sdk/hooks.txt", out, n) && stamp_file(g_root, "bin/allegrexrecomp", out, n);
}

/* Lo que se enlaza (sdk/lib: el runtime, el host y SDL3), las cabeceras con que se compila el C generado y lo de
 * emit_stamp. Va en build/game/sdk.txt al enlazar; si una actualización la cambia, «play» pone el juego al día. */
static int sdk_stamp(char *out, size_t n) {
    out[0] = 0;
    return stamp_dir("sdk/lib", out, n) && stamp_dir("sdk/include/psprecomp", out, n) && emit_stamp(out, n);
}

/* 1 si las huellas `now` no son las del juego enlazado (o no hay sdk.txt: paquetes hasta 0.9). */
static int stamp_changed(const char *now) {
    char p[PATH_MAX];
    join(p, g_root, "build/game/sdk.txt");
    char *was = (char *)read_all(p, NULL);
    const int changed = !was || !strstr(was, now);
    free(was);
    return changed;
}
static int sdk_changed(void) { char now[2048]; return sdk_stamp(now, sizeof now) && stamp_changed(now); }
static int emit_changed(void) { char now[64] = ""; return emit_stamp(now, sizeof now) && stamp_changed(now); }

/* Si una actualización cambia las cabeceras del runtime (el paquete trae solo las que incluye el C generado), hay que
 * compilarlo entero otra vez: un .o hecho con otra forma de la memoria o del despachador fallaría sin avisar. Sus
 * huellas se guardan en <dir>/sdk_inc.txt antes de compilar: si se corta, la próxima vez sigue donde iba. */
static void check_headers(const char *obj, const char *dir) {
    char now[1024] = "", hex[17] = "", p[PATH_MAX], stamp[PATH_MAX];
    if (!stamp_dir("sdk/include/psprecomp", now, sizeof now)) return;
    join(stamp, dir, "sdk_inc.txt");
    char *was = (char *)read_all(stamp, NULL);
    int same = was != NULL;   /* una a una: hasta la 0.11.0 estaban las de todas las cabeceras */
    for (const char *c = now; same && *c; c += 17) { memcpy(hex, c + 1, 16); same = strstr(was, hex) != NULL; }
    free(was);
    if (same) return;
    int n = 0;
    DIR *d = opendir(obj);
    for (struct dirent *e; d && (e = readdir(d));) {
        const size_t l = strlen(e->d_name);
        if (l > 2 && !strcmp(e->d_name + l - 2, ".o")) { join(p, obj, e->d_name); n += !unlink(p); }
    }
    if (d) closedir(d);
    if (n) say("  las cabeceras del runtime cambiaron: se compila todo de nuevo (unos minutos).");
    write_all(stamp, now, strlen(now));
}

/* Compila cada .c de gen (names) a su .o en obj con Zig, en paralelo (uno por núcleo). target: la
 * plataforma (TARGET, o arm64 para Android, con pic). Un .o más nuevo que su .c se salta. */
static int compile_dir(const char *gen, const char *obj, const char *inc, const char *target, int pic, char **names, int total) {
    char zig[PATH_MAX];
    join(zig, g_root, ZIG_DIR "/zig");
    long jobs = sysconf(_SC_NPROCESSORS_ONLN);
    if (jobs < 1) jobs = 1;
    if (jobs > 16) jobs = 16;
    pid_t run_pid[16];
    int run_idx[16], nrun = 0, next = 0, done = 0, failed = -1, last_pct = -1;
    while ((next < total || nrun) && failed < 0) {
        while (nrun < jobs && next < total) {
            const int i = next++;
            char src[PATH_MAX], o[PATH_MAX];
            join(src, gen, names[i]);
            join(o, obj, names[i]);
            o[strlen(o) - 1] = 'o';
            struct stat ss, so;   /* ya compilado y más nuevo que su .c: se salta */
            if (!stat(o, &so) && !stat(src, &ss) && so.st_mtime > ss.st_mtime) { done++; continue; }
            char *argv[] = { zig, "cc", "-target", (char *)target, pic ? "-fPIC" : "-O2", "-O2", "-g0", "-w", "-std=gnu11", "-fno-sanitize=undefined",
                             "-fwrapv", "-fno-strict-aliasing", "-DNDEBUG", "-DPSPRECOMP_REAL_THREADS=1", "-DPSPRECOMP_FAST_MEMORY",
                             "-I", (char *)gen, "-I", (char *)inc, "-c", src, "-o", o, NULL };
            pid_t pid;
            if (posix_spawn(&pid, zig, NULL, NULL, argv, environ)) { say("ERROR: no se pudo ejecutar Zig."); failed = i; break; }
            run_pid[nrun] = pid; run_idx[nrun] = i; nrun++;
        }
        if (!nrun) break;
        int st;
        const pid_t pid = waitpid(-1, &st, 0);
        int k = 0;
        while (k < nrun && run_pid[k] != pid) k++;
        if (k == nrun) { if (pid < 0) failed = 0; continue; }
        if (!WIFEXITED(st) || WEXITSTATUS(st)) failed = run_idx[k];
        run_pid[k] = run_pid[nrun - 1]; run_idx[k] = run_idx[nrun - 1]; nrun--;
        done++;
        const int pct = done * 100 / total;
        if (pct / 10 != last_pct / 10) { last_pct = pct; say("  compilando... %d%% (%d de %d)", pct, done, total); fflush(stdout); }
    }
    for (int st; nrun > 0; nrun--) wait(&st);
    if (failed >= 0) { say("ERROR: falló la compilación de %s.", names[failed]); return 0; }
    return 1;
}


/* Compila cada .c de build/generated a su .o en build/obj con Zig, en paralelo (uno por núcleo), y enlaza
 * build/game/diva_extend con el runtime y el host del paquete (sdk/lib). */
static int compile_game(void) {
    char zig[PATH_MAX], gen[PATH_MAX], obj[PATH_MAX], inc[PATH_MAX], exe_dir[PATH_MAX], sdl[PATH_MAX], gl[PATH_MAX];
    join(zig, g_root, ZIG_DIR "/zig");
    join(gen, g_root, "build/generated");
    join(obj, g_root, "build/obj");
    join(inc, g_root, "sdk/include");
    join(exe_dir, g_root, "build/game");
    mkdirs(obj);
    mkdirs(exe_dir);
    check_headers(obj, exe_dir);
    /* La SDL3 del sistema si la hay; si no (SteamOS, Ubuntu 24.04, Debian 12), la del paquete, junto al
     * juego, que la encuentra por LD_LIBRARY_PATH como a FFmpeg. */
    char own_sdl[PATH_MAX];
    join(own_sdl, exe_dir, "libSDL3.so.0");
    if (find_lib("libSDL3.so.0", sdl)) unlink(own_sdl);
    else {
        size_t n;
        uint8_t *b;
        join(sdl, g_root, "sdk/lib/libSDL3.so.0");
        if (!(b = read_all(sdl, &n)) || !write_all(own_sdl, b, n)) { free(b); say("ERROR: falta SDL3 (libSDL3.so.0) en el sistema y en el paquete (sdk/lib)."); return 0; }
        free(b);
        say("  SDL3: el sistema no la trae; se usa la del paquete.");
        snprintf(sdl, PATH_MAX, "%s", own_sdl);
    }
    if (!find_lib("libGL.so.1", gl)) { say("ERROR: falta OpenGL (libGL.so.1). Instala los controladores de Mesa o los de tu tarjeta."); return 0; }

    static char *names[1024];
    int total = 0;
    DIR *d = opendir(gen);
    if (!d) { say("ERROR: no hay C generado en build/generated."); return 0; }
    for (struct dirent *e; (e = readdir(d)) && total < 1024;) {
        const size_t l = strlen(e->d_name);
        if (l > 2 && !strcmp(e->d_name + l - 2, ".c")) names[total++] = strdup(e->d_name);
    }
    closedir(d);
    qsort(names, (size_t)total, sizeof *names, by_name);

    if (!compile_dir(gen, obj, inc, TARGET, 0, names, total)) return 0;

    /* enlace */
    char host[PATH_MAX], lib[PATH_MAX], exe[PATH_MAX];
    /* el host en un solo archivo: un .o suelto de una versión anterior descomprimida debajo no se enlaza */
    join(host, g_root, "sdk/lib/libhost.a");
    join(lib, g_root, "sdk/lib/libpsprecomp.a");
    join(exe, exe_dir, "diva_extend");
    char **argv = calloc((size_t)total + 64 + 64, sizeof *argv);
    int n = 0;
    argv[n++] = zig; argv[n++] = "cc"; argv[n++] = "-target"; argv[n++] = TARGET; argv[n++] = "-O2"; argv[n++] = "-s";   /* sin símbolos: Zig los deja aunque no se pidan */
    for (int i = 0; i < total; i++) {
        char *o = malloc(PATH_MAX);
        join(o, obj, names[i]);
        o[strlen(o) - 1] = 'o';
        argv[n++] = o;
    }
    argv[n++] = host; argv[n++] = lib; argv[n++] = sdl; argv[n++] = gl;
    argv[n++] = "-lm"; argv[n++] = "-lpthread"; argv[n++] = "-ldl";
    /* la SDL3 del paquete pide glibc 2.34 y Zig enlaza contra la 2.31: lo resuelve el sistema al arrancar */
    argv[n++] = "-Wl,--allow-shlib-undefined";
    argv[n++] = "-o"; argv[n++] = exe; argv[n] = NULL;
    say("  enlazando...");
    fflush(stdout);
    pid_t pid;
    int st = 1;
    const int ok = !posix_spawn(&pid, zig, NULL, NULL, argv, environ) && waitpid(pid, &st, 0) == pid && WIFEXITED(st) && !WEXITSTATUS(st);
    if (!ok || !file_exists(exe)) return 0;
    char stamp[2048], sp[PATH_MAX];
    join(sp, exe_dir, "sdk.txt");
    if (sdk_stamp(stamp, sizeof stamp)) write_all(sp, stamp, strlen(stamp));
    return 1;
}

/* ---- Zig y prxdec -------------------------------------------------------------------------------- */

/* Zig pide a las herramientas bajar de sus espejos comunitarios (ziglang.org suele ir lento); la huella
 * SHA256 hace igual de seguro cualquiera. Hasta 4 espejos al azar y ziglang.org al final, de respaldo. */
#define ZIG_MAX_URLS 5
static int zig_urls(const char *dir, char urls[ZIG_MAX_URLS][512]) {
    char list[PATH_MAX], mirrors[32][400];
    int n = 0, k = 0;
    size_t len = 0;
    join(list, dir, "mirrors.txt");
    char *s = download(ZIG_MIRRORS_URL, list, 2) ? (char *)read_all(list, &len) : NULL;
    unlink(list);
    for (char *line = s, *end = s ? s + len : NULL; line && line < end && n < 32;) {
        char *nl = memchr(line, '\n', (size_t)(end - line));
        if (!nl) nl = end;
        const size_t l = (size_t)(nl - line) - (nl > line && nl[-1] == '\r');
        if (l > 8 && l < sizeof mirrors[0] && !strncmp(line, "https://", 8) && !memchr(line, ' ', l) && !memchr(line, '?', l) && !memchr(line, '#', l)) {
            memcpy(mirrors[n], line, l);
            mirrors[n++][l] = 0;
        }
        line = nl + 1;
    }
    free(s);
    srand((unsigned)time(NULL) ^ (unsigned)getpid());
    for (int i = n - 1; i > 0; i--) {   /* al azar, para repartir la carga entre espejos */
        const int j = rand() % (i + 1);
        char t[400]; strcpy(t, mirrors[i]); strcpy(mirrors[i], mirrors[j]); strcpy(mirrors[j], t);
    }
    for (int i = 0; i < n && k < ZIG_MAX_URLS - 1; i++) snprintf(urls[k++], 512, "%s/" ZIG_FILE "?source=divaextendrecomp", mirrors[i]);
    snprintf(urls[k++], 512, "%s", ZIG_URL);
    return k;
}

static int fetch_zig(void) {
    char zdir[PATH_MAX], zexe[PATH_MAX], zfile[PATH_MAX], zurls[ZIG_MAX_URLS][512];
    const char *zp[ZIG_MAX_URLS];
    join(zdir, g_root, "tools/zig");
    join(zexe, g_root, ZIG_DIR "/zig");
    if (file_exists(zexe)) return 1;
    say("  primera vez: el compilador Zig (57 MB) se descarga de un espejo de ziglang.org.");
    mkdirs(zdir);
    const int nz = zig_urls(zdir, zurls);
    for (int i = 0; i < nz; i++) zp[i] = zurls[i];
    if (!fetch_tool(zp, nz, ZIG_SHA256, zdir, ZIG_FILE, NULL)) return 0;
    join(zfile, zdir, ZIG_FILE);
    unlink(zfile);
    return file_exists(zexe);
}

/* ---- FFmpeg (los vídeos del juego) ----------------------------------------------------------------- */

static int ffmpeg_ready(void) {
    char p[PATH_MAX];
    for (size_t i = 0; i < FFMPEG_NLIBS; i++) {
        snprintf(p, sizeof p, "%s/build/game/%s", g_root, FFMPEG_LIBS[i][0]);
        if (!file_exists(p)) return 0;
    }
    return 1;
}

/* Las cuatro bibliotecas que usa el juego van a build/game con el nombre que abre, y la licencia a su
 * lado; el resto del .tar.xz (programas, cabeceras, 300 MB) no se extrae. El juego las encuentra por
 * LD_LIBRARY_PATH (ver play). Sin ellas el juego funciona igual, con los vídeos en negro. */
static int fetch_ffmpeg(void) {
    if (ffmpeg_ready()) return 1;
    char dir[PATH_MAX], game[PATH_MAX], a[PATH_MAX], b[PATH_MAX];
    join(dir, g_root, "tools/ffmpeg");
    join(game, g_root, "build/game");
    mkdirs(game);
    static char members[FFMPEG_NLIBS + 1][160];
    char *list[FFMPEG_NLIBS + 2];
    for (size_t i = 0; i < FFMPEG_NLIBS; i++) {
        snprintf(members[i], sizeof members[i], FFMPEG_NAME "/lib/%s", FFMPEG_LIBS[i][1]);
        list[i] = members[i];
    }
    snprintf(members[FFMPEG_NLIBS], sizeof members[FFMPEG_NLIBS], FFMPEG_NAME "/LICENSE.txt");
    list[FFMPEG_NLIBS] = members[FFMPEG_NLIBS];
    list[FFMPEG_NLIBS + 1] = NULL;
    say("  FFmpeg 8.1 para los vídeos (63 MB, LGPL) se descarga de github.com/BtbN/FFmpeg-Builds.");
    int ok = fetch_tool((const char *[]){ FFMPEG_URL }, 1, FFMPEG_SHA256, dir, FFMPEG_NAME ".tar.xz", list);
    for (size_t i = 0; ok && i < FFMPEG_NLIBS; i++) {
        snprintf(a, sizeof a, "%s/" FFMPEG_NAME "/lib/%s", dir, FFMPEG_LIBS[i][1]);
        join(b, game, FFMPEG_LIBS[i][0]);
        ok = rename(a, b) == 0;
    }
    snprintf(a, sizeof a, "%s/" FFMPEG_NAME "/LICENSE.txt", dir);
    join(b, game, "FFMPEG-LICENSE.txt");
    if (ok) rename(a, b);
    char *rm[] = { "rm", "-rf", dir, NULL };   /* el .tar.xz y lo extraído: ya no hacen falta */
    run(rm);
    if (!ok || !ffmpeg_ready()) { say("  AVISO: sin FFmpeg el juego funciona, pero los vídeos se verán en negro."); return 0; }
    return 1;
}

/* tools/pspdecrypt/prxdec: el código de pspdecrypt descargado y compilado con Zig (una sola vez). */
static int build_prxdec(char *out) {
    char dir[PATH_MAX], src[PATH_MAX], zig[PATH_MAX], main_cpp[PATH_MAX], prx[PATH_MAX];
    join(dir, g_root, "tools/pspdecrypt");
    join(out, dir, "prxdec");
    if (file_exists(out)) return 1;
    if (!fetch_tool((const char *[]){ PSPDECRYPT_URL }, 1, PSPDECRYPT_SHA256, dir, "pspdecrypt-" PSPDECRYPT_COMMIT ".zip", NULL)) return 0;
    join(src, dir, "pspdecrypt-" PSPDECRYPT_COMMIT);
    join(zig, g_root, ZIG_DIR "/zig");
    join(main_cpp, g_root, "sdk/prxdec.cpp");
    join(prx, src, "PrxDecrypter.cpp");
    static const char *const KIRK[] = { "AES.c", "SHA1.c", "amctrl.c", "bn.c", "ec.c", "kirk_engine.c" };
    char c[6][PATH_MAX], o[6][PATH_MAX];
    for (int i = 0; i < 6; i++) {
        snprintf(c[i], PATH_MAX, "%s/libkirk/%s", src, KIRK[i]);
        snprintf(o[i], PATH_MAX, "%s/%s.o", dir, KIRK[i]);
        char *argv[] = { zig, "cc", "-target", TARGET, "-O2", "-w", "-c", c[i], "-o", o[i], NULL };
        if (run(argv) != 0) { say("ERROR: no se pudo compilar pspdecrypt (%s).", KIRK[i]); return 0; }
    }
    char *argv[] = { zig, "c++", "-target", TARGET, "-O2", "-w", "-I", src, main_cpp, prx,
                     o[0], o[1], o[2], o[3], o[4], o[5], "-o", out, NULL };
    if (run(argv) != 0 || !file_exists(out)) { say("ERROR: no se pudo compilar pspdecrypt."); return 0; }
    return 1;
}

/* ---- idiomas incluidos: lang/<código>.txt, armados en game/lang/<código>/ -----------------------------
 * Lo mismo que build_lang y build_lang_cpk del launcher de Windows, con el texto de ttf.c.
 * shortcut: el orden de los pasos está repetido en launcher.c (rutas wchar_t, GDI); si cambia uno, el otro. */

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
        snprintf(p, sizeof p, "%s/fonts/%s", g_root, s->font);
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
    char desc[PATH_MAX], ov[PATH_MAX];
    snprintf(desc, sizeof desc, "%s/lang/%s_imagenes.txt", g_root, code);
    snprintf(ov, sizeof ov, "%s" OVERLAY_EXT, out);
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
    FILE *of = fopen(ov, "wb");
    ok = of && cpk_write_overlay(f, &c, nrep, name, png, png_n, of);
    if (of && fclose(of)) ok = 0;
    if (!ok) say("ERROR: no se pudo escribir %s.", ov);
done:
    cpk_close(&c);
    if (f) fclose(f);
    for (int i = 0; i < nrep; i++) free(png[i]);
    if (!ok) unlink(ov);   /* queda el japonés tal cual */
    return ok;
}

/* Si dos archivos tienen los mismos bytes (o son el mismo, enlazados). */
static int same_bytes(const char *a, const char *b) {
    struct stat sa, sb;
    if (stat(a, &sa) || stat(b, &sb) || sa.st_size != sb.st_size) return 0;
    if (sa.st_dev == sb.st_dev && sa.st_ino == sb.st_ino) return 2;
    FILE *fa = fopen(a, "rb"), *fb = fopen(b, "rb");
    int same = fa && fb;
    static uint8_t ba[1 << 16], bb[1 << 16];
    for (size_t n; same && (n = fread(ba, 1, sizeof ba, fa));) same = fread(bb, 1, n, fb) == n && !memcmp(ba, bb, n);
    if (fa) fclose(fa);
    if (fb) fclose(fb);
    return same;
}

/* Hasta la 0.10.2 el disco de cada idioma tenía todo game/jp en enlaces duros (o copiado si el disco no
 * los admite): ahora el juego lee game/jp debajo (src/host/main.c). Borra de `to` lo que sea igual a su
 * archivo de `from` y las carpetas que queden vacías; lo traducido se queda. */
static int prune_tree(const char *from, const char *to, unsigned long long *freed) {
    DIR *d = opendir(from);
    if (!d) return 0;
    int n = 0;
    for (struct dirent *e; (e = readdir(d));) {
        if (e->d_name[0] == '.') continue;
        char a[PATH_MAX], b[PATH_MAX];
        struct stat st;
        join(a, from, e->d_name);
        join(b, to, e->d_name);
        if (stat(a, &st)) continue;
        if (S_ISDIR(st.st_mode)) { n += prune_tree(a, b, freed); rmdir(b); continue; }
        const int same = file_exists(b) ? same_bytes(a, b) : 0;
        if (same && !unlink(b)) { n++; if (same == 1) *freed += (unsigned long long)st.st_size; }
    }
    closedir(d);
    return n;
}

/* La limpieza de prune_tree en todos los idiomas de game/lang. Rápida si ya no queda nada. */
static void prune_langs(void) {
    char jp[PATH_MAX], langs[PATH_MAX];
    join(jp, g_root, "game/jp");
    join(langs, g_root, "game/lang");
    DIR *d = opendir(langs);
    for (struct dirent *e; d && (e = readdir(d));) {
        if (e->d_name[0] == '.') continue;
        char disc[PATH_MAX];
        unsigned long long freed = 0;
        snprintf(disc, sizeof disc, "%s/%s/disc", langs, e->d_name);
        const int n = prune_tree(jp, disc, &freed);
        if (n) say("  idioma %s: %d archivos del juego ya no se duplican (%llu MB liberados).", e->d_name, n, freed >> 20);
    }
    if (d) closedir(d);
}

/* Una copia de game/jp en otra carpeta: enlaces duros, o copias si es otro disco (export). 0 al primer archivo que
 * no se pueda copiar. */
static int link_tree(const char *from, const char *to) {
    DIR *d = opendir(from);
    if (!d) return 0;
    mkdirs(to);
    int ok = 1;
    for (struct dirent *e; ok && (e = readdir(d));) {
        if (e->d_name[0] == '.') continue;
        char a[PATH_MAX], b[PATH_MAX];
        struct stat sa = { 0 }, sb;
        join(a, from, e->d_name);
        join(b, to, e->d_name);
        stat(a, &sa);
        if (S_ISDIR(sa.st_mode)) { ok = link_tree(a, b); continue; }
        if (!stat(b, &sb) && sb.st_size == sa.st_size && sb.st_mtime >= sa.st_mtime) continue;   /* ya estaba, entero y al día */
        unlink(b);
        if (!link(a, b)) continue;
        size_t n;
        uint8_t *data = read_all(a, &n);
        ok = data && write_all(b, data, n);
        free(data);
        if (!ok) { unlink(b); say("ERROR: no se pudo copiar %s.", b); }
    }
    closedir(d);
    return ok;
}

static time_t mtime(const char *p) { struct stat st; return stat(p, &st) ? 0 : st.st_mtime; }

/* La línea de lang.ini que dice qué divaex armó el idioma: su fecha. Se mira que sea la misma y no cuál es
 * mayor: al descomprimir una actualización conserva la del paquete, que puede ser anterior a la del idioma. */
static void divaex_id(char *out, size_t n) {
    char p[PATH_MAX];
    join(p, g_root, "divaex");
    snprintf(out, n, "# %llx\n", (unsigned long long)mtime(p));
}

/* Arma game/lang/<código>/: el EBOOT japonés con las frases traducidas, el disco y lang.ini. */
static int build_lang(const char *code) {
    char table_path[PATH_MAX], letters_path[PATH_MAX], jp_elf[PATH_MAX], dir[PATH_MAX], elf[PATH_MAX], disc[PATH_MAX], jp[PATH_MAX], ini[PATH_MAX];
    snprintf(table_path, sizeof table_path, "%s/lang/%s.txt", g_root, code);
    join(letters_path, g_root, "lang/letras.txt");
    join(jp_elf, g_root, "game/jp/PSP_GAME/SYSDIR/NPJH50465_EBOOT.reloc.elf");
    snprintf(dir, sizeof dir, "%s/game/lang/%s", g_root, code);
    join(elf, dir, "eboot.reloc.elf");
    join(disc, dir, "disc");
    join(jp, g_root, "game/jp");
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
    if (!write_all(elf, img, elf_size)) { say("ERROR: no se pudo escribir %s.", elf); goto done; }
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
    FILE *f = fopen(ini, "wb");
    if (f) {
        char id[32];
        divaex_id(id, sizeof id);
        fprintf(f, "# Generado por divaex desde lang/%s.txt. Se rehace al cambiar la traducción.\nnombre = %s\n%s", code, name_u8[0] ? name_u8 : "?", fonts ? id : "");   /* sin id, lang_stale lo rehace */
        fclose(f);
    }
    say("Idioma %s: %d frases traducidas.", code, n);
    ok = 1;
done:
    free(table); free(letters_text); free(img);
    return ok;
}

/* Si un idioma incluido no está armado, algo de lo que sale es más nuevo (sus tablas, letras.txt o la
 * fuente) o lo armó otro divaex (que puede componer distinto tras una actualización). */
static int lang_stale(const char *code) {
    char p[PATH_MAX];
    snprintf(p, sizeof p, "%s/game/lang/%s/lang.ini", g_root, code);
    const time_t built = mtime(p);
    if (!built) return 1;
    static const char *const DEPS[] = { "lang/%s.txt", "lang/%s_imagenes.txt", "lang/letras.txt", "fonts/MPLUSRounded1c-Bold.ttf" };
    for (size_t i = 0; i < sizeof DEPS / sizeof *DEPS; i++) {
        char rel[128];
        snprintf(rel, sizeof rel, DEPS[i], code);
        join(p, g_root, rel);
        if (mtime(p) > built) return 1;
    }
    char id[32], line[256];
    divaex_id(id, sizeof id);
    snprintf(p, sizeof p, "%s/game/lang/%s/lang.ini", g_root, code);
    FILE *f = fopen(p, "rb");
    int same = 0;
    while (f && fgets(line, sizeof line, f)) same |= !strcmp(line, id);
    if (f) fclose(f);
    return !same;
}

/* Arma los idiomas incluidos (todos, o solo los desactualizados). Devuelve cuántos armó. */
static int build_builtin_langs(int only_stale) {
    char dir[PATH_MAX];
    join(dir, g_root, "lang");
    prune_langs();
    DIR *d = opendir(dir);
    int n = 0;
    for (struct dirent *e; d && (e = readdir(d));) {
        char code[64];
        const size_t l = strlen(e->d_name);
        if (l < 5 || l - 4 >= sizeof code || strcmp(e->d_name + l - 4, ".txt")) continue;
        memcpy(code, e->d_name, l - 4);
        code[l - 4] = 0;
        if (!strcmp(code, "letras") || strchr(code, '_')) continue;   /* letras.txt y <código>_imagenes.txt */
        if (translated_base()) {
            char out[PATH_MAX];
            snprintf(out, sizeof out, "%s/game/lang/%s", g_root, code);
            char *rm[] = { "rm", "-rf", out, NULL };
            run(rm);
            continue;
        }
        if (only_stale && !lang_stale(code)) continue;
        say("  idioma %s...", code);
        n += build_lang(code);
    }
    if (d) closedir(d);
    return n;
}

/* ---- preparar --------------------------------------------------------------------------------------- */

static int prepare(const char *iso) {
    char jp[PATH_MAX], sysdir[PATH_MAX], eboot[PATH_MAX], dec[PATH_MAX], rel[PATH_MAX], tool[PATH_MAX], hex[129];
    join(jp, g_root, "game/jp");
    join(sysdir, jp, "PSP_GAME/SYSDIR");
    join(eboot, sysdir, "EBOOT.BIN");
    join(dec, sysdir, "NPJH50465_EBOOT.BIN");
    join(rel, sysdir, "NPJH50465_EBOOT.reloc.elf");

    say("[1/6] Verificando la ISO (SHA1)...");
    fflush(stdout);
    if (!hash_file("sha1sum", iso, hex, sizeof hex)) { say("ERROR: no se pudo leer la ISO."); return 0; }
    const int known = extend_known_sha1(hex);
    const int modded = known ? 0 : modded_iso(iso);
    if (!known && modded <= 0) {
        say("ERROR: esta ISO no es NPJH50465 v1.01 (SHA1 %s). El port solo admite esa versión.", hex);
        if (modded < 0)
            say("  Es una ISO modificada que cambia el código del juego: prepara con la japonesa original.");
        return 0;
    }
    say(modded ? "  ISO traducida o modificada: se prepara con ella." : "  ISO correcta (NPJH50465 v1.01).");

    say("[2/6] Extrayendo la ISO en game/jp...");
    if (!extract_iso(iso, jp)) { say("ERROR: falló la extracción."); return 0; }
    {
        char data[PATH_MAX], base[PATH_MAX];
        join(data, g_root, "game/data");
        mkdirs(data);
        join(base, data, "base.txt");
        unlink(base);
        if (modded) {   /* el nombre del archivo, sin la extensión */
            const char *nm = strrchr(iso, '/');
            char name[256];
            snprintf(name, sizeof name, "%s", nm ? nm + 1 : iso);
            char *dot = strrchr(name, '.');
            if (dot) *dot = 0;
            write_all(base, name, strlen(name));
        }
    }

    say("[3/6] Descifrando el EBOOT...");
    if (is_elf(eboot)) {   /* las traducciones de fans lo traen ya descifrado */
        size_t n;
        uint8_t *d = read_all(eboot, &n);
        const int ok = d && write_all(dec, d, n);
        free(d);
        if (!ok) { say("ERROR: no se pudo descifrar el EBOOT."); return 0; }
    } else {
        if (!fetch_zig() || !build_prxdec(tool)) return 0;
        char *dargv[] = { tool, eboot, dec, NULL };
        if (run(dargv) != 0 || !file_exists(dec)) { say("ERROR: no se pudo descifrar el EBOOT."); return 0; }
    }

    say("[4/6] Reubicando el EBOOT en 0x08804000...");
    if (!relocate(dec, rel, 0)) { say("ERROR: falló la reubicación."); return 0; }
    if (modded && !code_is_extend(rel)) {
        unlink(rel);   /* game/jp ya es el de esta ISO: sin su EBOOT reubicado, play no arranca el juego anterior con él */
        say("ERROR: esta ISO cambia el código del juego.");
        say("  Vuelve a preparar con la ISO japonesa original.");
        return 0;
    }

    say("[5/6] Generando el C del juego...");
    fflush(stdout);
    char gen[PATH_MAX];
    join(gen, g_root, "build/generated");
    char *rm[] = { "rm", "-rf", gen, NULL };   /* desde cero: se compila todo, por si un .o quedó dañado */
    if (run(rm)) { say("ERROR: no se pudo vaciar build/generated."); return 0; }
    if (!emit_c()) { say("ERROR: falló la generación de C."); return 0; }

    say("[6/6] Compilando el port (varios minutos la primera vez)...");
    if (!fetch_zig() || !compile_game()) { say("ERROR: falló la compilación."); return 0; }   /* con un EBOOT ya descifrado, Zig no se bajó en el paso 3 */
    fetch_ffmpeg();

    say("Idiomas incluidos (español, inglés y portugués)...");
    build_builtin_langs(0);
    char data[PATH_MAX];
    join(data, g_root, "game/data");
    mkdirs(data);
    settings_load(data);
    if (modded) { if (g_settings.lang[0]) { g_settings.lang[0] = 0; settings_save(data); } }   /* el de la ISO */
    else if (!g_settings.lang[0]) {   /* la primera vez, el idioma del sistema (el japonés sigue con «divaex lang ja») */
        const char *l = sys_lang();
        if (strcmp(l, "ja")) {
            snprintf(g_settings.lang, sizeof g_settings.lang, "%s", l);
            settings_save(data);
        }
    }
    say("Listo: el juego está preparado. Ábrelo con «divaex play» (idioma: «divaex lang es-MX|en|pt-BR|ja»).");
    return 1;
}

/* ---- jugar -------------------------------------------------------------------------------------- */

static int play(void) {
    char exe[PATH_MAX], cwd[PATH_MAX], logp[PATH_MAX], elf[PATH_MAX], disc[PATH_MAX], data[PATH_MAX];
    join(exe, g_root, "build/game/diva_extend");
    join(cwd, g_root, "build/game");
    join(logp, cwd, "run.txt");
    join(elf, g_root, "game/jp/PSP_GAME/SYSDIR/NPJH50465_EBOOT.reloc.elf");
    join(disc, g_root, "game/jp");
    join(data, g_root, "game/data");
    if (!file_exists(exe) || !file_exists(elf)) { say("El juego no está preparado: «divaex prepare <iso>»."); return 1; }
    mkdirs(data);
    settings_load(data);
    if (sdk_changed()) {   /* una actualización trajo otro runtime, otros hooks u otra receta de enlace */
        say("Actualizando el juego al runtime nuevo (unos segundos)...");
        if (!fetch_zig() || (emit_changed() && !emit_c()) || !compile_game()) { say("ERROR: no se pudo volver a enlazar; prueba «divaex prepare <iso>»."); return 1; }
    }
    /* preparado con una versión que aún no lo bajaba.
     * shortcut: sin internet lo reintenta en cada arranque (unos segundos); recordar el fallo si molesta. */
    if (!ffmpeg_ready()) fetch_ffmpeg();
    build_builtin_langs(1);   /* un idioma incluido que falte o haya cambiado (actualización): ~1 s */
    if (g_settings.lang[0]) {   /* traducción instalada: su EBOOT (textos) y su disco */
        char dir[PATH_MAX], lelf[PATH_MAX], ldisc[PATH_MAX];
        snprintf(dir, sizeof dir, "%s/game/lang/%s", g_root, g_settings.lang);
        join(lelf, dir, "eboot.reloc.elf");
        join(ldisc, dir, "disc");
        if (file_exists(lelf)) { strcpy(elf, lelf); strcpy(disc, ldisc); }
    }
    pid_t pid = fork();
    if (pid < 0) return 1;
    if (pid == 0) {
        const int fd = open(logp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (fd >= 0) { dup2(fd, 1); dup2(fd, 2); close(fd); }
        if (chdir(cwd)) _exit(127);
        /* El FFmpeg de junto al juego antes que el del sistema, también para lo que pide libavcodec al
         * abrirse (un RUNPATH del ejecutable no llega a las dependencias de lo abierto con dlopen). */
        const char *old = getenv("LD_LIBRARY_PATH");
        char lp[PATH_MAX * 2];
        snprintf(lp, sizeof lp, "%s%s%s", cwd, old && *old ? ":" : "", old && *old ? old : "");
        setenv("LD_LIBRARY_PATH", lp, 1);
        execl(exe, exe, elf, disc, data, (char *)NULL);
        _exit(127);
    }
    say("¡A cantar! El juego está en marcha (su registro: build/game/run.txt).\n"
        "La versión de Linux sigue en desarrollo: si algo falla (o todo va bien), abre un issue en\n"
        "https://github.com/abdiCobos/DivaExtendRecomp/issues con ese registro, tu distribución y\n"
        "tu gráfica. Detalles en LEEME.txt.");
    int st;
    waitpid(pid, &st, 0);
    return WIFEXITED(st) ? WEXITSTATUS(st) : 1;
}

/* ---- main -------------------------------------------------------------------------------------- */

#ifndef DIVAEX_VERSION
#define DIVAEX_VERSION "dev"   /* el paquete la pasa al compilar (CMakeLists.txt) */
#endif

/* ---- exportar para Android ---------------------------------------------- */

/* Lo mismo que diva_launcher.exe --export-android (ver allí y docs/android.md): el C del juego para arm64
 * en lib/libdivagame.so, que pide libdivart.so (el runtime de la APK), y game/jp, los idiomas y las partidas. */
static int export_android(const char *dest) {
    char zig[PATH_MAX], gen[PATH_MAX], obj[PATH_MAX], inc[PATH_MAX], p[PATH_MAX], q[PATH_MAX];
    join(zig, g_root, ZIG_DIR "/zig");
    join(gen, g_root, "build/generated");
    join(obj, g_root, "build/obj-android");
    join(inc, g_root, "sdk/include");
    join(p, g_root, "build/game/diva_extend");
    join(q, g_root, "game/jp/PSP_GAME/SYSDIR/NPJH50465_EBOOT.reloc.elf");
    if (!file_exists(p) || !file_exists(q)) { say("ERROR: primero prepara el juego (divaex prepare <ISO>)."); return 0; }
    mkdirs(obj);

    if (emit_changed() && !emit_c()) { say("ERROR: falló la generación de C."); return 0; }   /* actualizado y aún sin jugar */
    check_headers(obj, obj);

    static char *names[1024];
    int total = 0;
    DIR *d = opendir(gen);
    if (!d) { say("ERROR: no hay C generado en build/generated."); return 0; }
    for (struct dirent *e; (e = readdir(d)) && total < 1024;) {
        const size_t l = strlen(e->d_name);
        if (l > 2 && !strcmp(e->d_name + l - 2, ".c")) names[total++] = strdup(e->d_name);
    }
    closedir(d);
    qsort(names, (size_t)total, sizeof *names, by_name);

    say("Compilando el juego para Android (arm64): unos minutos la primera vez...");
    /* glibc o bionic da igual: el C del juego no llama a la biblioteca de C */
    if (!compile_dir(gen, obj, inc, "aarch64-linux-gnu.2.31", 1, names, total)) return 0;

    /* el runtime de la APK, vacío: solo para que libdivagame.so lo pida (DT_NEEDED) */
    char stub_c[PATH_MAX], stub[PATH_MAX], lib_dir[PATH_MAX], so[PATH_MAX];
    join(stub_c, obj, "divart_stub.c");
    join(stub, obj, "libdivart.so");
    static const char stub_src[] = "/* vacío: ver export_android */\n";
    if (!write_all(stub_c, stub_src, strlen(stub_src))) return 0;
    char *sv[] = { zig, "cc", "-target", "aarch64-linux-android", "-shared", "-nostdlib", "-Wl,-soname,libdivart.so", stub_c, "-o", stub, NULL };
    if (run(sv)) { say("ERROR: no se pudo crear libdivart.so."); return 0; }

    join(lib_dir, dest, "lib");
    mkdirs(lib_dir);
    join(so, lib_dir, "libdivagame.so");
    char **argv = calloc((size_t)total + 32, sizeof *argv);
    int n = 0;
    argv[n++] = zig; argv[n++] = "cc"; argv[n++] = "-target"; argv[n++] = "aarch64-linux-android";
    argv[n++] = "-shared"; argv[n++] = "-nostdlib"; argv[n++] = "-s"; argv[n++] = "-Wl,-z,undefs"; argv[n++] = "-Wl,-soname,libdivagame.so";
    for (int i = 0; i < total; i++) {
        char *o = malloc(PATH_MAX);
        join(o, obj, names[i]);
        o[strlen(o) - 1] = 'o';
        argv[n++] = o;
    }
    argv[n++] = "-Wl,--no-as-needed"; argv[n++] = stub;
    argv[n++] = "-o"; argv[n++] = so; argv[n] = NULL;
    say("  enlazando libdivagame.so...");
    if (run(argv) || !file_exists(so)) { say("ERROR: falló el enlace de libdivagame.so."); return 0; }

    say("  copiando los datos del juego (1,7 GB si es otro disco)...");
    char to[PATH_MAX];
    join(p, g_root, "game/jp"); join(to, dest, "game/jp");
    if (!link_tree(p, to)) return 0;
    /* los idiomas incluidos (lang/<código>.txt, ~20 MB) y, de los de fans (~500 MB), solo el elegido */
    build_builtin_langs(1);   /* tras una actualización, sin haber jugado antes, seguirían los viejos */
    join(p, g_root, "game/data"); settings_load(p);
    join(p, g_root, "game/lang");
    DIR *ld = opendir(p);
    int ok = 1;
    for (struct dirent *e; ok && ld && (e = readdir(ld));) {
        char txt[PATH_MAX], from[PATH_MAX];
        if (e->d_name[0] == '.') continue;
        snprintf(txt, sizeof txt, "%s/lang/%s.txt", g_root, e->d_name);
        if (!file_exists(txt) && strcmp(e->d_name, g_settings.lang)) { say("  sin el idioma de fans %s", e->d_name); continue; }
        snprintf(from, sizeof from, "%s/game/lang/%s", g_root, e->d_name);
        snprintf(to, sizeof to, "%s/game/lang/%s", dest, e->d_name);
        ok = link_tree(from, to);
    }
    if (ld) closedir(ld);
    if (!ok) return 0;
    /* las partidas: copias, no enlaces, para no compartirlas con las del PC */
    join(p, g_root, "game/data"); join(to, dest, "game/data");
    char *cp[] = { "cp", "-r", "-T", p, to, NULL };
    mkdirs(to);
    if (run(cp)) { say("  (no se pudieron copiar las partidas)"); return 0; }

    join(p, dest, "android.txt");
    FILE *t = fopen(p, "wb");
    if (t) {
        fprintf(t, T("DivaExtendRecomp %s para Android (arm64)\n"
                     "Copia esta carpeta entera al teléfono y elígela en la app.\n"
                     "Contiene tu copia del juego: no la compartas.\n"), DIVAEX_VERSION);
        fclose(t);
    }
    say("Listo: %s", dest);
    return 1;
}

int main(int argc, char **argv) {
    settings_text = T;
    const ssize_t l = readlink("/proc/self/exe", g_root, sizeof g_root - 1);
    if (l <= 0) return 1;
    g_root[l] = 0;
    *strrchr(g_root, '/') = 0;
    char lib[PATH_MAX];
    join(lib, g_root, "sdk/lib/libpsprecomp.a");
    if (!file_exists(lib)) { fprintf(stderr, "%s\n", T("divaex: falta sdk/ junto al programa (¿paquete incompleto?).")); return 1; }
    setvbuf(stdout, NULL, _IOLBF, 0);
    if (argc == 3 && !strcmp(argv[1], "prepare")) return prepare(argv[2]) ? 0 : 1;
    if (argc == 1 || (argc == 2 && !strcmp(argv[1], "play"))) return play();
    if (argc == 3 && !strcmp(argv[1], "export-android")) return export_android(argv[2]) ? 0 : 1;
    if (argc == 3 && !strcmp(argv[1], "lang")) {   /* el idioma del juego, en settings.ini */
        char data[PATH_MAX], tab[PATH_MAX];
        join(data, g_root, "game/data");
        snprintf(tab, sizeof tab, "%s/lang/%s.txt", g_root, argv[2]);
        const int ja = !strcmp(argv[2], "ja");
        if (!ja && (strchr(argv[2], '/') || strchr(argv[2], '_') || !file_exists(tab))) { fprintf(stderr, T("divaex: no hay lang/%s.txt.\n"), argv[2]); return 1; }
        mkdirs(data);
        settings_load(data);
        snprintf(g_settings.lang, sizeof g_settings.lang, "%s", ja ? "" : argv[2]);
        settings_save(data);
        say("Idioma: %s.", ja ? T("japonés (original)") : argv[2]);
        return 0;
    }
    if (argc == 3 && !strcmp(argv[1], "graphics")) {   /* el motor gráfico, en settings.ini */
        const int r = settings_renderer(argv[2]);
        if (r == DIVAEX_D3D11 || (r == DIVAEX_GL && strcmp(argv[2], "gl"))) { fprintf(stderr, T("divaex: no hay gráficos «%s» (gl, vulkan o software).\n"), argv[2]); return 1; }
        char data[PATH_MAX];
        join(data, g_root, "game/data");
        mkdirs(data);
        settings_load(data);
        g_settings.renderer = r;
        settings_save(data);
        const char *name = r == DIVAEX_VULKAN ? "Vulkan (beta)" : r == DIVAEX_SOFTWARE ? T("Software (sin GPU)") : "OpenGL 3.3";
        say("Gráficos: %s.", name);
        return 0;
    }
    fprintf(stderr, T("Uso:\n  %s prepare <ISO de NPJH50465 v1.01>\n  %s play\n  %s lang es-MX|en|pt-BR|ja\n  %s graphics gl|vulkan|software\n  %s export-android <carpeta>\n"), argv[0], argv[0], argv[0], argv[0], argv[0]);
    return 2;
}
