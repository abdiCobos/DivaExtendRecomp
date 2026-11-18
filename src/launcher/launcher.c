/* DivaExtendRecomp Launcher (Windows, Win32 nativo, sin dependencias).
 *
 * 1. Pide tu copia del juego (ISO de Hatsune Miku: Project DIVA extend, NPJH50465 v1.01).
 * 2. La prepara en tu PC: verifica el SHA1, la extrae, descifra y reubica el EBOOT,
 *    genera el C y compila el port. Nada del juego sale de tu equipo.
 * 3. Edita las opciones (settings.ini) y lanza el juego.
 *
 * Todo lo derivado del juego queda en game\ y build\, fuera de git.
 */
#define WIN32_LEAN_AND_MEAN
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <bcrypt.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#define APP_TITLE L"DivaExtendRecomp Launcher"
#define EXPECTED_SHA1 "1549099B9C2254088B87853B8554AFA840949D9F"
#define BASE_ADDR 0x08804000u

enum {
    ID_PICK = 100, ID_PREPARE, ID_PLAY, ID_SAVES, ID_SAVEOPT,
    ID_RENDER, ID_SCALE, ID_WINDOW, ID_SMOOTH, ID_FPS, ID_VOLUME, ID_VOLTXT,
    ID_STATUS, ID_LOG, ID_ISO,
};
#define WM_APP_LOG  (WM_APP + 1)
#define WM_APP_DONE (WM_APP + 2)

static HWND g_wnd, g_log, g_status, g_iso, g_btn_prepare, g_btn_play;
static HWND g_render, g_scale, g_window, g_smooth, g_fps, g_volume, g_voltxt;
static wchar_t g_root[MAX_PATH];      /* carpeta del proyecto */
static wchar_t g_iso_path[MAX_PATH];
static volatile LONG g_busy;

/* ---- utilidades -------------------------------------------------------- */

static void path_join(wchar_t *out, size_t n, const wchar_t *a, const wchar_t *b) {
    _snwprintf(out, n, L"%s\\%s", a, b);
    out[n - 1] = 0;
}

static int file_exists(const wchar_t *p) {
    DWORD a = GetFileAttributesW(p);
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

/* Sube desde el exe hasta la carpeta que tiene CMakeLists.txt y scripts\. */
static int find_root(void) {
    GetModuleFileNameW(NULL, g_root, MAX_PATH);
    for (int up = 0; up < 6; up++) {
        wchar_t *slash = wcsrchr(g_root, L'\\');
        if (!slash) return 0;
        *slash = 0;
        wchar_t a[MAX_PATH], b[MAX_PATH];
        path_join(a, MAX_PATH, g_root, L"CMakeLists.txt");
        path_join(b, MAX_PATH, g_root, L"scripts\\build.ps1");
        if (file_exists(a) && file_exists(b)) return 1;
    }
    return 0;
}

/* Envía una línea al registro desde cualquier hilo. */
static void logf_(const wchar_t *fmt, ...) {
    wchar_t buf[1024];
    va_list ap;
    va_start(ap, fmt);
    _vsnwprintf(buf, 1023, fmt, ap);
    va_end(ap);
    buf[1023] = 0;
    if (g_wnd) PostMessageW(g_wnd, WM_APP_LOG, 0, (LPARAM)_wcsdup(buf));
}

static void set_status(const wchar_t *s) { SetWindowTextW(g_status, s); }

static void mkdirs(const wchar_t *path) {
    wchar_t tmp[MAX_PATH];
    wcsncpy(tmp, path, MAX_PATH - 1);
    tmp[MAX_PATH - 1] = 0;
    for (wchar_t *p = tmp + 3; *p; p++) {
        if (*p == L'\\' || *p == L'/') { wchar_t c = *p; *p = 0; CreateDirectoryW(tmp, NULL); *p = c; }
    }
    CreateDirectoryW(tmp, NULL);
}

/* ---- paso 1: SHA1 de la ISO (BCrypt) ----------------------------------- */

static int sha1_file(const wchar_t *path, char out_hex[41]) {
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    if (f == INVALID_HANDLE_VALUE) return 0;
    BCRYPT_ALG_HANDLE alg = NULL; BCRYPT_HASH_HANDLE h = NULL;
    int ok = 0;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA1_ALGORITHM, NULL, 0) == 0 &&
        BCryptCreateHash(alg, &h, NULL, 0, NULL, 0, 0) == 0) {
        static uint8_t buf[1 << 20];
        DWORD got;
        LARGE_INTEGER size; GetFileSizeEx(f, &size);
        uint64_t done = 0; int last_pct = -1;
        while (ReadFile(f, buf, sizeof buf, &got, NULL) && got) {
            BCryptHashData(h, buf, got, 0);
            done += got;
            int pct = (int)(done * 100 / (uint64_t)size.QuadPart);
            if (pct / 10 != last_pct / 10) { last_pct = pct; logf_(L"  verificando... %d%%", pct); }
        }
        uint8_t dig[20];
        if (BCryptFinishHash(h, dig, 20, 0) == 0) {
            for (int i = 0; i < 20; i++) sprintf(out_hex + i * 2, "%02X", dig[i]);
            ok = 1;
        }
    }
    if (h) BCryptDestroyHash(h);
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    CloseHandle(f);
    return ok;
}

/* ---- paso 2: extraer la ISO (ISO9660, solo PSP_GAME) -------------------- */

static HANDLE g_isof;

static int iso_read(uint32_t lba, uint32_t bytes, void *out) {
    LARGE_INTEGER off; off.QuadPart = (LONGLONG)lba * 2048;
    if (!SetFilePointerEx(g_isof, off, NULL, FILE_BEGIN)) return 0;
    DWORD got;
    return ReadFile(g_isof, out, bytes, &got, NULL) && got == bytes;
}

static int iso_copy(uint32_t lba, uint32_t size, const wchar_t *dst) {
    HANDLE o = CreateFileW(dst, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (o == INVALID_HANDLE_VALUE) return 0;
    static uint8_t buf[1 << 20];
    LARGE_INTEGER off; off.QuadPart = (LONGLONG)lba * 2048;
    SetFilePointerEx(g_isof, off, NULL, FILE_BEGIN);
    uint32_t left = size;
    int ok = 1;
    while (left) {
        DWORD want = left > sizeof buf ? sizeof buf : left, got, put;
        if (!ReadFile(g_isof, buf, want, &got, NULL) || got != want || !WriteFile(o, buf, got, &put, NULL)) { ok = 0; break; }
        left -= got;
    }
    CloseHandle(o);
    return ok;
}

static int iso_walk(uint32_t lba, uint32_t size, const wchar_t *dir, int depth) {
    if (depth > 8) return 1;
    uint8_t *d = (uint8_t *)malloc(size);
    if (!d || !iso_read(lba, size, d)) { free(d); return 0; }
    mkdirs(dir);
    for (uint32_t pos = 0; pos < size;) {
        uint8_t len = d[pos];
        if (!len) { pos = (pos / 2048 + 1) * 2048; continue; }       /* relleno hasta el siguiente sector */
        uint32_t elba = *(uint32_t *)(d + pos + 2), esize = *(uint32_t *)(d + pos + 10);
        uint8_t flags = d[pos + 25], nlen = d[pos + 32];
        const char *name = (const char *)(d + pos + 33);
        if (!(nlen == 1 && (name[0] == 0 || name[0] == 1))) {
            wchar_t wname[256]; int k = 0;
            for (int i = 0; i < nlen && i < 255 && name[i] != ';'; i++) wname[k++] = (wchar_t)(unsigned char)name[i];
            wname[k] = 0;
            wchar_t child[MAX_PATH];
            path_join(child, MAX_PATH, dir, wname);
            if (flags & 2) { if (!iso_walk(elba, esize, child, depth + 1)) { free(d); return 0; } }
            else {
                logf_(L"  %s (%u KB)", child + wcslen(g_root) + 1, esize / 1024);
                if (!iso_copy(elba, esize, child)) { free(d); return 0; }
            }
        }
        pos += len;
    }
    free(d);
    return 1;
}

static int extract_iso(const wchar_t *iso, const wchar_t *outdir) {
    g_isof = CreateFileW(iso, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (g_isof == INVALID_HANDLE_VALUE) return 0;
    uint8_t pvd[2048];
    int ok = iso_read(16, 2048, pvd) && pvd[0] == 1 && !memcmp(pvd + 1, "CD001", 5);
    if (ok) {
        const uint8_t *root = pvd + 156;
        ok = iso_walk(*(uint32_t *)(root + 2), *(uint32_t *)(root + 10), outdir, 0);
    }
    CloseHandle(g_isof);
    return ok;
}

/* ---- paso 4: reubicar el PRX (port de scripts/prxreloc.py) ------------- */

static uint8_t *read_all(const wchar_t *p, uint32_t *n) {
    HANDLE f = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return NULL;
    LARGE_INTEGER s; GetFileSizeEx(f, &s);
    uint8_t *b = (uint8_t *)malloc((size_t)s.QuadPart);
    DWORD got = 0;
    if (b && !ReadFile(f, b, (DWORD)s.QuadPart, &got, NULL)) { free(b); b = NULL; }
    CloseHandle(f);
    *n = got;
    return b;
}

#define RD16(p) (*(uint16_t *)(p))
#define RD32(p) (*(uint32_t *)(p))

static int relocate_prx(const wchar_t *in, const wchar_t *out_path) {
    uint32_t n;
    uint8_t *d = read_all(in, &n);
    if (!d || n < 52 || memcmp(d, "\x7f" "ELF", 4)) { free(d); return 0; }
    const uint16_t e_type = RD16(d + 16);
    const uint32_t entry = RD32(d + 24), phoff = RD32(d + 28), shoff = RD32(d + 32);
    const uint16_t phentsize = RD16(d + 42), phnum = RD16(d + 44), shentsize = RD16(d + 46), shnum = RD16(d + 48);

    uint32_t seg_off[8], seg_va[8], seg_fs[8], seg_ms[8], modinfo = 0; int nseg = 0;
    uint32_t mem_end = 0, file_end = 0;
    for (int i = 0; i < phnum && nseg < 8; i++) {
        const uint8_t *ph = d + phoff + i * phentsize;
        if (i == 0) modinfo = RD32(ph + 12) & 0x7FFFFFFFu;
        if (RD32(ph) != 1) continue;
        seg_off[nseg] = RD32(ph + 4); seg_va[nseg] = RD32(ph + 8);
        seg_fs[nseg] = RD32(ph + 16); seg_ms[nseg] = RD32(ph + 20);
        uint32_t m = seg_va[nseg] + (seg_ms[nseg] > seg_fs[nseg] ? seg_ms[nseg] : seg_fs[nseg]);
        if (m > mem_end) mem_end = m;
        if (seg_va[nseg] + seg_fs[nseg] > file_end) file_end = seg_va[nseg] + seg_fs[nseg];
        nseg++;
    }
    if (!nseg) { free(d); return 0; }
    uint8_t *img = (uint8_t *)calloc(1, mem_end + 4), *orig;
    for (int i = 0; i < nseg; i++) memcpy(img + seg_va[i], d + seg_off[i], seg_fs[i]);
    orig = (uint8_t *)malloc(mem_end + 4); memcpy(orig, img, mem_end + 4);

    /* Reubicaciones de tipo A (0x700000A0): R_MIPS_32/26/HI16/LO16, como el cargador. */
    uint32_t nrel = 0, cap = 0, *rel_off = NULL, *rel_info = NULL;
    for (int i = 0; i < shnum; i++) {
        const uint8_t *sh = d + shoff + i * shentsize;
        if (RD32(sh + 4) != 0x700000A0u) continue;
        uint32_t o = RD32(sh + 16), sz = RD32(sh + 20);
        for (uint32_t r = 0; r + 8 <= sz; r += 8) {
            if (nrel == cap) { cap = cap ? cap * 2 : 4096; rel_off = realloc(rel_off, cap * 4); rel_info = realloc(rel_info, cap * 4); }
            rel_off[nrel] = RD32(d + o + r); rel_info[nrel] = RD32(d + o + r + 4); nrel++;
        }
    }
    uint32_t *abs_off = (uint32_t *)malloc((nrel + 1) * 4);
    for (uint32_t i = 0; i < nrel; i++) {
        const uint32_t type = rel_info[i] & 0xFF, ob = (rel_info[i] >> 8) & 0xFF, ab = (rel_info[i] >> 16) & 0xFF;
        if (ob >= (uint32_t)nseg || ab >= (uint32_t)nseg) continue;
        const uint32_t at = seg_va[ob] + rel_off[i], to = BASE_ADDR + seg_va[ab];
        uint32_t op = RD32(img + at);
        if (type == 2) op += to;
        else if (type == 4) op = (op & 0xFC000000u) | (((op & 0x03FFFFFFu) + (to >> 2)) & 0x03FFFFFFu);
        else if (type == 5) {
            int16_t lo = 0;
            for (uint32_t t = i + 1; t < nrel; t++)
                if ((rel_info[t] & 0xFF) == 6) {
                    lo = *(int16_t *)(orig + seg_va[(rel_info[t] >> 8) & 0xFF] + rel_off[t]);
                    break;
                }
            const uint32_t full = ((op & 0xFFFFu) << 16) + (uint32_t)(int32_t)lo + to;
            op = (op & 0xFFFF0000u) | (((full + 0x8000u) >> 16) & 0xFFFFu);
        } else if (type == 6) op = (op & 0xFFFF0000u) | ((op + to) & 0xFFFFu);
        *(uint32_t *)(img + at) = op;
        abs_off[i] = BASE_ADDR + at;
    }

    /* ELF de salida: un solo PT_LOAD contiguo en 0x100 y las reubicaciones ya absolutas. */
    const uint32_t IMG = 0x100, rel_at = (IMG + file_end + 3) & ~3u, sh_at = (rel_at + nrel * 8 + 3) & ~3u;
    const uint32_t total = sh_at + 3 * 40 + 1;
    uint8_t *o = (uint8_t *)calloc(1, total);
    memcpy(o, "\x7f" "ELF\x01\x01\x01", 7);
    *(uint16_t *)(o + 16) = e_type; *(uint16_t *)(o + 18) = 8; *(uint32_t *)(o + 20) = 1;
    *(uint32_t *)(o + 24) = BASE_ADDR + entry; *(uint32_t *)(o + 28) = 52; *(uint32_t *)(o + 32) = sh_at;
    *(uint32_t *)(o + 36) = 0x10A23001u; *(uint16_t *)(o + 40) = 52; *(uint16_t *)(o + 42) = 32;
    *(uint16_t *)(o + 44) = 1; *(uint16_t *)(o + 46) = 40; *(uint16_t *)(o + 48) = 3; *(uint16_t *)(o + 50) = 1;
    uint32_t *ph = (uint32_t *)(o + 52);
    ph[0] = 1; ph[1] = IMG; ph[2] = BASE_ADDR; ph[3] = IMG + (modinfo - seg_off[0]);
    ph[4] = file_end; ph[5] = mem_end; ph[6] = 7; ph[7] = 0x40;
    memcpy(o + IMG, img, file_end);
    for (uint32_t i = 0; i < nrel; i++) { *(uint32_t *)(o + rel_at + i * 8) = abs_off[i]; *(uint32_t *)(o + rel_at + i * 8 + 4) = rel_info[i] & 0xFF; }
    uint32_t *sh = (uint32_t *)(o + sh_at);
    sh[10 + 1] = 3; sh[10 + 4] = sh_at + 120; sh[10 + 5] = 1; sh[10 + 8] = 1;            /* .shstrtab vacía */
    sh[20 + 1] = 0x700000A0u; sh[20 + 4] = rel_at; sh[20 + 5] = nrel * 8; sh[20 + 8] = 4; sh[20 + 9] = 8;

    HANDLE f = CreateFileW(out_path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    DWORD put = 0;
    int ok = f != INVALID_HANDLE_VALUE && WriteFile(f, o, total, &put, NULL) && put == total;
    if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
    logf_(L"  %u reubicaciones aplicadas, imagen de %u bytes", nrel, file_end);
    free(d); free(img); free(orig); free(rel_off); free(rel_info); free(abs_off); free(o);
    return ok;
}

/* ---- procesos externos -------------------------------------------------- */

/* Ejecuta una orden y vuelca su salida al registro. Devuelve el código de salida. */
static DWORD run_logged(const wchar_t *cmdline, const wchar_t *cwd) {
    SECURITY_ATTRIBUTES sa = { sizeof sa, NULL, TRUE };
    HANDLE rd, wr;
    if (!CreatePipe(&rd, &wr, &sa, 0)) return (DWORD)-1;
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOW si = { sizeof si };
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = wr; si.hStdError = wr; si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    PROCESS_INFORMATION pi;
    wchar_t *cmd = _wcsdup(cmdline);
    BOOL ok = CreateProcessW(NULL, cmd, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, cwd, &si, &pi);
    free(cmd);
    CloseHandle(wr);
    if (!ok) { CloseHandle(rd); logf_(L"  no se pudo ejecutar: %s", cmdline); return (DWORD)-1; }
    char buf[4096], line[1024]; int ln = 0; DWORD got;
    while (ReadFile(rd, buf, sizeof buf, &got, NULL) && got) {
        for (DWORD i = 0; i < got; i++) {
            if (buf[i] == '\n' || ln == (int)sizeof line - 1) {
                line[ln] = 0;
                if (ln && line[ln - 1] == '\r') line[--ln] = 0;
                if (ln) { wchar_t w[1024]; MultiByteToWideChar(CP_UTF8, 0, line, -1, w, 1024); logf_(L"  %s", w); }
                ln = 0;
            } else line[ln++] = buf[i];
        }
    }
    CloseHandle(rd);
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
    return code;
}

/* ---- preparar el juego (hilo de trabajo) -------------------------------- */

static DWORD WINAPI prepare_thread(LPVOID arg) {
    (void)arg;
    wchar_t jp[MAX_PATH], sysdir[MAX_PATH], eboot[MAX_PATH], dec[MAX_PATH], rel[MAX_PATH], tool[MAX_PATH], cmd[2048];
    int ok = 0;
    path_join(jp, MAX_PATH, g_root, L"game\\jp");
    path_join(sysdir, MAX_PATH, jp, L"PSP_GAME\\SYSDIR");
    path_join(eboot, MAX_PATH, sysdir, L"EBOOT.BIN");
    path_join(dec, MAX_PATH, sysdir, L"NPJH50465_EBOOT.BIN");
    path_join(rel, MAX_PATH, sysdir, L"NPJH50465_EBOOT.reloc.elf");

    logf_(L"[1/6] Verificando la ISO (SHA1)...");
    char hex[41] = { 0 };
    if (!sha1_file(g_iso_path, hex)) { logf_(L"ERROR: no se pudo leer la ISO."); goto done; }
    if (strcmp(hex, EXPECTED_SHA1)) {
        wchar_t wh[41]; MultiByteToWideChar(CP_ACP, 0, hex, -1, wh, 41);
        logf_(L"ERROR: esta ISO no es NPJH50465 v1.01 (SHA1 %s). El port solo admite esa versión.", wh);
        goto done;
    }
    logf_(L"  ISO correcta (NPJH50465 v1.01).");

    logf_(L"[2/6] Extrayendo la ISO en game\\jp...");
    if (!extract_iso(g_iso_path, jp)) { logf_(L"ERROR: falló la extracción."); goto done; }

    logf_(L"[3/6] Descifrando el EBOOT...");
    path_join(tool, MAX_PATH, g_root, L"build\\prxdec\\prxdec.exe");
    if (!file_exists(tool)) { logf_(L"ERROR: falta build\\prxdec\\prxdec.exe (ver docs/progreso.md)."); goto done; }
    _snwprintf(cmd, 2048, L"\"%s\" \"%s\" \"%s\"", tool, eboot, dec);
    if (run_logged(cmd, g_root) != 0) { logf_(L"ERROR: no se pudo descifrar el EBOOT."); goto done; }

    logf_(L"[4/6] Reubicando el EBOOT en 0x08804000...");
    if (!relocate_prx(dec, rel)) { logf_(L"ERROR: falló la reubicación."); goto done; }

    logf_(L"[5/6] Generando el C del juego...");
    _snwprintf(cmd, 2048, L"powershell -NoProfile -ExecutionPolicy Bypass -File \"%s\\scripts\\regen.ps1\"", g_root);
    if (run_logged(cmd, g_root) != 0) { logf_(L"ERROR: falló la generación de C."); goto done; }

    logf_(L"[6/6] Compilando el port (varios minutos la primera vez)...");
    _snwprintf(cmd, 2048, L"powershell -NoProfile -ExecutionPolicy Bypass -File \"%s\\scripts\\build.ps1\"", g_root);
    if (run_logged(cmd, g_root) != 0) { logf_(L"ERROR: falló la compilación."); goto done; }

    logf_(L"Listo: el juego está preparado. Pulsa «Jugar».");
    ok = 1;
done:
    PostMessageW(g_wnd, WM_APP_DONE, ok, 0);
    return 0;
}

/* ---- opciones (settings.ini) -------------------------------------------- */

static void settings_path(wchar_t *out) { path_join(out, MAX_PATH, g_root, L"game\\data\\settings.ini"); }

static void load_options(void) {
    int software = 0, scale = 2, window = 0, smooth = 1, fps = 0, volume = 100;
    wchar_t p[MAX_PATH]; settings_path(p);
    FILE *f = _wfopen(p, L"r");
    if (f) {
        char line[256], key[64], val[64];
        while (fgets(line, sizeof line, f)) {
            if (line[0] == '#' || sscanf(line, " %63[^= ] = %63s", key, val) != 2) continue;
            if (!strcmp(key, "renderizador")) software = !strcmp(val, "software");
            else if (!strcmp(key, "escala")) scale = atoi(val);
            else if (!strcmp(key, "ventana")) window = !strcmp(val, "completa") ? 2 : !strcmp(val, "sin_bordes") ? 1 : 0;
            else if (!strcmp(key, "suavizado")) smooth = atoi(val);
            else if (!strcmp(key, "mostrar_fps")) fps = atoi(val);
            else if (!strcmp(key, "volumen")) volume = atoi(val);
        }
        fclose(f);
    }
    if (scale < 1 || scale > 8) scale = 2;
    ComboBox_SetCurSel(g_render, software);
    ComboBox_SetCurSel(g_scale, scale - 1);
    ComboBox_SetCurSel(g_window, window);
    Button_SetCheck(g_smooth, smooth ? BST_CHECKED : BST_UNCHECKED);
    Button_SetCheck(g_fps, fps ? BST_CHECKED : BST_UNCHECKED);
    SendMessageW(g_volume, TBM_SETPOS, TRUE, volume);
    wchar_t t[16]; _snwprintf(t, 16, L"%d%%", volume); SetWindowTextW(g_voltxt, t);
}

static void save_options(void) {
    static const char *const WIN[] = { "ventana", "sin_bordes", "completa" };
    wchar_t p[MAX_PATH]; settings_path(p);
    wchar_t dir[MAX_PATH]; path_join(dir, MAX_PATH, g_root, L"game\\data"); mkdirs(dir);
    FILE *f = _wfopen(p, L"w");
    if (!f) { MessageBoxW(g_wnd, L"No se pudo guardar settings.ini", APP_TITLE, MB_ICONERROR); return; }
    fprintf(f,
        "# DivaExtendRecomp: opciones (las usa el juego al arrancar; el launcher las edita).\n\n"
        "# Renderizador: gl (OpenGL 3.3, recomendado) o software (sin GPU, más lento).\nrenderizador = %s\n"
        "# Resolución interna, de 1 a 8 veces la de la PSP (480x272). 1 para equipos modestos.\nescala = %d\n"
        "# Ventana: ventana, sin_bordes o completa. F11 o Alt+Enter cambian durante el juego.\nventana = %s\n"
        "# Suavizar la imagen al escalarla: 1 sí, 0 no (píxeles nítidos).\nsuavizado = %d\n"
        "# Mostrar el contador de FPS: 1 sí, 0 no.\nmostrar_fps = %d\n"
        "# Volumen general, de 0 a 100.\nvolumen = %d\n",
        ComboBox_GetCurSel(g_render) == 1 ? "software" : "gl", ComboBox_GetCurSel(g_scale) + 1,
        WIN[ComboBox_GetCurSel(g_window) < 0 ? 0 : ComboBox_GetCurSel(g_window)],
        Button_GetCheck(g_smooth) == BST_CHECKED, Button_GetCheck(g_fps) == BST_CHECKED,
        (int)SendMessageW(g_volume, TBM_GETPOS, 0, 0));
    fclose(f);
    set_status(L"Opciones guardadas.");
}

/* ---- jugar --------------------------------------------------------------- */

static int game_ready(void) {
    wchar_t a[MAX_PATH], b[MAX_PATH];
    path_join(a, MAX_PATH, g_root, L"build\\game\\diva_extend.exe");
    path_join(b, MAX_PATH, g_root, L"game\\jp\\PSP_GAME\\SYSDIR\\NPJH50465_EBOOT.reloc.elf");
    return file_exists(a) && file_exists(b);
}

static void play(void) {
    save_options();
    wchar_t exe[MAX_PATH], cwd[MAX_PATH], cmd[2048], logp[MAX_PATH];
    path_join(exe, MAX_PATH, g_root, L"build\\game\\diva_extend.exe");
    path_join(cwd, MAX_PATH, g_root, L"build\\game");
    path_join(logp, MAX_PATH, cwd, L"run.txt");
    _snwprintf(cmd, 2048, L"\"%s\" \"%s\\game\\jp\\PSP_GAME\\SYSDIR\\NPJH50465_EBOOT.reloc.elf\" \"%s\\game\\jp\" \"%s\\game\\data\"",
               exe, g_root, g_root, g_root);
    SECURITY_ATTRIBUTES sa = { sizeof sa, NULL, TRUE };
    HANDLE lf = CreateFileW(logp, GENERIC_WRITE, FILE_SHARE_READ, &sa, CREATE_ALWAYS, 0, NULL);
    STARTUPINFOW si = { sizeof si };
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdError = lf; si.hStdOutput = lf; si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    SetEnvironmentVariableW(L"DIVAEX_MUTE", L"0");
    SetEnvironmentVariableW(L"DIVAEX_AUTO", L"0");
    PROCESS_INFORMATION pi;
    if (CreateProcessW(NULL, cmd, NULL, NULL, TRUE, 0, NULL, cwd, &si, &pi)) {
        CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
        set_status(L"Juego en marcha. El registro queda en build\\game\\run.txt.");
    } else MessageBoxW(g_wnd, L"No se pudo iniciar el juego.", APP_TITLE, MB_ICONERROR);
    if (lf != INVALID_HANDLE_VALUE) CloseHandle(lf);
}

/* ---- interfaz ------------------------------------------------------------ */

static HWND mk(const wchar_t *cls, const wchar_t *text, DWORD style, int x, int y, int w, int h, int id) {
    HWND c = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style, x, y, w, h, g_wnd, (HMENU)(INT_PTR)id, NULL, NULL);
    SendMessageW(c, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), TRUE);
    return c;
}

static void refresh_buttons(void) {
    const int busy = g_busy != 0;
    EnableWindow(g_btn_prepare, !busy && g_iso_path[0]);
    EnableWindow(g_btn_play, !busy && game_ready());
}

static void build_ui(void) {
    mk(L"STATIC", L"1. Tu copia del juego (ISO de Project DIVA extend, NPJH50465 v1.01):", 0, 14, 12, 520, 18, 0);
    g_iso = mk(L"EDIT", L"", WS_BORDER | ES_READONLY | ES_AUTOHSCROLL, 14, 32, 430, 22, ID_ISO);
    mk(L"BUTTON", L"Elegir ISO…", BS_PUSHBUTTON, 450, 31, 100, 24, ID_PICK);
    g_btn_prepare = mk(L"BUTTON", L"2. Preparar juego", BS_PUSHBUTTON, 14, 64, 160, 30, ID_PREPARE);
    g_btn_play = mk(L"BUTTON", L"3. Jugar", BS_DEFPUSHBUTTON, 182, 64, 160, 30, ID_PLAY);
    mk(L"BUTTON", L"Partidas guardadas", BS_PUSHBUTTON, 350, 64, 200, 30, ID_SAVES);

    mk(L"BUTTON", L"Opciones", BS_GROUPBOX, 14, 102, 536, 132, 0);
    mk(L"STATIC", L"Renderizador:", 0, 28, 126, 90, 18, 0);
    g_render = mk(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL, 122, 122, 160, 200, ID_RENDER);
    ComboBox_AddString(g_render, L"OpenGL 3.3 (GPU)"); ComboBox_AddString(g_render, L"Software (sin GPU)");
    mk(L"STATIC", L"Resolución:", 0, 300, 126, 80, 18, 0);
    g_scale = mk(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL, 380, 122, 156, 220, ID_SCALE);
    for (int s = 1; s <= 8; s++) { wchar_t t[48]; _snwprintf(t, 48, L"%dx (%dx%d)", s, 480 * s, 272 * s); ComboBox_AddString(g_scale, t); }
    mk(L"STATIC", L"Ventana:", 0, 28, 158, 90, 18, 0);
    g_window = mk(L"COMBOBOX", L"", CBS_DROPDOWNLIST, 122, 154, 160, 120, ID_WINDOW);
    ComboBox_AddString(g_window, L"Ventana"); ComboBox_AddString(g_window, L"Sin bordes"); ComboBox_AddString(g_window, L"Pantalla completa");
    g_smooth = mk(L"BUTTON", L"Suavizar imagen", BS_AUTOCHECKBOX, 300, 156, 120, 20, ID_SMOOTH);
    g_fps = mk(L"BUTTON", L"Mostrar FPS", BS_AUTOCHECKBOX, 430, 156, 110, 20, ID_FPS);
    mk(L"STATIC", L"Volumen:", 0, 28, 192, 90, 18, 0);
    g_volume = CreateWindowExW(0, TRACKBAR_CLASSW, L"", WS_CHILD | WS_VISIBLE | TBS_HORZ | TBS_NOTICKS,
                               118, 188, 300, 26, g_wnd, (HMENU)ID_VOLUME, NULL, NULL);
    SendMessageW(g_volume, TBM_SETRANGE, TRUE, MAKELPARAM(0, 100));
    g_voltxt = mk(L"STATIC", L"100%", 0, 424, 192, 40, 18, ID_VOLTXT);
    mk(L"BUTTON", L"Guardar", BS_PUSHBUTTON, 470, 188, 70, 24, ID_SAVEOPT);

    g_status = mk(L"STATIC", L"", 0, 14, 242, 536, 18, ID_STATUS);
    g_log = mk(L"EDIT", L"", WS_BORDER | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL, 14, 262, 536, 190, ID_LOG);
}

static void append_log(const wchar_t *s) {
    int len = GetWindowTextLengthW(g_log);
    if (len > 60000) { SetWindowTextW(g_log, L""); len = 0; }
    SendMessageW(g_log, EM_SETSEL, len, len);
    SendMessageW(g_log, EM_REPLACESEL, FALSE, (LPARAM)s);
    SendMessageW(g_log, EM_REPLACESEL, FALSE, (LPARAM)L"\r\n");
}

static LRESULT CALLBACK wndproc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_COMMAND:
        switch (LOWORD(w)) {
        case ID_PICK: {
            OPENFILENAMEW of = { sizeof of };
            wchar_t file[MAX_PATH] = L"";
            of.hwndOwner = h; of.lpstrFilter = L"Imagen ISO de PSP (*.iso)\0*.iso\0Todos\0*.*\0";
            of.lpstrFile = file; of.nMaxFile = MAX_PATH; of.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
            of.lpstrTitle = L"Elige tu ISO de Project DIVA extend";
            if (GetOpenFileNameW(&of)) { wcscpy(g_iso_path, file); SetWindowTextW(g_iso, file); set_status(L"Pulsa «Preparar juego»."); }
            refresh_buttons();
            return 0;
        }
        case ID_PREPARE:
            if (InterlockedCompareExchange(&g_busy, 1, 0) == 0) {
                SetWindowTextW(g_log, L"");
                set_status(L"Preparando... (no cierres esta ventana)");
                refresh_buttons();
                CloseHandle(CreateThread(NULL, 0, prepare_thread, NULL, 0, NULL));
            }
            return 0;
        case ID_PLAY: play(); return 0;
        case ID_SAVEOPT: save_options(); return 0;
        case ID_SAVES: {
            wchar_t p[MAX_PATH]; path_join(p, MAX_PATH, g_root, L"game\\data\\ms\\PSP\\SAVEDATA"); mkdirs(p);
            ShellExecuteW(h, L"open", p, NULL, NULL, SW_SHOWNORMAL);
            return 0;
        }
        }
        break;
    case WM_HSCROLL:
        if ((HWND)l == g_volume) {
            wchar_t t[16]; _snwprintf(t, 16, L"%d%%", (int)SendMessageW(g_volume, TBM_GETPOS, 0, 0));
            SetWindowTextW(g_voltxt, t);
        }
        return 0;
    case WM_APP_LOG: append_log((wchar_t *)l); free((void *)l); return 0;
    case WM_APP_DONE:
        g_busy = 0;
        set_status(w ? L"Juego preparado. Pulsa «Jugar»." : L"La preparación falló: revisa el registro.");
        refresh_buttons();
        return 0;
    case WM_CLOSE:
        if (g_busy && MessageBoxW(h, L"Se está preparando el juego. ¿Salir de todos modos?", APP_TITLE, MB_YESNO | MB_ICONWARNING) != IDYES) return 0;
        break;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR args, int show) {
    (void)prev; (void)args;
    INITCOMMONCONTROLSEX icc = { sizeof icc, ICC_BAR_CLASSES | ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&icc);
    /* Modo de prueba: launcher --reloc <entrada> <salida> (compara con scripts/prxreloc.py). */
    if (args && !wcsncmp(args, L"--reloc ", 8)) {
        int argc; LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
        g_root[0] = 0;
        return argc == 4 && relocate_prx(argv[2], argv[3]) ? 0 : 1;
    }
    /* Modo de prueba: launcher --extract <iso> <carpeta> (SHA1 + extracción). Código 2 = SHA1 distinto. */
    if (args && !wcsncmp(args, L"--extract ", 10)) {
        int argc; LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
        if (argc != 4) return 1;
        char hex[41] = { 0 };
        if (!sha1_file(argv[2], hex) || strcmp(hex, EXPECTED_SHA1)) return 2;
        wcscpy(g_root, argv[3]);
        return extract_iso(argv[2], argv[3]) ? 0 : 1;
    }
    if (!find_root()) {
        MessageBoxW(NULL, L"No encuentro la carpeta del proyecto (CMakeLists.txt y scripts\\build.ps1).", APP_TITLE, MB_ICONERROR);
        return 1;
    }
    WNDCLASSW wc = { 0 };
    wc.lpfnWndProc = wndproc; wc.hInstance = inst; wc.lpszClassName = L"DivaExtendLauncher";
    wc.hCursor = LoadCursor(NULL, IDC_ARROW); wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.hIcon = LoadIcon(NULL, IDI_APPLICATION);
    RegisterClassW(&wc);
    RECT r = { 0, 0, 564, 466 };
    AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW & ~(WS_THICKFRAME | WS_MAXIMIZEBOX), FALSE);
    g_wnd = CreateWindowExW(0, wc.lpszClassName, APP_TITLE, WS_OVERLAPPEDWINDOW & ~(WS_THICKFRAME | WS_MAXIMIZEBOX),
                            CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left, r.bottom - r.top, NULL, NULL, inst, NULL);
    build_ui();
    load_options();
    set_status(game_ready() ? L"El juego ya está preparado. Pulsa «Jugar» o cambia las opciones."
                            : L"Elige tu ISO para empezar.");
    refresh_buttons();
    ShowWindow(g_wnd, show);
    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        if (!IsDialogMessageW(g_wnd, &msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    }
    return 0;
}
