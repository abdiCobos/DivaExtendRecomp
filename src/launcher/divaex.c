/* divaex: preparar y jugar en Linux desde la terminal (Fase F4).
 *
 *   divaex prepare <iso>   verifica la ISO, la extrae, descifra y reubica el EBOOT, genera el C y lo
 *                          compila (pspdecrypt y Zig se descargan la primera vez, como en Windows)
 *   divaex play            abre el juego (también sin argumentos, si ya está preparado)
 *
 * Es el mismo flujo que «Preparar juego» y «Jugar» del launcher de Windows, con rutas UTF-8 y POSIX.
 * La carpeta es la del paquete: bin/allegrexrecomp, sdk/ (runtime y host ya compilados), lang/...
 * Usa sha256sum, sha1sum, curl (o wget) y tar (para el .tar.xz de Zig), que trae cualquier distribución. */
#define _GNU_SOURCE
#include <dirent.h>
#include <limits.h>
#include <spawn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <unistd.h>

#include "../host/settings.h"   /* el idioma elegido: lo lee el juego del mismo settings.ini */
#include "../lang/png.h"        /* raw_inflate, para el .zip de pspdecrypt */
#include "prxreloc.h"

extern char **environ;

#define EXPECTED_SHA1 "1549099b9c2254088b87853b8554afa840949d9f"
/* pspdecrypt (GPL-3, lleva las claves de PSP) en código fuente: su binario de Linux pide OpenSSL 1.1,
 * que las distribuciones actuales ya no traen. Se compila aquí, con Zig, solo lo que descifra un PRX
 * (PrxDecrypter y libkirk) y nuestro sdk/prxdec.cpp, igual que el prxdec del equipo de desarrollo. */
#define PSPDECRYPT_COMMIT "c156627db7634d395c380c0a9589130f603307fc"
#define PSPDECRYPT_URL "https://github.com/John-K/pspdecrypt/archive/" PSPDECRYPT_COMMIT ".zip"
#define PSPDECRYPT_SHA256 "0d01400abf40260a12c41cfb201ca0d326767f5b5c9374c5fbeb0504fd6a6db2"
#define ZIG_URL "https://ziglang.org/download/0.17.1/zig-x86_64-linux-0.17.1.tar.xz"
#define ZIG_SHA256 "3581863e3cbcfd0fce0efc682ce7e9e93da96668a977791d356a26d2a7e9b17a"
#define ZIG_DIR "tools/zig/zig-x86_64-linux-0.17.1"
/* El mismo destino con el que se compilan el runtime y el host del paquete (cmake/zig-linux.cmake). */
#define TARGET "x86_64-linux-gnu.2.31"

static char g_root[PATH_MAX];

/* ---- utilidades ------------------------------------------------------------------------------ */

static void join(char *out, const char *a, const char *b) { snprintf(out, PATH_MAX, "%s/%s", a, b); }

static int file_exists(const char *p) { struct stat st; return stat(p, &st) == 0 && S_ISREG(st.st_mode); }

static void mkdirs(const char *path) {
    char t[PATH_MAX];
    snprintf(t, sizeof t, "%s", path);
    for (char *c = t + 1; *c; c++)
        if (*c == '/') { *c = 0; mkdir(t, 0755); *c = '/'; }
    mkdir(t, 0755);
}

static uint8_t *read_all(const char *p, size_t *n) {
    FILE *f = fopen(p, "rb");
    if (!f) return NULL;
    fseeko(f, 0, SEEK_END);
    const off_t size = ftello(f);
    fseeko(f, 0, SEEK_SET);
    uint8_t *b = malloc(size > 0 ? (size_t)size : 1);
    if (b && fread(b, 1, (size_t)size, f) != (size_t)size) { free(b); b = NULL; }
    fclose(f);
    *n = (size_t)size;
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

static int download(const char *url, const char *to) {
    char *curl[] = { "curl", "-fL", "--progress-bar", "-o", (char *)to, (char *)url, NULL };
    int rc = run(curl);
    if (rc == -1) {   /* sin curl */
        char *wget[] = { "wget", "-q", "--show-progress", "-O", (char *)to, (char *)url, NULL };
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

/* Descarga url en dir/name (si no está ya con la huella correcta) y la descomprime en dir. */
static int fetch_tool(const char *url, const char *sha256, const char *dir, const char *name) {
    char file[PATH_MAX], hex[129];
    mkdirs(dir);
    join(file, dir, name);
    if (!file_exists(file) || !hash_file("sha256sum", file, hex, sizeof hex) || strcmp(hex, sha256)) {
        printf("  descargando %s ...\n", url);
        fflush(stdout);
        if (!download(url, file)) { printf("ERROR: no se pudo descargar (¿hay internet? ¿curl o wget?).\n"); return 0; }
        if (!hash_file("sha256sum", file, hex, sizeof hex) || strcmp(hex, sha256)) {
            printf("ERROR: el archivo descargado no es el esperado (SHA256 distinto); no se usa.\n");
            unlink(file);
            return 0;
        }
    }
    const size_t len = strlen(name);
    if (len > 4 && !strcmp(name + len - 4, ".zip")) return zip_extract(file, dir);
    char *tar[] = { "tar", "-xJf", file, "-C", (char *)dir, NULL };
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
    for (uint32_t pos = 0; pos < size;) {
        const uint8_t len = d[pos];
        if (!len) { pos = (pos / 2048 + 1) * 2048; continue; }   /* relleno hasta el siguiente sector */
        uint32_t elba, esize;
        memcpy(&elba, d + pos + 2, 4);
        memcpy(&esize, d + pos + 10, 4);
        const uint8_t flags = d[pos + 25], nlen = d[pos + 32];
        const char *name = (const char *)(d + pos + 33);
        if (!(nlen == 1 && (name[0] == 0 || name[0] == 1))) {
            char nm[256], child[PATH_MAX];
            int k = 0;
            for (int i = 0; i < nlen && name[i] != ';'; i++) nm[k++] = name[i];
            nm[k] = 0;
            if (!k || strchr(nm, '/') || !strcmp(nm, "..") || !strcmp(nm, ".")) { free(d); return 0; }
            join(child, dir, nm);
            if (flags & 2) { if (!iso_walk(elba, esize, child, depth + 1)) { free(d); return 0; } }
            else {
                printf("  %s (%u KB)\n", child + strlen(g_root) + 1, esize / 1024);
                if (!iso_copy(elba, esize, child)) { free(d); return 0; }
            }
        }
        pos += len;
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

/* ---- pasos 5 y 6: generar el C y compilarlo ------------------------------------------------------ */

static int emit_c(const char *elf) {
    char hooks[PATH_MAX], tool[PATH_MAX], out[PATH_MAX], line[256];
    join(hooks, g_root, "sdk/hooks.txt");
    join(tool, g_root, "bin/allegrexrecomp");
    join(out, g_root, "build/generated");
    mkdirs(out);
    FILE *f = fopen(hooks, "r");
    if (!f) { printf("ERROR: falta sdk/hooks.txt.\n"); return 0; }
    static char addr[1024][16];
    static char *argv[2 * 1024 + 8];
    int n = 0, h = 0;
    argv[n++] = tool; argv[n++] = "emit"; argv[n++] = (char *)elf; argv[n++] = out; argv[n++] = "divaex";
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

/* Compila cada .c de build/generated a su .o en build/obj con Zig, en paralelo (uno por núcleo), y enlaza
 * build/game/diva_extend con el runtime y los objetos del host del paquete. */
static int compile_game(void) {
    char zig[PATH_MAX], gen[PATH_MAX], obj[PATH_MAX], inc[PATH_MAX], exe_dir[PATH_MAX], sdl[PATH_MAX], gl[PATH_MAX];
    join(zig, g_root, ZIG_DIR "/zig");
    join(gen, g_root, "build/generated");
    join(obj, g_root, "build/obj");
    join(inc, g_root, "sdk/include");
    join(exe_dir, g_root, "build/game");
    mkdirs(obj);
    mkdirs(exe_dir);
    if (!find_lib("libSDL3.so.0", sdl)) { printf("ERROR: falta SDL3 (libSDL3.so.0). Instálala: «sudo apt install libsdl3-0», «sudo pacman -S sdl3»...\n"); return 0; }
    if (!find_lib("libGL.so.1", gl)) { printf("ERROR: falta OpenGL (libGL.so.1). Instala los controladores de Mesa o los de tu tarjeta.\n"); return 0; }

    static char *names[1024];
    int total = 0;
    DIR *d = opendir(gen);
    if (!d) { printf("ERROR: no hay C generado en build/generated.\n"); return 0; }
    for (struct dirent *e; (e = readdir(d)) && total < 1024;) {
        const size_t l = strlen(e->d_name);
        if (l > 2 && !strcmp(e->d_name + l - 2, ".c")) names[total++] = strdup(e->d_name);
    }
    closedir(d);
    qsort(names, (size_t)total, sizeof *names, by_name);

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
            char *argv[] = { zig, "cc", "-target", TARGET, "-mcpu=native", "-O2", "-g0", "-w", "-std=gnu11", "-fno-sanitize=undefined",
                             "-fwrapv", "-fno-strict-aliasing", "-DNDEBUG", "-DPSPRECOMP_REAL_THREADS=1", "-DPSPRECOMP_FAST_MEMORY",
                             "-I", gen, "-I", inc, "-c", src, "-o", o, NULL };
            pid_t pid;
            if (posix_spawn(&pid, zig, NULL, NULL, argv, environ)) { printf("ERROR: no se pudo ejecutar Zig.\n"); failed = i; break; }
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
        if (pct / 10 != last_pct / 10) { last_pct = pct; printf("  compilando... %d%% (%d de %d)\n", pct, done, total); fflush(stdout); }
    }
    for (int st; nrun > 0; nrun--) wait(&st);
    if (failed >= 0) { printf("ERROR: falló la compilación de %s.\n", names[failed]); return 0; }

    /* enlace */
    char host_dir[PATH_MAX], lib[PATH_MAX], exe[PATH_MAX];
    join(host_dir, g_root, "sdk/host");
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
    d = opendir(host_dir);
    for (struct dirent *e; d && (e = readdir(d)) && n < total + 64;) {
        const size_t l = strlen(e->d_name);
        if (l > 2 && !strcmp(e->d_name + l - 2, ".o")) { char *o = malloc(PATH_MAX); join(o, host_dir, e->d_name); argv[n++] = o; }
    }
    if (d) closedir(d);
    argv[n++] = lib; argv[n++] = sdl; argv[n++] = gl;
    argv[n++] = "-lm"; argv[n++] = "-lpthread"; argv[n++] = "-ldl";
    argv[n++] = "-o"; argv[n++] = exe; argv[n] = NULL;
    printf("  enlazando...\n");
    fflush(stdout);
    pid_t pid;
    int st = 1;
    const int ok = !posix_spawn(&pid, zig, NULL, NULL, argv, environ) && waitpid(pid, &st, 0) == pid && WIFEXITED(st) && !WEXITSTATUS(st);
    return ok && file_exists(exe);
}

/* ---- Zig y prxdec -------------------------------------------------------------------------------- */

static int fetch_zig(void) {
    char zdir[PATH_MAX], zexe[PATH_MAX], zfile[PATH_MAX];
    join(zdir, g_root, "tools/zig");
    join(zexe, g_root, ZIG_DIR "/zig");
    if (file_exists(zexe)) return 1;
    printf("  primera vez: el compilador Zig (57 MB) se descarga de ziglang.org.\n");
    if (!fetch_tool(ZIG_URL, ZIG_SHA256, zdir, "zig-x86_64-linux-0.17.1.tar.xz")) return 0;
    join(zfile, zdir, "zig-x86_64-linux-0.17.1.tar.xz");
    unlink(zfile);
    return file_exists(zexe);
}

/* tools/pspdecrypt/prxdec: el código de pspdecrypt descargado y compilado con Zig (una sola vez). */
static int build_prxdec(char *out) {
    char dir[PATH_MAX], src[PATH_MAX], zig[PATH_MAX], main_cpp[PATH_MAX], prx[PATH_MAX];
    join(dir, g_root, "tools/pspdecrypt");
    join(out, dir, "prxdec");
    if (file_exists(out)) return 1;
    if (!fetch_tool(PSPDECRYPT_URL, PSPDECRYPT_SHA256, dir, "pspdecrypt-" PSPDECRYPT_COMMIT ".zip")) return 0;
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
        if (run(argv) != 0) { printf("ERROR: no se pudo compilar pspdecrypt (%s).\n", KIRK[i]); return 0; }
    }
    char *argv[] = { zig, "c++", "-target", TARGET, "-O2", "-w", "-I", src, main_cpp, prx,
                     o[0], o[1], o[2], o[3], o[4], o[5], "-o", out, NULL };
    if (run(argv) != 0 || !file_exists(out)) { printf("ERROR: no se pudo compilar pspdecrypt.\n"); return 0; }
    return 1;
}

/* ---- preparar --------------------------------------------------------------------------------------- */

static int prepare(const char *iso) {
    char jp[PATH_MAX], sysdir[PATH_MAX], eboot[PATH_MAX], dec[PATH_MAX], rel[PATH_MAX], tool[PATH_MAX], hex[129];
    join(jp, g_root, "game/jp");
    join(sysdir, jp, "PSP_GAME/SYSDIR");
    join(eboot, sysdir, "EBOOT.BIN");
    join(dec, sysdir, "NPJH50465_EBOOT.BIN");
    join(rel, sysdir, "NPJH50465_EBOOT.reloc.elf");

    printf("[1/6] Verificando la ISO (SHA1)...\n");
    fflush(stdout);
    if (!hash_file("sha1sum", iso, hex, sizeof hex)) { printf("ERROR: no se pudo leer la ISO.\n"); return 0; }
    if (strcmp(hex, EXPECTED_SHA1)) { printf("ERROR: esta ISO no es NPJH50465 v1.01 (SHA1 %s). El port solo admite esa versión.\n", hex); return 0; }
    printf("  ISO correcta (NPJH50465 v1.01).\n");

    printf("[2/6] Extrayendo la ISO en game/jp...\n");
    if (!extract_iso(iso, jp)) { printf("ERROR: falló la extracción.\n"); return 0; }

    printf("[3/6] Descifrando el EBOOT...\n");
    if (!fetch_zig() || !build_prxdec(tool)) return 0;
    char *dargv[] = { tool, eboot, dec, NULL };
    if (run(dargv) != 0 || !file_exists(dec)) { printf("ERROR: no se pudo descifrar el EBOOT.\n"); return 0; }

    printf("[4/6] Reubicando el EBOOT en 0x08804000...\n");
    size_t n;
    uint32_t total, nrel, image;
    uint8_t *d = read_all(dec, &n), *o = prx_relocate(d, (uint32_t)n, &total, &nrel, &image);
    free(d);
    if (!o || !write_all(rel, o, total)) { free(o); printf("ERROR: falló la reubicación.\n"); return 0; }
    free(o);
    printf("  %u reubicaciones aplicadas, imagen de %u bytes\n", nrel, image);

    printf("[5/6] Generando el C del juego...\n");
    fflush(stdout);
    if (!emit_c(rel)) { printf("ERROR: falló la generación de C.\n"); return 0; }

    printf("[6/6] Compilando el port (varios minutos la primera vez)...\n");
    if (!compile_game()) { printf("ERROR: falló la compilación.\n"); return 0; }
    /* shortcut: los idiomas (español e inglés) aún no se arman en Linux: el juego sale en japonés */
    printf("Listo: el juego está preparado. Ábrelo con «divaex play».\n");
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
    if (!file_exists(exe) || !file_exists(elf)) { printf("El juego no está preparado: «divaex prepare <iso>».\n"); return 1; }
    mkdirs(data);
    settings_load(data);
    if (g_settings.lang[0]) {   /* traducción instalada: su EBOOT (textos) y su disco */
        char dir[PATH_MAX], lelf[PATH_MAX], ldisc[PATH_MAX];
        join(dir, g_root, "game/lang");
        join(dir, dir, g_settings.lang);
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
        execl(exe, exe, elf, disc, data, (char *)NULL);
        _exit(127);
    }
    printf("¡A cantar! El juego está en marcha (su registro: build/game/run.txt).\n");
    int st;
    waitpid(pid, &st, 0);
    return WIFEXITED(st) ? WEXITSTATUS(st) : 1;
}

/* ---- main -------------------------------------------------------------------------------------- */

int main(int argc, char **argv) {
    const ssize_t l = readlink("/proc/self/exe", g_root, sizeof g_root - 1);
    if (l <= 0) return 1;
    g_root[l] = 0;
    *strrchr(g_root, '/') = 0;
    char lib[PATH_MAX];
    join(lib, g_root, "sdk/lib/libpsprecomp.a");
    if (!file_exists(lib)) { fprintf(stderr, "divaex: falta sdk/ junto al programa (¿paquete incompleto?).\n"); return 1; }
    setvbuf(stdout, NULL, _IOLBF, 0);
    if (argc == 3 && !strcmp(argv[1], "prepare")) return prepare(argv[2]) ? 0 : 1;
    if (argc == 1 || (argc == 2 && !strcmp(argv[1], "play"))) return play();
    fprintf(stderr, "Uso:\n  %s prepare <ISO de NPJH50465 v1.01>\n  %s play\n", argv[0], argv[0]);
    return 2;
}
