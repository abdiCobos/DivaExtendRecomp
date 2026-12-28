/* DivaExtendRecomp Launcher (Windows, Win32 nativo, sin dependencias).
 *
 * 1. Pide tu copia del juego (ISO de Hatsune Miku: Project DIVA extend, NPJH50465 v1.01).
 * 2. La prepara en tu PC: verifica el SHA1, la extrae, descifra y reubica el EBOOT,
 *    genera el C y compila el port. Nada del juego sale de tu equipo.
 * 3. Edita las opciones (settings.ini) y lanza el juego.
 *
 * La interfaz se dibuja a mano (GDI + WIC) sobre un búfer de 32 bits. El arte de fondo
 * (PIC1.PNG / ICON0.PNG) sale de TU ISO en tiempo de ejecución; nunca se distribuye.
 *
 * Todo lo derivado del juego queda en game\ y build\, fuera de git.
 */
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <windowsx.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <bcrypt.h>
#include <objbase.h>
#include <wincodec.h>
#include <urlmon.h>
#include <xinput.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <wchar.h>

#include "../host/settings.h"   /* las mismas opciones que lee el juego */
#include "dlc_lib.h"
#include "version.h"
#include "xdelta.h"
#include "../lang/lang.h"
#include "../lang/cpk.h"
#include "../host/overlay.h"   /* solo el nombre del parche: lo lee el juego */
#include "../lang/font.h"
#include "../lang/image.h"
#include "../lang/png.h"
#include "prxreloc.h"
#include "extend_iso.h"

#define APP_TITLE L"DivaExtendRecomp Launcher"

#define WM_APP_LOG  (WM_APP + 1)
#define WM_APP_DONE (WM_APP + 2)
#define WM_APP_DLC  (WM_APP + 3)
#define WM_APP_UPDATE (WM_APP + 4)   /* hay una versión nueva (g_update_tag) */
#ifndef DIVAEX_VERSION
#define DIVAEX_VERSION "dev"          /* lo pone CMake; scripts\package.ps1 lo fija a la del paquete */
#endif

static HWND g_wnd;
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
        path_join(a, MAX_PATH, g_root, L"sdk\\lib\\libpsprecomp.a");   /* paquete para otros PC */
        if (file_exists(a)) return 1;
    }
    return 0;
}

#include "ui_textos.h"

/* La interfaz sigue al idioma del juego: el japonés original en japonés, y español, inglés y portugués
 * en el suyo. Con una traducción de terceros, el de Windows (y si no es ninguno de esos, inglés). */
enum { UI_ES, UI_EN_, UI_JA_, UI_PT_ };
static int g_ui = UI_EN_;
/* Preparado desde una ISO traducida, game\jp es esa traducción: su nombre (el del archivo) queda en
 * game\data\launcher\base.txt y sustituye a «Japonés (original)» en la lista de idiomas. */
static wchar_t g_base[64];
static int g_base_read;
static const wchar_t *base_name(void) {
    if (!g_base_read) {
        g_base_read = 1;
        g_base[0] = 0;
        wchar_t p[MAX_PATH];
        path_join(p, MAX_PATH, g_root, L"game\\data\\launcher\\base.txt");
        FILE *f = _wfopen(p, L"rb");
        if (f) {
            char u8[192] = { 0 };
            if (fread(u8, 1, sizeof u8 - 1, f)) { u8[strcspn(u8, "\r\n")] = 0; MultiByteToWideChar(CP_UTF8, 0, u8, -1, g_base, 64); }
            g_base[63] = 0;
            fclose(f);
        }
    }
    return g_base;
}
static void ui_lang_update(void) {
    const char *l = g_settings.lang;
    const WORD win = PRIMARYLANGID(GetUserDefaultUILanguage());
    g_ui = !l[0] && !base_name()[0] ? UI_JA_ : !strncmp(l, "en", 2) ? UI_EN_ : !strncmp(l, "es", 2) ? UI_ES : !strncmp(l, "pt", 2) ? UI_PT_
         : win == LANG_SPANISH ? UI_ES : win == LANG_JAPANESE ? UI_JA_ : win == LANG_PORTUGUESE ? UI_PT_ : UI_EN_;
}
static const wchar_t *ui_find(const wchar_t *const (*t)[2], size_t n, const wchar_t *es) {
    for (size_t i = 0; i < n; i++)
        if (!wcscmp(es, t[i][0])) return t[i][1];
    return NULL;
}
/* Un texto de la interfaz en su idioma (la clave es el texto en español). Lo que aún no esté traducido
 * al japonés o al portugués sale en inglés. */
static const wchar_t *T(const wchar_t *es) {
    if (g_ui == UI_ES) return es;
    const wchar_t *r = g_ui == UI_JA_ ? ui_find(UI_JA, sizeof UI_JA / sizeof UI_JA[0], es)
                     : g_ui == UI_PT_ ? ui_find(UI_PT, sizeof UI_PT / sizeof UI_PT[0], es) : NULL;
    if (!r) r = ui_find(UI_EN, sizeof UI_EN / sizeof UI_EN[0], es);
    return r ? r : es;
}

/* Envía una línea al registro desde cualquier hilo. */
static void logf_(const wchar_t *fmt, ...) {
    wchar_t buf[1024];
    va_list ap;
    va_start(ap, fmt);
    _vsnwprintf(buf, 1023, T(fmt), ap);   /* el registro también sigue el idioma de la interfaz */
    va_end(ap);
    buf[1023] = 0;
    if (g_wnd) PostMessageW(g_wnd, WM_APP_LOG, 0, (LPARAM)_wcsdup(buf));
    else {   /* modos de prueba sin ventana: a stdout, en UTF-8 */
        char u8[3200];
        const int n = WideCharToMultiByte(CP_UTF8, 0, buf, -1, u8, sizeof u8 - 1, NULL, NULL);
        DWORD put;
        if (n > 1) { u8[n - 1] = '\n'; WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), u8, (DWORD)n, &put, NULL); }
    }
}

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

/* Hash de un archivo en hexadecimal (mayúsculas). progress: escribe el avance en el registro. */
static int hash_file(const wchar_t *path, LPCWSTR algorithm, ULONG dig_len, char *out_hex, int progress) {
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    if (f == INVALID_HANDLE_VALUE) return 0;
    BCRYPT_ALG_HANDLE alg = NULL; BCRYPT_HASH_HANDLE h = NULL;
    int ok = 0;
    if (BCryptOpenAlgorithmProvider(&alg, algorithm, NULL, 0) == 0 &&
        BCryptCreateHash(alg, &h, NULL, 0, NULL, 0, 0) == 0) {
        static uint8_t buf[1 << 20];
        DWORD got;
        LARGE_INTEGER size; GetFileSizeEx(f, &size);
        uint64_t done = 0; int last_pct = -1;
        while (ReadFile(f, buf, sizeof buf, &got, NULL) && got) {
            BCryptHashData(h, buf, got, 0);
            done += got;
            int pct = (int)(done * 100 / (uint64_t)size.QuadPart);
            if (progress && pct / 10 != last_pct / 10) { last_pct = pct; logf_(L"  verificando... %d%%", pct); }
        }
        uint8_t dig[64];
        if (dig_len <= sizeof dig && BCryptFinishHash(h, dig, dig_len, 0) == 0) {
            for (ULONG i = 0; i < dig_len; i++) sprintf(out_hex + i * 2, "%02X", dig[i]);
            ok = 1;
        }
    }
    if (h) BCryptDestroyHash(h);
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    CloseHandle(f);
    return ok;
}

static int sha1_file(const wchar_t *path, char out_hex[41]) { return hash_file(path, BCRYPT_SHA1_ALGORITHM, 20, out_hex, 1); }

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

/* La siguiente entrada válida del directorio d (registros validados en extend_iso.c), con su nombre
 * en wname. 0 al terminar; -1 si la ISO está rota o trae un nombre que saldría de su carpeta. */
static int iso_next(const uint8_t *d, uint32_t size, uint32_t *pos, iso_rec *r, wchar_t *wname) {
    while (*pos < size) {
        uint32_t next;
        const int k = iso_record(d, size, *pos, &next, r);
        *pos = next;
        if (k < 0) { logf_(L"ERROR: la ISO trae un nombre de archivo no válido; no se usa."); return -1; }
        if (k == 0) continue;
        int i = 0;
        for (; r->name[i]; i++) wname[i] = (wchar_t)(unsigned char)r->name[i];
        wname[i] = 0;
        return 1;
    }
    return 0;
}

static int iso_walk(uint32_t lba, uint32_t size, const wchar_t *dir, int depth) {
    if (depth > 8) return 1;
    uint8_t *d = (uint8_t *)malloc(size);
    if (!d || !iso_read(lba, size, d)) { free(d); return 0; }
    mkdirs(dir);
    iso_rec r;
    wchar_t wname[256], child[MAX_PATH];
    int k;
    for (uint32_t pos = 0; (k = iso_next(d, size, &pos, &r, wname)) > 0;) {
        path_join(child, MAX_PATH, dir, wname);
        if (r.dir) { if (!iso_walk(r.lba, r.size, child, depth + 1)) { free(d); return 0; } }
        else {
            logf_(L"  %s (%u KB)", child + wcslen(g_root) + 1, r.size / 1024);
            if (!iso_copy(r.lba, r.size, child)) { free(d); return 0; }
        }
    }
    free(d);
    return k == 0;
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

static char *slurp(const wchar_t *path, size_t *size);

static int relocate_prx(const wchar_t *in, const wchar_t *out_path) {
    size_t n = 0;
    uint32_t total, nrel, image;
    uint8_t *d = (uint8_t *)slurp(in, &n);
    uint8_t *o = prx_relocate(d, (uint32_t)n, &total, &nrel, &image);
    free(d);
    if (!o) return 0;
    if (total >= 0x100 + CODE_SIZE && extend_undo_60fps(o + 0x100)) logf_(L"  sin el parche de 60 FPS de la traducción (el port tiene el suyo)");
    HANDLE f = CreateFileW(out_path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    DWORD put = 0;
    int ok = f != INVALID_HANDLE_VALUE && WriteFile(f, o, total, &put, NULL) && put == total;
    if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
    logf_(L"  %u reubicaciones aplicadas, imagen de %u bytes", nrel, image);
    free(o);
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

/* ---- modo paquete: preparar sin herramientas de desarrollo -------------------
 * El paquete trae el launcher, allegrexrecomp, el runtime ya compilado (sdk\lib) y los objetos
 * del host (sdk\host). Lo que no se distribuye se descarga de su sitio oficial la primera vez y
 * se comprueba su SHA256: pspdecrypt (GPL, lleva las claves de PSP) y el compilador Zig. */
#define PSPDECRYPT_URL    L"https://github.com/John-K/pspdecrypt/releases/download/1.0/pspdecrypt-1.0-windows.zip"
#define PSPDECRYPT_SHA256 "B915E4CE30F4E0309C71B7044584A466BE17A181F889F40BCC7F6FD82BA2D045"
#define ZIG_URL           L"https://ziglang.org/download/0.17.1/zig-x86_64-windows-0.17.1.zip"
#define ZIG_SHA256        "B03F477A1943673E02ACA0F570E8030DFFD536CE1F45CBC4D3326EC31159562E"
#define ZIG_DIR           L"tools\\zig\\zig-x86_64-windows-0.17.1"
#define ZIG_FILE          L"zig-x86_64-windows-0.17.1.zip"
#define ZIG_MIRRORS_URL   L"https://ziglang.org/download/community-mirrors.txt"
/* FFmpeg (LGPL, solo partes LGPL) para los vídeos: la misma build que usa ProjectDivaRecomp. */
#define FFMPEG_NAME       L"ffmpeg-n8.1.3-9-g29e619e767-win64-lgpl-shared-8.1"
#define FFMPEG_URL        L"https://github.com/BtbN/FFmpeg-Builds/releases/download/autobuild-2026-09-30-13-08/" FFMPEG_NAME L".zip"
#define FFMPEG_SHA256     "3E47BDA1607740550141E37C0E49D1E5182B34699F15ADFD137EE266D346811A"
static const wchar_t *const FFMPEG_DLLS[] = { L"avcodec-62.dll", L"avutil-60.dll", L"swresample-6.dll", L"avformat-62.dll" };

static void delete_tree(const wchar_t *dir);
static int package_mode(void) {
    wchar_t p[MAX_PATH];
    path_join(p, MAX_PATH, g_root, L"sdk\\lib\\libpsprecomp.a");
    return file_exists(p);
}

/* URLDownloadToFileW con el avance en el registro cada 10 %. Con `mirror`, deja un servidor que tras
 * 20 s va a menos de 150 KB/s (hay otro después). */
typedef struct { IBindStatusCallback cb; ULONGLONG start; int last, mirror; } dl_progress;
static HRESULT STDMETHODCALLTYPE dl_qi(IBindStatusCallback *t, REFIID riid, void **o) {
    *o = IsEqualIID(riid, &IID_IUnknown) || IsEqualIID(riid, &IID_IBindStatusCallback) ? t : NULL;
    return *o ? S_OK : E_NOINTERFACE;
}
static ULONG STDMETHODCALLTYPE dl_ref(IBindStatusCallback *t) { (void)t; return 1; }   /* vive en la pila */
static HRESULT STDMETHODCALLTYPE dl_start(IBindStatusCallback *t, DWORD r, IBinding *b) { (void)t; (void)r; (void)b; return S_OK; }
static HRESULT STDMETHODCALLTYPE dl_prio(IBindStatusCallback *t, LONG *p) { (void)t; *p = THREAD_PRIORITY_NORMAL; return S_OK; }
static HRESULT STDMETHODCALLTYPE dl_low(IBindStatusCallback *t, DWORD r) { (void)t; (void)r; return S_OK; }
static HRESULT STDMETHODCALLTYPE dl_stop(IBindStatusCallback *t, HRESULT h, LPCWSTR e) { (void)t; (void)h; (void)e; return S_OK; }
static HRESULT STDMETHODCALLTYPE dl_info(IBindStatusCallback *t, DWORD *f, BINDINFO *b) { (void)t; (void)f; (void)b; return E_NOTIMPL; }
static HRESULT STDMETHODCALLTYPE dl_data(IBindStatusCallback *t, DWORD f, DWORD n, FORMATETC *fe, STGMEDIUM *m) { (void)t; (void)f; (void)n; (void)fe; (void)m; return E_NOTIMPL; }
static HRESULT STDMETHODCALLTYPE dl_obj(IBindStatusCallback *t, REFIID r, IUnknown *u) { (void)t; (void)r; (void)u; return E_NOTIMPL; }
static HRESULT STDMETHODCALLTYPE dl_progress_cb(IBindStatusCallback *t, ULONG got, ULONG max, ULONG status, LPCWSTR text) {
    dl_progress *d = (dl_progress *)t;
    (void)text;
    const ULONGLONG secs = (GetTickCount64() - d->start) / 1000;
    if (d->mirror && secs >= 20 && got / secs < 150 * 1024) return E_ABORT;
    if (status == BINDSTATUS_DOWNLOADINGDATA && max >= 10u << 20) {   /* las pequeñas acaban enseguida */
        const int pct = (int)((ULONGLONG)got * 100 / max);
        if (pct / 10 != d->last / 10) { d->last = pct; logf_(L"  descargando... %d%% (%lu de %lu MB)", pct, got >> 20, max >> 20); }
    }
    return S_OK;
}
static IBindStatusCallbackVtbl dl_vtbl = { dl_qi, dl_ref, dl_ref, dl_start, dl_prio, dl_low, dl_progress_cb, dl_stop, dl_info, dl_data, dl_obj };

static int download(const wchar_t *url, const wchar_t *to, int mirror) {
    dl_progress d = { { &dl_vtbl }, GetTickCount64(), -1, mirror };
    return SUCCEEDED(URLDownloadToFileW(NULL, url, to, 0, &d.cb));
}

/* Descarga a zip (si no está ya, con el hash correcto) desde el primero de `urls` que funcione (los de
 * antes del último son espejos) y la descomprime en dir: entera, o solo `members` (rutas dentro del zip
 * entre comillas, separadas por espacios). */
static int fetch_tool(const wchar_t *const *urls, int nurls, const char *sha256, const wchar_t *dir, const wchar_t *zip_name, const wchar_t *members) {
    wchar_t zip[MAX_PATH], sys[MAX_PATH], cmd[5 * MAX_PATH];
    char hex[65] = { 0 };
    mkdirs(dir);
    path_join(zip, MAX_PATH, dir, zip_name);
    if (!file_exists(zip) || !hash_file(zip, BCRYPT_SHA256_ALGORITHM, 32, hex, 0) || strcmp(hex, sha256)) {
        int ok = 0;
        for (int i = 0; i < nurls && !ok; i++) {
            const int last = i == nurls - 1;
            logf_(L"  descargando %s ...", urls[i]);
            if (!download(urls[i], zip, !last)) {
                logf_(last ? L"ERROR: no se pudo descargar (¿hay internet?)." : L"  ese servidor falló o iba lento; se prueba con otro.");
                continue;
            }
            ok = hash_file(zip, BCRYPT_SHA256_ALGORITHM, 32, hex, 0) && !strcmp(hex, sha256);
            if (!ok) {
                DeleteFileW(zip);
                logf_(last ? L"ERROR: el archivo descargado no es el esperado (SHA256 distinto); no se usa." : L"  ese servidor falló o iba lento; se prueba con otro.");
            }
        }
        if (!ok) return 0;
    }
    GetSystemDirectoryW(sys, MAX_PATH);
    _snwprintf(cmd, 5 * MAX_PATH, L"\"%s\\tar.exe\" -xf %s %s", sys, zip_name, members ? members : L"");   /* relativas, como en emit_c */
    return run_logged(cmd, dir) == 0;
}

/* Zig pide a las herramientas bajar de sus espejos comunitarios (ziglang.org suele ir lento); la huella
 * SHA256 hace igual de seguro cualquiera. Hasta 4 espejos al azar y ziglang.org al final, de respaldo. */
#define ZIG_MAX_URLS 5
static int zig_urls(const wchar_t *dir, wchar_t urls[ZIG_MAX_URLS][512]) {
    wchar_t list[MAX_PATH];
    char line[512], mirrors[32][400];
    int n = 0, k = 0;
    mkdirs(dir);
    path_join(list, MAX_PATH, dir, L"mirrors.txt");
    srand(GetTickCount());   /* rand() lleva una semilla por hilo: sin esto, el mismo orden para todos */
    FILE *f = SUCCEEDED(URLDownloadToFileW(NULL, ZIG_MIRRORS_URL, list, 0, NULL)) ? _wfopen(list, L"rb") : NULL;
    while (f && n < 32 && fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (!strncmp(line, "https://", 8) && strlen(line) < sizeof mirrors[0] && !strpbrk(line, " \"?#")) strcpy(mirrors[n++], line);
    }
    if (f) fclose(f);
    DeleteFileW(list);
    for (int i = n - 1; i > 0; i--) {   /* al azar, para repartir la carga entre espejos */
        const int j = rand() % (i + 1);
        char t[400]; strcpy(t, mirrors[i]); strcpy(mirrors[i], mirrors[j]); strcpy(mirrors[j], t);
    }
    for (int i = 0; i < n && k < ZIG_MAX_URLS - 1; i++) _snwprintf(urls[k++], 512, L"%hs/" ZIG_FILE L"?source=divaextendrecomp", mirrors[i]);
    wcscpy(urls[k++], ZIG_URL);
    return k;
}

static int ffmpeg_ready(void) {
    wchar_t p[MAX_PATH];
    for (size_t i = 0; i < sizeof FFMPEG_DLLS / sizeof FFMPEG_DLLS[0]; i++) {
        path_join(p, MAX_PATH, g_root, L"build\\game");
        path_join(p, MAX_PATH, p, FFMPEG_DLLS[i]);
        if (!file_exists(p)) return 0;
    }
    return 1;
}

/* Las 4 DLL de FFmpeg y su licencia, junto a diva_extend.exe, que las carga para los vídeos. Sin ellas
 * el juego funciona, pero los vídeos (apertura y demos del título) se ven en negro. No es un error. */
static volatile LONG g_ffmpeg_tried;
static int fetch_ffmpeg(void) {
    InterlockedExchange(&g_ffmpeg_tried, 1);
    if (ffmpeg_ready()) return 1;
    wchar_t dir[MAX_PATH], members[4 * MAX_PATH] = L"", a[MAX_PATH], b[MAX_PATH], game[MAX_PATH];
    path_join(dir, MAX_PATH, g_root, L"tools\\ffmpeg");
    path_join(game, MAX_PATH, g_root, L"build\\game");
    for (size_t i = 0; i < sizeof FFMPEG_DLLS / sizeof FFMPEG_DLLS[0]; i++)
        _snwprintf(members + wcslen(members), 4 * MAX_PATH - wcslen(members), L"\"%s/bin/%s\" ", FFMPEG_NAME, FFMPEG_DLLS[i]);
    wcsncat(members, L"\"" FFMPEG_NAME L"/LICENSE.txt\"", 4 * MAX_PATH - wcslen(members) - 1);
    logf_(L"  FFmpeg para los vídeos (77 MB, LGPL) se descarga de GitHub (BtbN/FFmpeg-Builds).");
    int ok = fetch_tool((const wchar_t *[]){ FFMPEG_URL }, 1, FFMPEG_SHA256, dir, FFMPEG_NAME L".zip", members);
    mkdirs(game);
    for (size_t i = 0; ok && i < sizeof FFMPEG_DLLS / sizeof FFMPEG_DLLS[0]; i++) {
        path_join(a, MAX_PATH, dir, FFMPEG_NAME L"\\bin");
        path_join(a, MAX_PATH, a, FFMPEG_DLLS[i]);
        path_join(b, MAX_PATH, game, FFMPEG_DLLS[i]);
        ok = MoveFileExW(a, b, MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED);
    }
    path_join(a, MAX_PATH, dir, FFMPEG_NAME L"\\LICENSE.txt");
    path_join(b, MAX_PATH, game, L"FFmpeg-LICENSE.txt");
    if (ok) MoveFileExW(a, b, MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED);
    delete_tree(dir);   /* el zip (77 MB) y lo extraído: las DLL ya están en build\game */
    if (!ok) logf_(L"  Aviso: sin FFmpeg, los vídeos del juego se verán en negro. Se intentará otra vez al pulsar JUGAR.");
    return ok;
}

/* ---- actualizaciones (Releases de GitHub) ------------------------------------ */

#define UPDATE_API    L"https://api.github.com/repos/abdiCobos/DivaExtendRecomp/releases/latest"
#define UPDATE_PREFIX "https://github.com/abdiCobos/DivaExtendRecomp/releases/download/"
static wchar_t g_update_tag[32];        /* la versión nueva ("v0.5"), vacía si no hay */
static wchar_t g_update_url[512];
static char g_update_sha[65];

/* El texto de "key" a partir de from. Basta para la respuesta de la API: en estos campos no hay escapes.
 * Devuelve dónde sigue, o NULL (falta, o no es texto: un "digest": null corta la búsqueda). */
static const char *json_str(const char *from, const char *key, char *out, size_t n) {
    char pat[48];
    snprintf(pat, sizeof pat, "\"%s\"", key);
    const char *q = strstr(from, pat);
    if (!q) return NULL;
    q += strlen(pat);
    while (*q == ':' || *q == ' ' || *q == '\t' || *q == '\r' || *q == '\n') q++;
    if (*q != '"') return NULL;
    const char *e = strchr(++q, '"');
    if (!e || (size_t)(e - q) >= n) return NULL;
    memcpy(out, q, (size_t)(e - q));
    out[e - q] = 0;
    return e + 1;
}

/* Pregunta a GitHub por el último Release. 1 si es más nuevo que este launcher y trae un .zip con su
 * SHA256 (sin huella no se ofrece). DIVAEX_UPDATE_API cambia la dirección (pruebas con un servidor local). */
static int update_check(void) {
    if (!strcmp(DIVAEX_VERSION, "dev")) return 0;
    wchar_t api[600], dir[MAX_PATH], json_path[MAX_PATH];
    const DWORD custom = GetEnvironmentVariableW(L"DIVAEX_UPDATE_API", api, 512);
    if (!custom || custom >= 512) wcscpy(api, UPDATE_API);
    _snwprintf(api + wcslen(api), 600 - wcslen(api), L"?t=%llu", GetTickCount64());   /* sin la caché de Windows */
    path_join(dir, MAX_PATH, g_root, L"build\\update");
    mkdirs(dir);
    path_join(json_path, MAX_PATH, dir, L"latest.json");
    if (FAILED(URLDownloadToFileW(NULL, api, json_path, 0, NULL))) return 0;
    size_t n;
    char *json = slurp(json_path, &n);
    DeleteFileW(json_path);
    if (!json) return 0;
    char tag[32], digest[80], url[512];
    int ok = json_str(json, "tag_name", tag, sizeof tag) && version_cmp(tag, DIVAEX_VERSION) > 0;
    const char *at = json;
    int found = 0;
    while (ok && (at = json_str(at, "digest", digest, sizeof digest)) && (at = json_str(at, "browser_download_url", url, sizeof url))) {
        const size_t ul = strlen(url);
        if (ul > 4 && !_stricmp(url + ul - 4, ".zip") && !strncmp(digest, "sha256:", 7) && strlen(digest) == 71) { found = 1; break; }
    }
    free(json);
    /* solo de los Releases de este repositorio, salvo en pruebas */
    if (!ok || !found || (!custom && strncmp(url, UPDATE_PREFIX, strlen(UPDATE_PREFIX)))) return 0;
    MultiByteToWideChar(CP_UTF8, 0, tag, -1, g_update_tag, 32);
    MultiByteToWideChar(CP_UTF8, 0, url, -1, g_update_url, 512);
    strcpy(g_update_sha, digest + 7);
    return 1;
}

static DWORD WINAPI update_check_thread(LPVOID arg) {
    (void)arg;
    if (update_check()) PostMessageW(g_wnd, WM_APP_UPDATE, 0, 0);
    return 0;
}

/* Copia from encima de to, carpetas incluidas. Un archivo en uso (el exe del launcher, o SDL3.dll, que
 * carga para el mando) no se puede sobrescribir, pero sí renombrar: queda como .old y delete_old lo
 * borra al volver a abrir. */
static int copy_tree(const wchar_t *from, const wchar_t *to) {
    wchar_t pat[MAX_PATH], a[MAX_PATH], b[MAX_PATH];
    WIN32_FIND_DATAW fd;
    mkdirs(to);
    path_join(pat, MAX_PATH, from, L"*");
    HANDLE h = FindFirstFileW(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    int ok = 1;
    do {
        if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
        path_join(a, MAX_PATH, from, fd.cFileName);
        path_join(b, MAX_PATH, to, fd.cFileName);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ok &= copy_tree(a, b);
        else if (!CopyFileW(a, b, FALSE)) {
            wchar_t old[MAX_PATH + 8];
            _snwprintf(old, MAX_PATH + 8, L"%s.old", b);
            if (!MoveFileExW(b, old, MOVEFILE_REPLACE_EXISTING)) { logf_(L"ERROR: no se pudo copiar %s.", b); ok = 0; }
            else if (!CopyFileW(a, b, FALSE)) {   /* vuelve el que había: si no, delete_old lo borraría */
                MoveFileExW(old, b, 0);
                logf_(L"ERROR: no se pudo copiar %s.", b);
                ok = 0;
            }
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return ok;
}

/* Borra los .old que dejó una actualización en `dir` y sus carpetas. El launcher viejo puede tardar
 * un poco en cerrar y soltar su exe. */
static void delete_old(const wchar_t *dir) {
    wchar_t pat[MAX_PATH], p[MAX_PATH];
    WIN32_FIND_DATAW fd;
    path_join(pat, MAX_PATH, dir, L"*");
    HANDLE h = FindFirstFileW(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (fd.cFileName[0] == L'.') continue;
        path_join(p, MAX_PATH, dir, fd.cFileName);
        const size_t n = wcslen(fd.cFileName);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {   /* sin .old nuestros: <raíz>\game (el juego) y <raíz>\tools (Zig, miles de archivos) */
            if (dir != g_root || (_wcsicmp(fd.cFileName, L"game") && _wcsicmp(fd.cFileName, L"tools"))) delete_old(p);
        }
        else if (n > 4 && !_wcsicmp(fd.cFileName + n - 4, L".old"))
            for (int k = 0; k < 20 && !DeleteFileW(p); k++) Sleep(100);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

static void delete_tree(const wchar_t *dir) {
    wchar_t from[MAX_PATH + 1] = { 0 };   /* SHFileOperation quiere dos ceros al final */
    wcsncpy(from, dir, MAX_PATH - 1);
    SHFILEOPSTRUCTW op = { 0 };
    op.wFunc = FO_DELETE; op.pFrom = from; op.fFlags = FOF_NO_UI;
    SHFileOperationW(&op);
}

/* Descarga el zip de g_update_url, lo comprueba con su SHA256 y lo copia encima de la carpeta del
 * launcher. El exe en uso no se puede sobrescribir, pero sí renombrar: queda como .old y se borra al
 * volver a abrir. Lo demás (game\, build\obj, settings.ini, partidas) no viene en el zip y no se toca. */
static int update_install(void) {
    wchar_t dir[MAX_PATH], zip[MAX_PATH], unz[MAX_PATH], src[MAX_PATH], self[MAX_PATH], old[MAX_PATH + 8], sys[MAX_PATH], cmd[3 * MAX_PATH];
    char hex[65];
    path_join(dir, MAX_PATH, g_root, L"build\\update");
    delete_tree(dir);
    path_join(unz, MAX_PATH, dir, L"nuevo");
    mkdirs(unz);
    path_join(zip, MAX_PATH, dir, L"paquete.zip");
    logf_(L"Descargando %s...", g_update_url);
    if (!download(g_update_url, zip, 0)) { logf_(L"ERROR: no se pudo descargar (¿hay internet?)."); return 0; }
    if (!hash_file(zip, BCRYPT_SHA256_ALGORITHM, 32, hex, 0) || _stricmp(hex, g_update_sha)) {
        logf_(L"ERROR: la descarga no coincide con la huella de GitHub; no se instala.");
        return 0;
    }
    GetSystemDirectoryW(sys, MAX_PATH);
    _snwprintf(cmd, 3 * MAX_PATH, L"\"%s\\tar.exe\" -xf paquete.zip -C nuevo", sys);   /* relativas, como en emit_c */
    if (run_logged(cmd, dir) != 0) { logf_(L"ERROR: falló la extracción."); return 0; }
    path_join(src, MAX_PATH, unz, L"DivaExtendRecomp");
    path_join(cmd, MAX_PATH, src, L"DivaExtendRecomp.exe");
    if (!file_exists(cmd)) { logf_(L"ERROR: el zip no trae DivaExtendRecomp.exe."); return 0; }
    GetModuleFileNameW(NULL, self, MAX_PATH);
    _snwprintf(old, MAX_PATH + 8, L"%s.old", self);
    if (!MoveFileExW(self, old, MOVEFILE_REPLACE_EXISTING)) { logf_(L"ERROR: no se pudo apartar el launcher en uso."); return 0; }
    /* sdk\ viene entero en el zip: sin borrarlo antes, un objeto del host que una versión quite o renombre
     * se quedaría y se enlazaría junto al nuevo (símbolos repetidos: el juego no volvería a enlazar) */
    /* Se aparta (no se borra) para devolverlo si la copia falla: sin sdk\lib el launcher ya no se reconoce. */
    wchar_t sdk[MAX_PATH], prev[MAX_PATH];
    path_join(sdk, MAX_PATH, g_root, L"sdk");
    path_join(prev, MAX_PATH, g_root, L"sdk.prev");
    delete_tree(prev);
    if (GetFileAttributesW(sdk) != INVALID_FILE_ATTRIBUTES && !MoveFileExW(sdk, prev, 0)) {
        logf_(L"ERROR: no se pudo copiar %s.", sdk);
        MoveFileExW(old, self, 0);
        return 0;
    }
    if (!copy_tree(src, g_root)) {   /* vuelven el sdk y el launcher de antes, que van juntos */
        delete_tree(sdk);
        MoveFileExW(prev, sdk, 0);
        MoveFileExW(old, self, MOVEFILE_REPLACE_EXISTING);
        return 0;
    }
    delete_tree(prev);
    delete_tree(dir);
    logf_(L"Instalada la versión %s. Reiniciando...", g_update_tag);
    return 1;
}

static DWORD WINAPI update_thread(LPVOID arg) {
    (void)arg;
    PostMessageW(g_wnd, WM_APP_DONE, update_install() ? 6 : 7, 0);
    return 0;
}

/* allegrexrecomp emit con los hooks de sdk\hooks.txt (los mismos que usa scripts\regen.ps1), en build\generated. Lo
 * que sale igual que estaba conserva su fecha, así que no se compila otra vez. Con rutas relativas: el programa no
 * entiende las que llevan letras de fuera de la página de códigos de Windows. */
static int emit_c(void) {
    wchar_t hooks[MAX_PATH], out[MAX_PATH];
    static wchar_t cmd[8192];
    path_join(hooks, MAX_PATH, g_root, L"sdk\\hooks.txt");
    path_join(out, MAX_PATH, g_root, L"build\\generated");
    mkdirs(out);
    int n = _snwprintf(cmd, 8192, L"\"%s\\bin\\allegrexrecomp.exe\" emit game\\jp\\PSP_GAME\\SYSDIR\\NPJH50465_EBOOT.reloc.elf build\\generated divaex", g_root);
    FILE *f = _wfopen(hooks, L"r");
    if (!f) { logf_(L"ERROR: falta sdk\\hooks.txt."); return 0; }
    char line[256];
    while (fgets(line, sizeof line, f) && n < 8000) {
        char *c = strchr(line, '#'); if (c) *c = 0;
        char addr[16] = "";
        if (sscanf(line, " %15[0-9A-Fa-f]", addr) == 1) n += _snwprintf(cmd + n, 8192 - n, L" --hook %S", addr);
    }
    fclose(f);
    return run_logged(cmd, g_root) == 0;
}

/* Añade a out la huella de <dir>\<name> (64 bits: basta para notar un cambio). */
static int stamp_file(const wchar_t *dir, const wchar_t *name, char *out, size_t n) {
    wchar_t p[MAX_PATH];
    char hex[65];
    path_join(p, MAX_PATH, dir, name);
    if (!hash_file(p, BCRYPT_SHA256_ALGORITHM, 32, hex, 0)) return 0;
    snprintf(out + strlen(out), n - strlen(out), " %.16s", hex);
    return 1;
}

/* La de cada archivo de <raíz>\rel. */
static int stamp_dir(const wchar_t *rel, char *out, size_t n) {
    wchar_t dir[MAX_PATH], pat[MAX_PATH];
    path_join(dir, MAX_PATH, g_root, rel);
    path_join(pat, MAX_PATH, dir, L"*");
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    int ok = 1;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) ok = stamp_file(dir, fd.cFileName, out, n);
    } while (ok && FindNextFileW(h, &fd));
    FindClose(h);
    return ok;
}

/* Lo que decide el C generado, además del EBOOT: la lista de hooks y allegrexrecomp. */
static int emit_stamp(char *out, size_t n) {
    return stamp_file(g_root, L"sdk\\hooks.txt", out, n) && stamp_file(g_root, L"bin\\allegrexrecomp.exe", out, n);
}

/* Huella de lo que trae el paquete y una actualización puede cambiar bajo un juego ya preparado: el runtime, el host,
 * las cabeceras y lo de emit_stamp. Va en build\game\sdk.txt al enlazar; si cambia, JUGAR pone el juego al día
 * (update_game). No sirve la fecha, porque al descomprimir el zip los archivos conservan la del paquete, que puede
 * ser anterior a la del exe. */
static int sdk_stamp(char *out, size_t n) {
    out[0] = 0;
    return stamp_file(g_root, L"sdk\\lib\\libpsprecomp.a", out, n) && stamp_dir(L"sdk\\host", out, n) &&
           stamp_dir(L"sdk\\include\\psprecomp", out, n) && emit_stamp(out, n);
}

static void sdk_stamp_path(wchar_t *out) { path_join(out, MAX_PATH, g_root, L"build\\game\\sdk.txt"); }

/* 1 si las huellas `now` no son las del juego enlazado (o no hay sdk.txt: paquetes 0.1 a 0.3). */
static int stamp_changed(const char *now) {
    wchar_t p[MAX_PATH];
    sdk_stamp_path(p);
    char *was = slurp(p, NULL);
    const int changed = !was || !strstr(was, now);
    free(was);
    return changed;
}
static int sdk_changed(void) { char now[1024]; return package_mode() && sdk_stamp(now, sizeof now) && stamp_changed(now); }
static int emit_changed(void) { char now[64] = ""; return package_mode() && emit_stamp(now, sizeof now) && stamp_changed(now); }

/* Si una actualización cambia las cabeceras del runtime (el paquete trae solo las que incluye el C generado), hay que
 * compilarlo entero otra vez: un .o hecho con otra forma de la memoria o del despachador fallaría sin avisar. Sus
 * huellas se guardan en <dir>\sdk_inc.txt antes de compilar: si se corta, la próxima vez sigue donde iba. */
static void check_headers(const wchar_t *rel, const wchar_t *obj, const wchar_t *dir) {
    char now[1024] = "", hex[17] = "";
    wchar_t p[MAX_PATH], stamp[MAX_PATH];
    if (!stamp_dir(rel, now, sizeof now)) return;
    path_join(stamp, MAX_PATH, dir, L"sdk_inc.txt");
    char *was = slurp(stamp, NULL);
    int same = was != NULL;   /* una a una: hasta la 0.11.0 estaban las de todas las cabeceras */
    for (const char *c = now; same && *c; c += 17) { memcpy(hex, c + 1, 16); same = strstr(was, hex) != NULL; }
    free(was);
    if (same) return;
    WIN32_FIND_DATAW fd;
    int n = 0;
    path_join(p, MAX_PATH, obj, L"*.o");
    HANDLE h = FindFirstFileW(p, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do { path_join(p, MAX_PATH, obj, fd.cFileName); n += DeleteFileW(p); } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    if (n) logf_(L"  las cabeceras del runtime cambiaron: se compila todo de nuevo (unos minutos).");
    FILE *f = _wfopen(stamp, L"wb");
    if (f) { fputs(now, f); fclose(f); }
}

/* Zig: el del paquete (tools\\zig) o, al desarrollar, el del toolchain de Python (pip ziglang). */
static void zig_path(wchar_t *out) {
    path_join(out, MAX_PATH, g_root, ZIG_DIR L"\\zig.exe");
    if (file_exists(out) || package_mode()) return;
    wchar_t la[MAX_PATH];
    if (GetEnvironmentVariableW(L"LOCALAPPDATA", la, MAX_PATH))
        path_join(out, MAX_PATH, la, L"DivaExtendRecomp\\toolchain\\Lib\\site-packages\\ziglang\\zig.exe");
}

/* Compila cada .c de gen (names) a su .o en obj con Zig, en paralelo. extra: opciones para otra plataforma
 * (Android); half: solo la mitad de los núcleos. Un .o más nuevo que su .c se salta. */
static int compile_dir(const wchar_t *gen, const wchar_t *obj, const wchar_t *inc, const wchar_t *extra, int half,
                       wchar_t (*names)[64], int total) {
    wchar_t zig[MAX_PATH];
    zig_path(zig);
    SYSTEM_INFO si; GetSystemInfo(&si);
    int jobs = (int)si.dwNumberOfProcessors;
    if (half) jobs /= 2;
    if (jobs < 1) jobs = 1;
    if (jobs > 16) jobs = 16;
    HANDLE run[16]; int run_idx[16], nrun = 0, next = 0, done = 0, failed = -1, last_pct = -1;
    while ((next < total || nrun) && failed < 0) {
        while (nrun < jobs && next < total) {
            const int i = next++;
            wchar_t src[MAX_PATH], o[MAX_PATH], cmd[4 * MAX_PATH];
            path_join(src, MAX_PATH, gen, names[i]);
            path_join(o, MAX_PATH, obj, names[i]);
            wcscpy(o + wcslen(o) - 1, L"o");   /* .c -> .o */
            WIN32_FILE_ATTRIBUTE_DATA as, ao;   /* ya compilado y más nuevo que su .c: se salta */
            if (GetFileAttributesExW(o, GetFileExInfoStandard, &ao) && GetFileAttributesExW(src, GetFileExInfoStandard, &as) &&
                CompareFileTime(&ao.ftLastWriteTime, &as.ftLastWriteTime) > 0) { done++; continue; }
            _snwprintf(cmd, 4 * MAX_PATH,
                       L"\"%s\" cc -O2 -w -std=gnu11 -fno-sanitize=undefined -fwrapv -fno-strict-aliasing -DNDEBUG "
                       L"-DPSPRECOMP_REAL_THREADS=1 -DPSPRECOMP_FAST_MEMORY %s -I\"%s\" -I\"%s\" -c \"%s\" -o \"%s\"",
                       zig, extra, gen, inc, src, o);
            STARTUPINFOW st = { sizeof st };
            PROCESS_INFORMATION pi;
            if (!CreateProcessW(NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS, NULL, g_root, &st, &pi)) {
                logf_(L"ERROR: no se pudo ejecutar Zig."); failed = i; break;
            }
            CloseHandle(pi.hThread);
            run[nrun] = pi.hProcess; run_idx[nrun] = i; nrun++;
        }
        if (!nrun) break;
        const DWORD w = WaitForMultipleObjects((DWORD)nrun, run, FALSE, INFINITE);
        const int k = (int)(w - WAIT_OBJECT_0);
        if (k < 0 || k >= nrun) { failed = 0; break; }
        DWORD code = 1;
        GetExitCodeProcess(run[k], &code);
        CloseHandle(run[k]);
        if (code) failed = run_idx[k];
        run[k] = run[nrun - 1]; run_idx[k] = run_idx[nrun - 1]; nrun--;
        done++;
        const int pct = done * 100 / total;
        if (pct / 10 != last_pct / 10) { last_pct = pct; logf_(L"  compilando... %d%% (%d de %d)", pct, done, total); }
    }
    for (int k = 0; k < nrun; k++) { WaitForSingleObject(run[k], INFINITE); CloseHandle(run[k]); }
    if (failed >= 0) {
        logf_(L"ERROR: falló la compilación de %s.", names[failed]);
        return 0;
    }
    return 1;
}

/* Compila cada build\generated\*.c a build\obj\*.o con Zig, en paralelo (uno por núcleo), y
 * enlaza build\game\diva_extend.exe con el runtime y los objetos del host del paquete. */
static int compile_game(void) {
    wchar_t zig[MAX_PATH], gen[MAX_PATH], obj[MAX_PATH], inc[MAX_PATH], pat[MAX_PATH], exe_dir[MAX_PATH];
    path_join(zig, MAX_PATH, g_root, ZIG_DIR L"\\zig.exe");
    path_join(gen, MAX_PATH, g_root, L"build\\generated");
    path_join(obj, MAX_PATH, g_root, L"build\\obj");
    path_join(inc, MAX_PATH, g_root, L"sdk\\include");
    path_join(exe_dir, MAX_PATH, g_root, L"build\\game");
    mkdirs(obj); mkdirs(exe_dir);
    check_headers(L"sdk\\include\\psprecomp", obj, exe_dir);
    /* la lista de archivos */
    static wchar_t names[1024][64];
    int total = 0;
    path_join(pat, MAX_PATH, gen, L"*.c");
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) { logf_(L"ERROR: no hay C generado en build\\generated."); return 0; }
    do { if (total < 1024) wcsncpy(names[total++], fd.cFileName, 63); } while (FindNextFileW(h, &fd));
    FindClose(h);

    if (!compile_dir(gen, obj, inc, L"", 0, names, total)) return 0;

    /* enlace: la lista va en un archivo de respuesta (con / : clang trata \ como escape ahí) */
    wchar_t rsp[MAX_PATH], exe[MAX_PATH], cmd[4 * MAX_PATH];
    path_join(rsp, MAX_PATH, g_root, L"build\\link.rsp");
    path_join(exe, MAX_PATH, exe_dir, L"diva_extend.exe");
    FILE *r = _wfopen(rsp, L"w");
    if (!r) return 0;
    char u8[1024];
    #define RSP_PATH(w) do { WideCharToMultiByte(CP_UTF8, 0, (w), -1, u8, sizeof u8, NULL, NULL); \
        for (char *c = u8; *c; c++) if (*c == '\\') *c = '/'; fprintf(r, "\"%s\"\n", u8); } while (0)
    for (int i = 0; i < total; i++) { wchar_t o[MAX_PATH]; path_join(o, MAX_PATH, obj, names[i]); wcscpy(o + wcslen(o) - 1, L"o"); RSP_PATH(o); }
    wchar_t host[MAX_PATH];
    path_join(pat, MAX_PATH, g_root, L"sdk\\host\\*.obj");
    h = FindFirstFileW(pat, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do { path_join(host, MAX_PATH, g_root, L"sdk\\host"); path_join(host, MAX_PATH, host, fd.cFileName); RSP_PATH(host); } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    path_join(host, MAX_PATH, g_root, L"sdk\\host\\icono.res");   /* el ícono del juego */
    if (file_exists(host)) RSP_PATH(host);
    path_join(host, MAX_PATH, g_root, L"sdk\\lib\\libpsprecomp.a"); RSP_PATH(host);
    #undef RSP_PATH
    fputs("-lwinmm -lgdi32 -luser32 -ldbghelp -lxinput9_1_0 -lws2_32 -liphlpapi -lopengl32 -lkernel32 -lwinspool "
          "-lshell32 -lole32 -loleaut32 -luuid -lcomdlg32 -ladvapi32\n", r);
    fclose(r);
    logf_(L"  enlazando...");
    /* -s: sin diva_extend.pdb (155 MB de símbolos que el jugador no usa); se borra el de versiones anteriores. */
    wchar_t pdb[MAX_PATH];
    path_join(pdb, MAX_PATH, exe_dir, L"diva_extend.pdb");
    DeleteFileW(pdb);
    _snwprintf(cmd, 4 * MAX_PATH, L"\"%s\" cc -O2 -s -Wl,--stack,67108864 @\"%s\" -o \"%s\"", zig, rsp, exe);
    if (run_logged(cmd, g_root) != 0 || !file_exists(exe)) return 0;
    char stamp[1024];
    if (sdk_stamp(stamp, sizeof stamp)) {
        sdk_stamp_path(rsp);
        FILE *sf = _wfopen(rsp, L"wb");
        if (sf) { fputs(stamp, sf); fclose(sf); }
    }
    return 1;
}

/* Pone el juego ya preparado al día con lo que trajo una actualización (sdk_changed): genera el C otra vez si cambian
 * los hooks o allegrexrecomp, compila lo que haya cambiado y enlaza. */
static int update_game(void) { return (!emit_changed() || emit_c()) && compile_game() && !sdk_changed(); }

static int link_tree(const wchar_t *from, const wchar_t *to);
static int game_ready(void);

/* ---- exportar para Android ---------------------------------------------- */

/* Con el juego preparado, deja en dest todo lo que la app de Android necesita: el C del juego compilado
 * para arm64 (lib\libdivagame.so), game\jp, los idiomas armados y las partidas. El .so no usa nada de la
 * biblioteca de C (solo el runtime), así que Zig lo hace sin el NDK; pide libdivart.so, el runtime que
 * lleva la APK, con un .so vacío de ese nombre al enlazar. Ver docs/android.md. */
static void prune_langs(void);
static int export_android(const wchar_t *dest) {
    wchar_t zig[MAX_PATH], gen[MAX_PATH], obj[MAX_PATH], inc[MAX_PATH], pat[MAX_PATH], p[MAX_PATH], q[MAX_PATH];
    zig_path(zig);
    path_join(gen, MAX_PATH, g_root, L"build\\generated");
    path_join(obj, MAX_PATH, g_root, L"build\\obj-android");
    path_join(inc, MAX_PATH, g_root, L"sdk\\include");
    if (!package_mode()) path_join(inc, MAX_PATH, g_root, L"refs\\Rhalekey_psprecomp-diva\\include");
    if (!game_ready()) { logf_(L"ERROR: primero prepara el juego."); return 0; }
    if (!file_exists(zig)) { logf_(L"ERROR: falta Zig (%s).", zig); return 0; }
    mkdirs(obj);

    if (emit_changed() && !emit_c()) { logf_(L"ERROR: falló la generación de C."); return 0; }   /* actualizado y aún sin JUGAR */
    check_headers(package_mode() ? L"sdk\\include\\psprecomp" : L"refs\\Rhalekey_psprecomp-diva\\include\\psprecomp", obj, obj);

    static wchar_t names[1024][64];
    int total = 0;
    path_join(pat, MAX_PATH, gen, L"*.c");
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) { logf_(L"ERROR: no hay C generado en build\\generated."); return 0; }
    do { if (total < 1024) wcsncpy(names[total++], fd.cFileName, 63); } while (FindNextFileW(h, &fd));
    FindClose(h);

    logf_(L"Compilando el juego para Android (arm64): unos minutos la primera vez...");
    /* glibc o bionic da igual: el C del juego no llama a la biblioteca de C */
    if (!compile_dir(gen, obj, inc, L"-target aarch64-linux-gnu.2.31 -fPIC", 0, names, total)) return 0;

    /* el runtime de la APK, vacío: solo para que libdivagame.so lo pida (DT_NEEDED) */
    wchar_t stub_c[MAX_PATH], stub[MAX_PATH], cmd[4 * MAX_PATH];
    path_join(stub_c, MAX_PATH, obj, L"divart_stub.c");
    path_join(stub, MAX_PATH, obj, L"libdivart.so");
    FILE *sf = _wfopen(stub_c, L"wb");
    if (!sf) return 0;
    fputs("/* vacío: ver export_android en launcher.c */\n", sf);
    fclose(sf);
    _snwprintf(cmd, 4 * MAX_PATH, L"\"%s\" cc -target aarch64-linux-android -shared -nostdlib -Wl,-soname,libdivart.so \"%s\" -o \"%s\"",
               zig, stub_c, stub);
    if (run_logged(cmd, g_root) != 0) { logf_(L"ERROR: no se pudo crear libdivart.so."); return 0; }

    wchar_t lib_dir[MAX_PATH], so[MAX_PATH], rsp[MAX_PATH];
    path_join(lib_dir, MAX_PATH, dest, L"lib");
    mkdirs(lib_dir);
    path_join(so, MAX_PATH, lib_dir, L"libdivagame.so");
    path_join(rsp, MAX_PATH, obj, L"link.rsp");
    FILE *r = _wfopen(rsp, L"w");
    if (!r) return 0;
    char u8[1024];
    for (int i = 0; i < total; i++) {
        path_join(p, MAX_PATH, obj, names[i]);
        wcscpy(p + wcslen(p) - 1, L"o");
        WideCharToMultiByte(CP_UTF8, 0, p, -1, u8, sizeof u8, NULL, NULL);
        for (char *c = u8; *c; c++) if (*c == '\\') *c = '/';
        fprintf(r, "\"%s\"\n", u8);
    }
    fclose(r);
    logf_(L"  enlazando libdivagame.so...");
    _snwprintf(cmd, 4 * MAX_PATH,
               L"\"%s\" cc -target aarch64-linux-android -shared -nostdlib -s -Wl,-z,undefs -Wl,-soname,libdivagame.so "
               L"@\"%s\" -Wl,--no-as-needed \"%s\" -o \"%s\"", zig, rsp, stub, so);
    if (run_logged(cmd, g_root) != 0 || !file_exists(so)) { logf_(L"ERROR: falló el enlace de libdivagame.so."); return 0; }

    /* los datos: enlaces duros si dest está en el mismo disco (no ocupan más), si no, copias */
    logf_(L"  copiando los datos del juego (1,7 GB si es otro disco)...");
    path_join(p, MAX_PATH, g_root, L"game\\jp");
    path_join(q, MAX_PATH, dest, L"game\\jp");
    if (!link_tree(p, q)) return 0;
    prune_langs();   /* sin los archivos iguales a los de game\jp: en el teléfono serían copias enteras */
    /* los idiomas incluidos (lang\<código>.txt, ~20 MB) y, de los de fans (~500 MB), solo el elegido */
    path_join(pat, MAX_PATH, g_root, L"game\\lang\\*");
    h = FindFirstFileW(pat, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        int ok = 1;
        do {
            if (fd.cFileName[0] == L'.' || !(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
            wchar_t txt[MAX_PATH], sel[64];
            _snwprintf(txt, MAX_PATH, L"%s\\lang\\%s.txt", g_root, fd.cFileName);
            MultiByteToWideChar(CP_UTF8, 0, g_settings.lang, -1, sel, 64);
            if (!file_exists(txt) && wcscmp(fd.cFileName, sel)) { logf_(L"  sin el idioma de fans %s", fd.cFileName); continue; }
            _snwprintf(p, MAX_PATH, L"%s\\game\\lang\\%s", g_root, fd.cFileName);
            _snwprintf(q, MAX_PATH, L"%s\\game\\lang\\%s", dest, fd.cFileName);
            ok = link_tree(p, q);
        } while (ok && FindNextFileW(h, &fd));
        FindClose(h);
        if (!ok) return 0;
    }
    path_join(p, MAX_PATH, g_root, L"game\\data");   /* las partidas: copia, no enlace, para no compartirlas */
    path_join(q, MAX_PATH, dest, L"game\\data");
    if (!copy_tree(p, q)) { logf_(L"  (no se pudieron copiar las partidas)"); return 0; }

    path_join(p, MAX_PATH, dest, L"android.txt");
    FILE *t = _wfopen(p, L"wb");
    if (t) {
        fprintf(t, "DivaExtendRecomp %s para Android (arm64)\n"
                   "Copia esta carpeta entera a la memoria interna del teléfono con el nombre DivaExtendRecomp\n"
                   "(junto a Download y DCIM). Al abrir la app por primera vez, dale «Acceso a todos los archivos».\n"
                   "El idioma, la escala y demás ajustes son los de game/data/settings.ini (los del launcher).\n"
                   "Contiene tu copia del juego: no la compartas.\n\n"
                   "Copy this whole folder to the phone's internal storage as DivaExtendRecomp (next to Download\n"
                   "and DCIM). The first time you open the app, give it \"All files access\".\n"
                   "It holds your copy of the game: do not share it.\n", DIVAEX_VERSION);
        fclose(t);
    }
    logf_(L"Listo: %s", dest);
    return 1;
}

/* ---- preparar el juego (hilo de trabajo) -------------------------------- */

static int build_builtin_langs(int only_stale);

/* Huella de la ISO con la que se preparó el juego (ruta, tamaño y fecha; el SHA1 de 1 GB tarda). Lo demás que decide
 * el resultado lo pone al día JUGAR si una actualización lo cambia (sdk.txt). En build\prepared.txt al terminar. */
static int prepare_stamp(char *out, size_t n) {
    char iso[MAX_PATH * 3];
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (!GetFileAttributesExW(g_iso_path, GetFileExInfoStandard, &a)) return 0;
    WideCharToMultiByte(CP_UTF8, 0, g_iso_path, -1, iso, sizeof iso, NULL, NULL);
    snprintf(out, n, "iso=%s|%lu%08lX|%08lX%08lX\n", iso, a.nFileSizeHigh, a.nFileSizeLow,
             a.ftLastWriteTime.dwHighDateTime, a.ftLastWriteTime.dwLowDateTime);
    return 1;
}

static void prepare_stamp_path(wchar_t *out) { path_join(out, MAX_PATH, g_root, L"build\\prepared.txt"); }

/* 1 si el juego está preparado con esta misma ISO. */
static int prepare_up_to_date(void) {
    char now[MAX_PATH * 3 + 256], was[sizeof now] = "";
    wchar_t p[MAX_PATH];
    if (!game_ready() || !g_iso_path[0] || !prepare_stamp(now, sizeof now)) return 0;
    prepare_stamp_path(p);
    FILE *f = _wfopen(p, L"rb");
    if (f) { was[fread(was, 1, sizeof was - 1, f)] = 0; fclose(f); }
    return !strncmp(now, was, strlen(now));   /* hasta la 0.11.0 llevaba dos líneas más */
}

/* Una ISO traducida o modificada se prepara con ella si es este juego y su código es el japonés (ver
 * extend_iso.h). El C se genera de su EBOOT, así que las 5 instrucciones quedan como las dejó la
 * traducción. Los textos y los CPK son los suyos. */
static int iso_extract_file(const wchar_t *iso, const char *path, const wchar_t *dst);

static int code_is_extend(const wchar_t *rel) {
    wchar_t tmp[MAX_PATH];
    wcscpy(tmp, rel); wcsncat(tmp, L".code", MAX_PATH - wcslen(tmp) - 1);
    FILE *f = _wfopen(rel, L"rb");
    if (!f) return 0;
    uint8_t *code = (uint8_t *)malloc(CODE_SIZE);
    int ok = code && !_fseeki64(f, 0x100, SEEK_SET) && fread(code, 1, CODE_SIZE, f) == CODE_SIZE;
    fclose(f);
    if (ok) {
        extend_code_mask(code);
        FILE *o = _wfopen(tmp, L"wb");
        ok = o && fwrite(code, 1, CODE_SIZE, o) == CODE_SIZE;
        if (o) fclose(o);
    }
    free(code);
    char hex[65] = { 0 };
    ok = ok && hash_file(tmp, BCRYPT_SHA256_ALGORITHM, 32, hex, 0) && !_stricmp(hex, CODE_SHA256);
    DeleteFileW(tmp);
    return ok;
}

static int is_elf(const wchar_t *path) {
    uint8_t magic[4] = { 0 };
    FILE *f = _wfopen(path, L"rb");
    if (f) { if (fread(magic, 1, 4, f) != 4) magic[0] = 0; fclose(f); }
    return !memcmp(magic, "\x7f" "ELF", 4);
}

/* Antes de tocar game\jp: 1 es extend con el código japonés, 0 no es este juego, -1 cambia el código. */
static int modded_iso(const wchar_t *iso) {
    wchar_t dir[MAX_PATH], sfo[MAX_PATH], eb[MAX_PATH], rel[MAX_PATH];
    path_join(dir, MAX_PATH, g_root, L"game\\data\\launcher");
    mkdirs(dir);
    path_join(sfo, MAX_PATH, dir, L"PARAM.SFO.tmp");
    path_join(eb, MAX_PATH, dir, L"EBOOT.BIN.tmp");
    path_join(rel, MAX_PATH, dir, L"EBOOT.reloc.tmp");
    int r = 0;
    if (iso_extract_file(iso, "PSP_GAME/PARAM.SFO", sfo)) {   /* el Title ID */
        char b[4096];
        FILE *f = _wfopen(sfo, L"rb");
        const size_t n = f ? fread(b, 1, sizeof b, f) : 0;
        if (f) fclose(f);
        for (size_t i = 0; i + 9 <= n && !r; i++) r = !memcmp(b + i, "NPJH50465", 9);
    }
    DeleteFileW(sfo);
    /* un EBOOT cifrado va firmado por Sony: su código se comprueba después de descifrarlo */
    if (r && iso_extract_file(iso, "PSP_GAME/SYSDIR/EBOOT.BIN", eb) && is_elf(eb))
        r = relocate_prx(eb, rel) && code_is_extend(rel) ? 1 : -1;
    DeleteFileW(eb); DeleteFileW(rel);
    return r;
}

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
    const int modded = extend_known_sha1(hex) ? 0 : modded_iso(g_iso_path);
    if (!extend_known_sha1(hex) && modded <= 0) {
        wchar_t wh[41]; MultiByteToWideChar(CP_ACP, 0, hex, -1, wh, 41);
        logf_(L"ERROR: esta ISO no es NPJH50465 v1.01 (SHA1 %s). El port solo admite esa versión.", wh);
        /* líneas cortas: el registro corta cada una a 332 px */
        if (modded < 0) {
            logf_(L"  Es una ISO modificada que cambia el código");
            logf_(L"  del juego. Prepara con la japonesa original");
            logf_(L"  y arrastra esta a la ventana como idioma.");
        }
        goto done;
    }
    logf_(modded ? L"  ISO traducida o modificada: se prepara con ella." : L"  ISO correcta (NPJH50465 v1.01).");

    logf_(L"[2/6] Extrayendo la ISO en game\\jp...");
    {   /* hasta acabar, ya no está al día: una preparación cortada no debe darse por buena */
        wchar_t sp[MAX_PATH];
        prepare_stamp_path(sp);
        DeleteFileW(sp);
    }
    if (!extract_iso(g_iso_path, jp)) { logf_(L"ERROR: falló la extracción."); goto done; }
    {
        wchar_t base[MAX_PATH];
        path_join(base, MAX_PATH, g_root, L"game\\data\\launcher");
        mkdirs(base);
        path_join(base, MAX_PATH, base, L"base.txt");
        DeleteFileW(base);
        if (modded) {   /* el nombre del archivo, sin la extensión */
            const wchar_t *n = wcsrchr(g_iso_path, L'\\');
            char u8[192];
            WideCharToMultiByte(CP_UTF8, 0, n ? n + 1 : g_iso_path, -1, u8, sizeof u8, NULL, NULL);
            char *dot = strrchr(u8, '.');
            if (dot) *dot = 0;
            FILE *f = _wfopen(base, L"wb");
            if (f) { fputs(u8, f); fclose(f); }
        }
        g_base_read = 0;
    }

    logf_(L"[3/6] Descifrando el EBOOT...");
    const int pkg = package_mode();
    path_join(tool, MAX_PATH, g_root, L"build\\prxdec\\prxdec.exe");
    #define SYSDIR_REL L"game\\jp\\PSP_GAME\\SYSDIR\\"   /* relativas, como en emit_c */
    if (is_elf(eboot)) {   /* las traducciones de fans lo traen ya descifrado */
        if (!CopyFileW(eboot, dec, FALSE)) { logf_(L"ERROR: no se pudo descifrar el EBOOT."); goto done; }
        cmd[0] = 0;
    } else if (!pkg && file_exists(tool)) {   /* prxdec compilado a mano (solo en el equipo de desarrollo) */
        _snwprintf(cmd, 2048, L"\"%s\" " SYSDIR_REL L"EBOOT.BIN " SYSDIR_REL L"NPJH50465_EBOOT.BIN", tool);
    } else {   /* pspdecrypt oficial (GitHub de John-K), descargado y verificado */
        wchar_t dir[MAX_PATH];
        path_join(dir, MAX_PATH, g_root, L"tools\\pspdecrypt");
        path_join(tool, MAX_PATH, dir, L"pspdecrypt.exe");
        if (!file_exists(tool) && !fetch_tool((const wchar_t *[]){ PSPDECRYPT_URL }, 1, PSPDECRYPT_SHA256, dir, L"pspdecrypt-1.0-windows.zip", NULL)) goto done;
        _snwprintf(cmd, 2048, L"\"%s\" " SYSDIR_REL L"EBOOT.BIN -o " SYSDIR_REL L"NPJH50465_EBOOT.BIN", tool);
    }
    if ((cmd[0] && run_logged(cmd, g_root) != 0) || !file_exists(dec)) { logf_(L"ERROR: no se pudo descifrar el EBOOT."); goto done; }

    logf_(L"[4/6] Reubicando el EBOOT en 0x08804000...");
    if (!relocate_prx(dec, rel)) { logf_(L"ERROR: falló la reubicación."); goto done; }
    if (modded && !code_is_extend(rel)) {
        /* game\jp ya es el de esta ISO: sin su EBOOT reubicado, JUGAR no arranca el juego anterior con él */
        DeleteFileW(rel);
        logf_(L"ERROR: esta ISO cambia el código del juego.");
        logf_(L"  Vuelve a preparar con la ISO japonesa original.");
        goto done;
    }

    logf_(L"[5/6] Generando el C del juego...");
    if (pkg) {
        wchar_t gen[MAX_PATH];
        path_join(gen, MAX_PATH, g_root, L"build\\generated");
        delete_tree(gen);   /* desde cero: se compila todo, por si un .o quedó dañado */
        if (!emit_c()) { logf_(L"ERROR: falló la generación de C."); goto done; }
    }
    else {
        _snwprintf(cmd, 2048, L"powershell -NoProfile -ExecutionPolicy Bypass -File \"%s\\scripts\\regen.ps1\"", g_root);
        if (run_logged(cmd, g_root) != 0) { logf_(L"ERROR: falló la generación de C."); goto done; }
    }

    logf_(L"[6/6] Compilando el port (varios minutos la primera vez)...");
    if (pkg) {
        wchar_t zdir[MAX_PATH], zexe[MAX_PATH];
        path_join(zdir, MAX_PATH, g_root, L"tools\\zig");
        path_join(zexe, MAX_PATH, g_root, ZIG_DIR L"\\zig.exe");
        if (!file_exists(zexe)) {
            logf_(L"  primera vez: el compilador Zig (100 MB) se descarga de un espejo de ziglang.org.");
            wchar_t zurls[ZIG_MAX_URLS][512];
            const wchar_t *zp[ZIG_MAX_URLS];
            const int nz = zig_urls(zdir, zurls);
            for (int i = 0; i < nz; i++) zp[i] = zurls[i];
            if (!fetch_tool(zp, nz, ZIG_SHA256, zdir, ZIG_FILE, NULL)) goto done;
            wchar_t zzip[MAX_PATH]; path_join(zzip, MAX_PATH, zdir, ZIG_FILE); DeleteFileW(zzip);
        }
        if (!compile_game()) goto done;
        fetch_ffmpeg();
    } else {
        _snwprintf(cmd, 2048, L"powershell -NoProfile -ExecutionPolicy Bypass -File \"%s\\scripts\\build.ps1\"", g_root);
        if (run_logged(cmd, g_root) != 0) { logf_(L"ERROR: falló la compilación."); goto done; }
    }

    if (!modded) logf_(L"Idiomas incluidos (español, inglés y portugués)...");   /* con una ISO traducida no se arman */
    build_builtin_langs(0);
    {
        char stamp[MAX_PATH * 3 + 256];
        wchar_t sp[MAX_PATH];
        prepare_stamp_path(sp);
        FILE *sf = prepare_stamp(stamp, sizeof stamp) ? _wfopen(sp, L"wb") : NULL;
        if (sf) { fputs(stamp, sf); fclose(sf); }
    }
    logf_(L"Listo: el juego está preparado. Pulsa «Jugar».");
    ok = 1;
done:
    PostMessageW(g_wnd, WM_APP_DONE, ok, 0);
    return 0;
}


/* ---- idiomas: traducciones instaladas desde un parche .xdelta -------------------- */

/* La ISO elegida se recuerda (game\data\launcher\iso.txt, UTF-16): instalar una traducción la necesita. */
static void iso_path_file(wchar_t *out) { path_join(out, MAX_PATH, g_root, L"game\\data\\launcher\\iso.txt"); }
static void remember_iso(void) {
    wchar_t p[MAX_PATH], d[MAX_PATH];
    path_join(d, MAX_PATH, g_root, L"game\\data\\launcher"); mkdirs(d);
    iso_path_file(p);
    FILE *f = _wfopen(p, L"wb");
    if (f) { fwrite(g_iso_path, sizeof(wchar_t), wcslen(g_iso_path), f); fclose(f); }
}
static void recall_iso(void) {
    wchar_t p[MAX_PATH];
    iso_path_file(p);
    FILE *f = _wfopen(p, L"rb");
    if (!f) return;
    const size_t n = fread(g_iso_path, sizeof(wchar_t), MAX_PATH - 1, f);
    fclose(f);
    g_iso_path[n] = 0;
    if (!file_exists(g_iso_path)) g_iso_path[0] = 0;
}

/* «¿Qué hay de nuevo?»: la primera vez que se abre una versión nueva, un botón lleva a sus notas en GitHub
 * durante NEWS_SECONDS. game\data\launcher\version.txt guarda la última versión abierta. Sin ese archivo
 * (llega en la 0.10) cuenta como actualización si el juego ya estaba preparado; si no, es una instalación nueva. */
#define NEWS_SECONDS 30.0f
#define RELEASE_PAGE L"https://github.com/abdiCobos/DivaExtendRecomp/releases/tag/v"
static int g_news;
static int g_had_settings;   /* ya había settings.ini: no es la primera vez que se abre esta carpeta */
static int game_ready(void);
static void news_check(void) {
    if (!strcmp(DIVAEX_VERSION, "dev")) return;   /* la carpeta de desarrollo no se actualiza */
    wchar_t p[MAX_PATH], d[MAX_PATH];
    path_join(d, MAX_PATH, g_root, L"game\\data\\launcher"); mkdirs(d);
    path_join(p, MAX_PATH, d, L"version.txt");
    char seen[32] = "";
    FILE *f = _wfopen(p, L"rb");
    if (f) { const size_t n = fread(seen, 1, sizeof seen - 1, f); seen[n] = 0; fclose(f); }
    if (!strcmp(seen, DIVAEX_VERSION)) return;
    g_news = seen[0] || g_had_settings || game_ready();
    if ((f = _wfopen(p, L"wb"))) { fputs(DIVAEX_VERSION, f); fclose(f); }
}

/* Idiomas instalados: game\lang\<id>\ con lang.ini ("nombre = ..."), eboot.reloc.elf y disc\. */
#define MAX_LANGS 8
static char g_lang_id[MAX_LANGS][32];
static wchar_t g_lang_name[MAX_LANGS][64];
static int g_nlangs;

/* Los idiomas incluidos (lang\\<código>.txt) que aún no están armados también se pueden elegir: así la
 * interfaz se cambia antes de preparar el juego, y «Preparar» o JUGAR los arman. */
static void scan_builtin_langs(void) {
    if (base_name()[0]) return;   /* sobre una ISO traducida no se arman (build_builtin_langs) */
    wchar_t pat[MAX_PATH];
    path_join(pat, MAX_PATH, g_root, L"lang\\*.txt");
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        char code[32];
        if (wcschr(fd.cFileName, L'_') || !_wcsicmp(fd.cFileName, L"letras.txt") || g_nlangs == MAX_LANGS ||
            WideCharToMultiByte(CP_UTF8, 0, fd.cFileName, -1, code, sizeof code, NULL, NULL) <= 0) continue;
        *strrchr(code, '.') = 0;
        int dup = 0;
        for (int i = 0; i < g_nlangs; i++) dup |= !strcmp(g_lang_id[i], code);
        if (dup) continue;
        wchar_t txt[MAX_PATH];
        path_join(txt, MAX_PATH, g_root, L"lang");
        path_join(txt, MAX_PATH, txt, fd.cFileName);
        strcpy(g_lang_id[g_nlangs], code);
        MultiByteToWideChar(CP_UTF8, 0, code, -1, g_lang_name[g_nlangs], 64);
        FILE *f = _wfopen(txt, L"rb");
        if (f) {   /* «nombre = …» va en la cabecera */
            char line[256];
            for (int k = 0; k < 20 && fgets(line, sizeof line, f); k++)
                if (!strncmp(line, "nombre = ", 9)) {
                    line[strcspn(line, "\r\n")] = 0;
                    MultiByteToWideChar(CP_UTF8, 0, line + 9, -1, g_lang_name[g_nlangs], 64);
                }
            fclose(f);
        }
        g_nlangs++;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

static void scan_langs(void) {
    g_nlangs = 0;
    wchar_t pat[MAX_PATH];
    path_join(pat, MAX_PATH, g_root, L"game\\lang\\*");
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) { scan_builtin_langs(); return; }
    do {
        if (fd.cFileName[0] == L'.' || !(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || g_nlangs == MAX_LANGS) continue;
        wchar_t dir[MAX_PATH], ini[MAX_PATH], elf[MAX_PATH];
        path_join(dir, MAX_PATH, g_root, L"game\\lang");
        path_join(dir, MAX_PATH, dir, fd.cFileName);
        path_join(ini, MAX_PATH, dir, L"lang.ini");
        path_join(elf, MAX_PATH, dir, L"eboot.reloc.elf");
        if (!file_exists(elf) || WideCharToMultiByte(CP_UTF8, 0, fd.cFileName, -1, g_lang_id[g_nlangs], 32, NULL, NULL) <= 0) continue;
        wcsncpy(g_lang_name[g_nlangs], fd.cFileName, 63);
        FILE *f = _wfopen(ini, L"rb");
        if (f) {
            char line[256];
            while (fgets(line, sizeof line, f))
                if (!strncmp(line, "nombre = ", 9)) {
                    line[strcspn(line, "\r\n")] = 0;
                    MultiByteToWideChar(CP_UTF8, 0, line + 9, -1, g_lang_name[g_nlangs], 64);
                }
            fclose(f);
        }
        g_nlangs++;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    scan_builtin_langs();
}

/* Posición del idioma elegido en la lista (0 = japonés original). */
static int lang_index(void) {
    for (int i = 0; i < g_nlangs; i++) if (!strcmp(g_lang_id[i], g_settings.lang)) return i + 1;
    return 0;
}

/* Si dos archivos tienen los mismos bytes. */
static int same_bytes(const wchar_t *a, const wchar_t *b) {
    HANDLE fa = CreateFileW(a, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    HANDLE fb = CreateFileW(b, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    int same = fa != INVALID_HANDLE_VALUE && fb != INVALID_HANDLE_VALUE;
    LARGE_INTEGER sa, sb;
    if (same) same = GetFileSizeEx(fa, &sa) && GetFileSizeEx(fb, &sb) && sa.QuadPart == sb.QuadPart;
    static uint8_t ba[1 << 20], bb[1 << 20];
    while (same) {
        DWORD ga = 0, gb = 0;
        if (!ReadFile(fa, ba, sizeof ba, &ga, NULL) || !ReadFile(fb, bb, sizeof bb, &gb, NULL) || ga != gb) { same = 0; break; }
        if (!ga) break;
        same = !memcmp(ba, bb, ga);
    }
    if (fa != INVALID_HANDLE_VALUE) CloseHandle(fa);
    if (fb != INVALID_HANDLE_VALUE) CloseHandle(fb);
    return same;
}

/* Si a y b son el mismo archivo (un enlace duro del otro). */
static int same_file(const wchar_t *a, const wchar_t *b) {
    BY_HANDLE_FILE_INFORMATION ia, ib;
    HANDLE fa = CreateFileW(a, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
    HANDLE fb = CreateFileW(b, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
    int same = fa != INVALID_HANDLE_VALUE && fb != INVALID_HANDLE_VALUE && GetFileInformationByHandle(fa, &ia) &&
               GetFileInformationByHandle(fb, &ib) && ia.dwVolumeSerialNumber == ib.dwVolumeSerialNumber &&
               ia.nFileIndexHigh == ib.nFileIndexHigh && ia.nFileIndexLow == ib.nFileIndexLow;
    if (fa != INVALID_HANDLE_VALUE) CloseHandle(fa);
    if (fb != INVALID_HANDLE_VALUE) CloseHandle(fb);
    return same;
}

/* Archivos de sistema de la PSP que el juego no lee (o que da igual de qué copia salgan): un idioma
 * no los guarda, y una ISO que solo cambia estos no es una traducción. El EBOOT.BIN se copia para
 * reubicarlo y se borra después: el juego arranca eboot.reloc.elf. */
static const wchar_t *const LANG_SKIP[] = {
    L"UMD_DATA.BIN", L"PSP_GAME\\PARAM.SFO", L"PSP_GAME\\ICON0.PNG", L"PSP_GAME\\ICON1.PMF",
    L"PSP_GAME\\PIC0.PNG", L"PSP_GAME\\PIC1.PNG", L"PSP_GAME\\SND0.AT3", L"PSP_GAME\\SYSDIR\\OPNSSMP.BIN",
};
static int lang_skip(const wchar_t *rel) {
    for (size_t i = 0; i < sizeof LANG_SKIP / sizeof *LANG_SKIP; i++) if (!_wcsicmp(rel, LANG_SKIP[i])) return 1;
    return 0;
}

/* Hasta la 0.10.2 el disco de cada idioma tenía todo game\jp en enlaces duros, o copiado si el disco
 * no los admite (exFAT, FAT32): ahora el juego lee game\jp debajo (src/host/main.c). Borra de `to` lo
 * que sea igual a su archivo de `from` y las carpetas que queden vacías; lo traducido se queda. */
static int prune_tree(const wchar_t *from, const wchar_t *to, ULONGLONG *freed) {
    wchar_t pat[MAX_PATH];
    path_join(pat, MAX_PATH, from, L"*");
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    int n = 0;
    do {
        if (fd.cFileName[0] == L'.') continue;
        wchar_t a[MAX_PATH], b[MAX_PATH];
        path_join(a, MAX_PATH, from, fd.cFileName);
        path_join(b, MAX_PATH, to, fd.cFileName);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { n += prune_tree(a, b, freed); RemoveDirectoryW(b); continue; }
        if (!file_exists(b)) continue;
        const int link = same_file(a, b);
        if (!link && !same_bytes(a, b)) continue;
        SetFileAttributesW(b, FILE_ATTRIBUTE_NORMAL);
        if (DeleteFileW(b)) { n++; if (!link) *freed += ((ULONGLONG)fd.nFileSizeHigh << 32) | fd.nFileSizeLow; }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return n;
}

/* Hasta la 0.10.4 un idioma instalado desde una ISO guardaba también los archivos de sistema y el
 * EBOOT.BIN cifrado (7 MB) que ya se reubicó en eboot.reloc.elf. */
static int prune_system(const wchar_t *disc, ULONGLONG *freed) {
    wchar_t f[MAX_PATH], elf[MAX_PATH];
    int n = 0;
    for (size_t i = 0; i <= sizeof LANG_SKIP / sizeof *LANG_SKIP; i++) {
        if (i < sizeof LANG_SKIP / sizeof *LANG_SKIP) path_join(f, MAX_PATH, disc, LANG_SKIP[i]);
        else {   /* el EBOOT, solo si su reubicado está al lado */
            path_join(elf, MAX_PATH, disc, L"..\\eboot.reloc.elf");
            if (!file_exists(elf)) break;
            path_join(f, MAX_PATH, disc, L"PSP_GAME\\SYSDIR\\EBOOT.BIN");
        }
        WIN32_FILE_ATTRIBUTE_DATA a;
        if (!GetFileAttributesExW(f, GetFileExInfoStandard, &a)) continue;
        SetFileAttributesW(f, FILE_ATTRIBUTE_NORMAL);
        if (DeleteFileW(f)) { n++; *freed += ((ULONGLONG)a.nFileSizeHigh << 32) | a.nFileSizeLow; }
    }
    return n;
}

/* La limpieza de prune_tree en todos los idiomas de game\lang. Rápida si ya no queda nada. */
static void prune_langs(void) {
    wchar_t jp[MAX_PATH], langs[MAX_PATH], pat[MAX_PATH];
    path_join(jp, MAX_PATH, g_root, L"game\\jp");
    path_join(langs, MAX_PATH, g_root, L"game\\lang");
    path_join(pat, MAX_PATH, langs, L"*");
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (fd.cFileName[0] == L'.' || !(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
        wchar_t disc[MAX_PATH];
        path_join(disc, MAX_PATH, langs, fd.cFileName);
        path_join(disc, MAX_PATH, disc, L"disc");
        ULONGLONG freed = 0;
        int n = prune_tree(jp, disc, &freed);
        n += prune_system(disc, &freed);
        if (n) logf_(L"  idioma %s: %d archivos del juego ya no se duplican (%llu MB liberados).", fd.cFileName, n, freed >> 20);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

/* Una copia de game\jp en otra carpeta: enlaces duros, o copias si es otro disco (export_android). 0 al primer
 * archivo que no se pueda copiar. */
static uint64_t mtime(const wchar_t *p);
static int link_tree(const wchar_t *from, const wchar_t *to) {
    wchar_t pat[MAX_PATH];
    path_join(pat, MAX_PATH, from, L"*");
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    mkdirs(to);
    int ok = 1;
    do {
        if (fd.cFileName[0] == L'.') continue;
        wchar_t a[MAX_PATH], b[MAX_PATH];
        path_join(a, MAX_PATH, from, fd.cFileName);
        path_join(b, MAX_PATH, to, fd.cFileName);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { ok = link_tree(a, b); continue; }
        /* ya estaba de otra vez, entero y al día (una copia conserva la fecha; FAT la redondea a 2 s) */
        WIN32_FILE_ATTRIBUTE_DATA was;
        if (GetFileAttributesExW(b, GetFileExInfoStandard, &was) && was.nFileSizeHigh == fd.nFileSizeHigh &&
            was.nFileSizeLow == fd.nFileSizeLow && llabs((long long)(mtime(a) - mtime(b))) <= 20000000) continue;
        DeleteFileW(b);
        ok = CreateHardLinkW(b, a, NULL) || CopyFileW(a, b, TRUE);
        if (!ok) logf_(L"ERROR: no se pudo copiar %s.", b);
    } while (ok && FindNextFileW(h, &fd));
    FindClose(h);
    return ok;
}

/* Archivos de la ISO traducida que no son iguales a los de game\jp: se copian a disc\. */
static wchar_t g_lang_disc[MAX_PATH], g_lang_jp[MAX_PATH];
static int g_lang_changed, g_lang_doubtful, g_eboot_doubtful, g_lang_ok;
static int iso_walk_changed(uint32_t lba, uint32_t size, const wchar_t *rel, int depth) {
    if (depth > 8) return 1;
    uint8_t *d = (uint8_t *)malloc(size);
    if (!d || !iso_read(lba, size, d)) { free(d); return 0; }
    iso_rec r;
    wchar_t wname[256], child[MAX_PATH], jp[MAX_PATH], out[MAX_PATH];
    int k;
    for (uint32_t pos = 0; (k = iso_next(d, size, &pos, &r, wname)) > 0;) {
        if (rel[0]) path_join(child, MAX_PATH, rel, wname); else wcscpy(child, wname);
        if (r.dir) {
            /* la actualización de firmware de la PSP no la usa el port (y pesa 100 MB) */
            if (!_wcsicmp(child, L"PSP_GAME\\SYSDIR\\UPDATE")) continue;
            if (!iso_walk_changed(r.lba, r.size, child, depth + 1)) { free(d); return 0; }
        }
        else if (!lang_skip(child)) {
            path_join(out, MAX_PATH, g_lang_disc, child);
            path_join(jp, MAX_PATH, g_lang_jp, child);
            wchar_t dir[MAX_PATH]; wcscpy(dir, out); *wcsrchr(dir, L'\\') = 0; mkdirs(dir);
            if (!iso_copy(r.lba, r.size, out)) { free(d); return 0; }
            if (file_exists(jp) && same_bytes(out, jp)) DeleteFileW(out);
            else if (xdelta_bad((uint64_t)r.lba * 2048, r.size)) {
                /* el parche no cuadra en este tramo: mejor el original que uno dañado */
                DeleteFileW(out);
                g_lang_doubtful++;
                if (!_wcsicmp(child, L"PSP_GAME\\SYSDIR\\EBOOT.BIN")) g_eboot_doubtful = 1;
                logf_(L"  dudoso (se deja el original): %s", child);
            }
            else { logf_(L"  cambia: %s", child); g_lang_changed++; }
        }
    }
    free(d);
    return k == 0;
}

static wchar_t g_patch_path[MAX_PATH];

static DWORD WINAPI lang_thread(LPVOID arg) {
    (void)arg;
    int ok = 0;
    /* id y nombre: los del archivo del parche */
    const wchar_t *base = wcsrchr(g_patch_path, L'\\');
    base = base ? base + 1 : g_patch_path;
    wchar_t name[64], id[32], own[MAX_PATH];
    wcsncpy(name, base, 63); name[63] = 0;
    wchar_t *dot = wcsrchr(name, L'.'); if (dot) *dot = 0;
    int k = 0;
    for (const wchar_t *c = name; *c && k < 31; c++)
        id[k++] = (*c >= L'a' && *c <= L'z') || (*c >= L'A' && *c <= L'Z') || (*c >= L'0' && *c <= L'9') || *c == L'-' ? *c : L'_';
    id[k] = 0;
    /* «en.xdelta» no puede ir a la carpeta del idioma incluido «en» (lang\en.txt): se mezclarían */
    _snwprintf(own, MAX_PATH, L"%s\\lang\\%s.txt", g_root, id);
    if (k && file_exists(own)) { if (k > 27) k = 27; wcscpy(id + k, L"_fan"); }
    /* sin puntos: «...xdelta» daría «..», y al fallar se borraría game\ con las partidas */
    if (!k) { logf_(L"ERROR: el nombre del archivo no sirve como nombre de idioma; renómbralo."); g_lang_ok = 0; PostMessageW(g_wnd, WM_APP_DONE, 3, 0); return 0; }
    wchar_t langs[MAX_PATH], dir[MAX_PATH], work[MAX_PATH], tmp[MAX_PATH], tool[MAX_PATH], cmd[4 * MAX_PATH], ini[MAX_PATH], eboot[MAX_PATH], elf[MAX_PATH];
    path_join(langs, MAX_PATH, g_root, L"game\\lang");
    path_join(dir, MAX_PATH, langs, id);
    /* Se arma aparte («.» delante: scan_langs y prune_langs no la ven) y solo al acabar bien sustituye a
     * la instalación anterior: ni se mezclan versiones ni se pierde la que funcionaba si esta falla. */
    _snwprintf(work, MAX_PATH, L"%s\\.tmp-%s", langs, id);
    delete_tree(work);
    path_join(tmp, MAX_PATH, langs, L".tmp.iso");
    path_join(g_lang_disc, MAX_PATH, work, L"disc");
    path_join(g_lang_jp, MAX_PATH, g_root, L"game\\jp");
    /* el paquete lo trae en bin\ (hasta 0.8 se buscaba solo en tools\, que solo existe al desarrollar) */
    path_join(tool, MAX_PATH, g_root, package_mode() ? L"bin\\xdelta3.exe" : L"tools\\xdelta3\\xdelta3-3.2.2-windows-x86_64\\xdelta3.exe");
    mkdirs(langs);

    const size_t bl = wcslen(base);
    const int from_iso = bl > 4 && !_wcsicmp(base + bl - 4, L".iso");
    xdelta_forget();
    if (from_iso) {   /* una ISO ya traducida: se usa tal cual */
        char hex[41] = { 0 };
        if (sha1_file(g_patch_path, hex) && extend_known_sha1(hex)) {
            logf_(L"ERROR: esta es la ISO japonesa del juego, no una traducción.");
            logf_(L"  Úsala con «Elegir ISO» y «Preparar juego».");
            goto done;
        }
        logf_(L"[1/3] Usando la ISO traducida %s...", base);
        wcsncpy(tmp, g_patch_path, MAX_PATH - 1);
        goto applied;
    }
    logf_(L"[1/3] Aplicando el parche %s a tu ISO japonesa...", base);
    if (!file_exists(tool)) { logf_(L"ERROR: falta xdelta3 en tools\\xdelta3."); goto done; }
    if (!g_iso_path[0]) { logf_(L"ERROR: elige primero tu ISO japonesa («Elegir ISO»)."); goto done; }
    /* -n: sin comprobar cada bloque. La ISO de cada quien puede diferir de la del autor del parche
     * en archivos que la traducción no toca (comprobado con la española 3.01); el resultado se
     * valida después, archivo por archivo. */
    _snwprintf(cmd, 4 * MAX_PATH, L"\"%s\" -d -n -f -s \"%s\" \"%s\" \"%s\"", tool, g_iso_path, g_patch_path, tmp);
    if (run_logged(cmd, g_root) != 0 || !file_exists(tmp)) { logf_(L"ERROR: xdelta3 no pudo aplicar el parche."); goto done; }
    {
        const int bad = xdelta_verify(g_patch_path, tmp);
        if (bad < 0) { logf_(L"ERROR: no se pudo verificar el resultado del parche."); goto done; }
        if (bad) logf_(L"  Aviso: %d bloques no cuadran: tu ISO no es exactamente la del autor del parche.", bad);
    }
applied:

    logf_(L"[2/3] Buscando qué archivos cambia la traducción...");
    g_lang_changed = g_lang_doubtful = g_eboot_doubtful = 0;
    g_isof = CreateFileW(tmp, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (g_isof == INVALID_HANDLE_VALUE) { logf_(L"ERROR: no se pudo leer la ISO parcheada."); goto done; }
    uint8_t pvd[2048];
    int walked = iso_read(16, 2048, pvd) && !memcmp(pvd + 1, "CD001", 5) &&
                 iso_walk_changed(*(uint32_t *)(pvd + 156 + 2), *(uint32_t *)(pvd + 156 + 10), L"", 0);
    CloseHandle(g_isof);
    if (!from_iso) DeleteFileW(tmp);
    if (!walked || !g_lang_changed) { logf_(L"ERROR: el resultado no es una ISO válida o no cambia nada."); goto done; }
    if (g_eboot_doubtful) {
        logf_(L"ERROR: el EBOOT de la traducción sale dañado con tu ISO (el parche se hizo sobre otra copia).");
        logf_(L"  Usa la ISO traducida completa (arrástrala aquí) o el parche hecho para tu versión.");
        goto done;
    }

    logf_(L"[3/3] Preparando su EBOOT...");
    path_join(eboot, MAX_PATH, g_lang_disc, L"PSP_GAME\\SYSDIR\\EBOOT.BIN");
    path_join(elf, MAX_PATH, work, L"eboot.reloc.elf");
    if (!file_exists(eboot)) {
        /* La traducción no toca el EBOOT: sirve el japonés. */
        wchar_t jp_elf[MAX_PATH];
        path_join(jp_elf, MAX_PATH, g_root, L"game\\jp\\PSP_GAME\\SYSDIR\\NPJH50465_EBOOT.reloc.elf");
        if (!CopyFileW(jp_elf, elf, FALSE)) { logf_(L"ERROR: falta el EBOOT japonés reubicado."); goto done; }
    } else {
        if (!is_elf(eboot)) { logf_(L"ERROR: el EBOOT de la traducción va cifrado; todavía no se admite."); goto done; }
        if (!relocate_prx(eboot, elf)) { logf_(L"ERROR: no se pudo reubicar el EBOOT de la traducción."); goto done; }
    }

    prune_tree(g_lang_jp, g_lang_disc, &(ULONGLONG){0});   /* lo demás lo lee el juego de game\jp */
    prune_system(g_lang_disc, &(ULONGLONG){0});
    path_join(ini, MAX_PATH, work, L"lang.ini");
    FILE *f = _wfopen(ini, L"wb");
    if (f) {
        char u8[256];
        WideCharToMultiByte(CP_UTF8, 0, name, -1, u8, sizeof u8, NULL, NULL);
        fprintf(f, "# Traducción instalada desde un parche del usuario. No se comparte ni se sube.\nnombre = %s\n", u8);
        fclose(f);
    }
    delete_tree(dir);
    if (!MoveFileExW(work, dir, 0)) { logf_(L"ERROR: no se pudo copiar %s.", dir); goto done; }
    WideCharToMultiByte(CP_UTF8, 0, id, -1, g_settings.lang, sizeof g_settings.lang, NULL, NULL);
    logf_(L"Listo: %d archivos traducidos. Idioma elegido: %s.", g_lang_changed, name);
    ok = 1;
done:
    if (!from_iso) DeleteFileW(tmp);
    if (!ok) delete_tree(work);   /* nada a medias (cientos de MB); la instalación anterior queda */
    g_lang_ok = ok;
    PostMessageW(g_wnd, WM_APP_DONE, ok ? 2 : 3, 0);
    return 0;
}

/* ---- idiomas propios: lang\<código>.txt aplicado a una copia del EBOOT japonés -------- */

/* Un archivo entero en memoria, terminado en cero (NULL si no se puede leer). */
static char *slurp(const wchar_t *path, size_t *size) {
    FILE *f = _wfopen(path, L"rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *b = n >= 0 ? malloc((size_t)n + 1) : NULL;
    if (b && fread(b, 1, (size_t)n, f) != (size_t)n) { free(b); b = NULL; }
    fclose(f);
    if (b) { b[n] = 0; if (size) *size = (size_t)n; }
    return b;
}

static void lang_problem(void *ctx, int line, uint32_t addr, enum lang_problem p, uint32_t a, uint32_t b) {
    (void)ctx;
    switch (p) {
    case LANG_BAD_LINE:    logf_(L"  línea %d: no es «dirección = texto».", line); break;
    case LANG_BAD_ADDRESS: logf_(L"  línea %d: %08X no es el comienzo de una frase del EBOOT.", line, addr); break;
    case LANG_REPEATED:    logf_(L"  línea %d: %08X repetida.", line, addr); break;
    case LANG_BAD_CHAR:    logf_(L"  línea %d: la letra U+%04X no está en letras.txt ni en Shift-JIS.", line, a); break;
    case LANG_TOO_LONG:    logf_(L"  línea %d: %08X no cabe (%u bytes en un hueco de %u).", line, addr, a, b); break;
    }
}

/* Rasteriza un texto con GDI y la fuente del estilo (fonts\, cargada como privada): cobertura 0–255,
 * `*cw` × `*ch`, con la línea base en la fila `*base`. NULL si no se pudo.
 * En Linux (y después Android) el texto lo dibuja src/lang/ttf.c. */
static uint8_t *gdi_text(const lang_image_style *s, const char *utf8, int *cw, int *ch, int *base) {
    static wchar_t loaded[4][64];
    int known = 0;
    wchar_t font_file[64], path[MAX_PATH], text[256];
    MultiByteToWideChar(CP_UTF8, 0, s->font, -1, font_file, 64);
    for (int i = 0; i < 4; i++) known |= !wcscmp(loaded[i], font_file);
    if (!known) {
        path_join(path, MAX_PATH, g_root, L"fonts");
        path_join(path, MAX_PATH, path, font_file);
        if (!AddFontResourceExW(path, FR_PRIVATE, 0)) { logf_(L"ERROR: no se pudo cargar %s.", path); return NULL; }
        for (int i = 0; i < 4; i++) if (!loaded[i][0]) { wcscpy(loaded[i], font_file); break; }
    }
    const int len = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, text, 256) - 1;
    wchar_t face[64], got[64] = L"";
    MultiByteToWideChar(CP_UTF8, 0, s->face, -1, face, 64);
    if (len <= 0) return NULL;
    HDC dc = CreateCompatibleDC(NULL);
    HFONT f = CreateFontW(-s->px, 0, 0, 0, s->weight, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_ONLY_PRECIS, CLIP_DEFAULT_PRECIS,
                          s->sharp ? NONANTIALIASED_QUALITY : ANTIALIASED_QUALITY, DEFAULT_PITCH, face);
    HGDIOBJ old_f = SelectObject(dc, f);
    GetTextFaceW(dc, 64, got);
    if (wcscmp(got, face)) {   /* GDI pone otra fuente sin avisar si el nombre no cuadra */
        logf_(L"ERROR: la fuente «%s» no está (GDI eligió «%s»).", face, got);
        SelectObject(dc, old_f); DeleteObject(f); DeleteDC(dc);
        return NULL;
    }
    TEXTMETRICW tm;
    SIZE sz;
    GetTextMetricsW(dc, &tm);
    GetTextExtentPoint32W(dc, text, len, &sz);
    const int W = sz.cx + 4, H = tm.tmHeight + 2;
    BITMAPINFO bi = { { sizeof(BITMAPINFOHEADER), W, -H, 1, 32, BI_RGB } };
    uint32_t *bits = NULL;
    HBITMAP bm = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void **)&bits, NULL, 0);
    uint8_t *cov = bm ? malloc((size_t)W * H) : NULL;
    if (cov) {
        HGDIOBJ old_b = SelectObject(dc, bm);
        memset(bits, 0, (size_t)W * H * 4);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(255, 255, 255));
        TextOutW(dc, 1, 1, text, len);
        GdiFlush();
        for (int i = 0; i < W * H; i++) cov[i] = (uint8_t)(bits[i] >> 8);   /* el verde: gris sin ClearType */
        SelectObject(dc, old_b);
        *cw = W; *ch = H; *base = 1 + tm.tmAscent;
    }
    if (bm) DeleteObject(bm);
    SelectObject(dc, old_f);
    DeleteObject(f);
    DeleteDC(dc);
    return cov;
}

static void image_bad_line(void *ctx, int line) { logf_(L"  %s_imagenes.txt, línea %d: no es «archivo | x,y,ancho,alto | x,base | estilo | texto».", (const wchar_t *)ctx, line); }

/* Una imagen del CPK con sus textos redibujados: PNG RGBA nuevo, o NULL. */
static uint8_t *build_image(FILE *f, const cpk *c, const lang_image_item *items, int n, size_t *out_n, int (*texts)[3]) {
    cpk_entry e;
    uint8_t *orig = cpk_find(c, items[0].file, &e) && e.size == e.extract ? cpk_read(f, &e) : NULL, *png = NULL;
    int w = 0, h = 0;
    uint8_t *rgba = orig ? png_read_rgba(orig, e.size, &w, &h) : NULL;
    free(orig);
    if (!rgba) { logf_(L"  línea %d: no se pudo leer %hs del CPK.", items[0].line, items[0].file); return NULL; }
    for (int i = 0; i < n; i++) {
        const lang_image_style *s = lang_image_style_find(items[i].style);
        int cw, ch, base;
        lang_image_erase(rgba, w, h, items[i].ex, items[i].ey, items[i].ew, items[i].eh);
        uint8_t *raw = gdi_text(s, items[i].text, &cw, &ch, &base);
        if (!raw) continue;
        /* recortado a su tinta, que empieza en x, y estrechado si no cabe hasta el borde de lo borrado
         * (menos el borde del estilo) */
        int fw;
        uint8_t *cov = lang_image_fit(raw, cw, ch, items[i].ex + items[i].ew - items[i].x - s->edge_w, &fw);
        free(raw);
        if (!cov) continue;
        lang_image_draw(rgba, w, h, cov, fw, ch, items[i].x, items[i].base - base, base, s);
        free(cov);
        texts[i][0] = items[i].x; texts[i][1] = items[i].base - 1; texts[i][2] = items[i].x + fw + s->edge_w;   /* para el índice de la hoja */
    }
    *out_n = png_write_rgba(rgba, w, h, &png);
    free(rgba);
    return png;
}

/* Diva2ExData.cpk del idioma: el de game\jp más el parche `out`.divaex, que el
 * juego superpone al leerlo (src/host/overlay.c): el TOC nuevo y, tras el final, la fuente (font01.png y
 * font12dot_01.png) redibujada con las letras de letras.txt y las imágenes de lang\<código>_imagenes.txt
 * con su texto. `out` se borra: era la copia de 514 MB de versiones anteriores, o un enlace duro al
 * japonés (se borra el enlace, nunca el original). */
static int build_lang_cpk(const wchar_t *jp_cpk, const wchar_t *out, const lang_letters *letters, const wchar_t *code) {
    static const struct { const char *name; int cw, ch; } FONTS[] = { { "font01.png", 8, 16 }, { "font12dot_01.png", 6, 12 } };
    enum { NF = sizeof FONTS / sizeof FONTS[0], MAX_ITEMS = 512, MAX_FILES = 128 };
    static lang_image_item items[MAX_ITEMS];
    const char *name[NF + MAX_FILES];
    uint8_t *png[NF + MAX_FILES] = { 0 };
    size_t png_n[NF + MAX_FILES] = { 0 };
    int nrep = 0, ok = 0, nitems = 0;
    wchar_t desc[MAX_PATH];
    path_join(desc, MAX_PATH, g_root, L"lang");
    path_join(desc, MAX_PATH, desc, code);
    wcsncat(desc, L"_imagenes.txt", MAX_PATH - wcslen(desc) - 1);
    char *desc_text = slurp(desc, NULL);
    if (desc_text) nitems = lang_images_parse(desc_text, items, MAX_ITEMS, image_bad_line, (void *)code);
    free(desc_text);

    FILE *f = _wfopen(jp_cpk, L"rb");
    cpk c = { 0 };
    if (!f || !cpk_open(f, &c)) { logf_(L"ERROR: no se pudo leer %s.", jp_cpk); goto done; }
    for (int i = 0; i < NF; i++) {
        cpk_entry e;
        png_indexed p;
        uint8_t *orig = cpk_find(&c, FONTS[i].name, &e) && e.size == e.extract ? cpk_read(f, &e) : NULL;
        if (!orig || !png_read(orig, e.size, &p)) { free(orig); logf_(L"ERROR: no se pudo leer %hs del CPK.", FONTS[i].name); goto done; }
        const int n = lang_font_compose(p.px, p.w, p.h, FONTS[i].cw, FONTS[i].ch, p.alpha, p.gray, letters);
        if (n < 0) logf_(L"ERROR: no sé dibujar la letra U+%04X de letras.txt.", letters->cp[-n - 1]);
        if (n > 0) png_n[nrep] = png_rewrite(orig, e.size, &p, &png[nrep]);
        name[nrep++] = FONTS[i].name;
        png_free(&p);
        free(orig);
        if (n <= 0 || !png_n[nrep - 1]) goto done;
    }
    /* las imágenes, cada archivo una vez con todos sus textos (las líneas de un archivo, juntas) */
    static char log_name[MAX_FILES][72];
    for (int i = 0; i < nitems && nrep + 1 < NF + MAX_FILES;) {
        int j = i + 1;
        while (j < nitems && !strcmp(items[j].file, items[i].file)) j++;
        static int texts[MAX_ITEMS][3];
        memset(texts, 0, sizeof texts);
        png[nrep] = build_image(f, &c, items + i, j - i, &png_n[nrep], texts);
        if (png[nrep]) {
            name[nrep++] = items[i].file;
            /* su índice (<imagen>_log.txt o <imagen>.txt), con las piezas ensanchadas para el texto nuevo */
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
    if (nitems) logf_(L"  imágenes: %d archivos con texto redibujado.", nrep - NF);
    /* sin copiar los 514 MB: el juego lee el de game\jp con este parche encima (src/host/overlay.c).
     * La copia o el enlace de versiones anteriores se borra. */
    DeleteFileW(out);
    wchar_t ov[MAX_PATH];
    swprintf(ov, MAX_PATH, L"%ls" OVERLAY_EXT_W, out);
    FILE *of = _wfopen(ov, L"wb");
    ok = of && cpk_write_overlay(f, &c, nrep, name, png, png_n, of);
    if (of && fclose(of)) ok = 0;
    if (!ok) logf_(L"ERROR: no se pudo escribir %s.", ov);
done:
    cpk_close(&c);
    if (f) fclose(f);
    for (int i = 0; i < nrep; i++) free(png[i]);
    if (!ok) { swprintf(ov, MAX_PATH, L"%ls" OVERLAY_EXT_W, out); DeleteFileW(ov); }   /* queda el japonés tal cual */
    return ok;
}

static uint64_t mtime(const wchar_t *p) {
    WIN32_FILE_ATTRIBUTE_DATA a;
    return GetFileAttributesExW(p, GetFileExInfoStandard, &a) ? (uint64_t)a.ftLastWriteTime.dwHighDateTime << 32 | a.ftLastWriteTime.dwLowDateTime : 0;
}

/* La línea de lang.ini que dice qué launcher armó el idioma: su fecha. Se mira que sea la misma y no cuál es
 * mayor: al descomprimir una actualización conserva la del paquete, que puede ser anterior a la del idioma. */
static void launcher_id(char *out, size_t n) {
    wchar_t p[MAX_PATH];
    GetModuleFileNameW(NULL, p, MAX_PATH);
    snprintf(out, n, "# %llx\n", (unsigned long long)mtime(p));
}

/* Arma game\lang\<código>\ desde lang\<código>.txt: el EBOOT japonés con las frases traducidas,
 * el disco como enlaces duros y lang.ini. Devuelve 1 si salió bien. Las frases con problemas se
 * informan y se dejan en japonés. */
static int build_lang(const wchar_t *code) {
    wchar_t table_path[MAX_PATH], letters_path[MAX_PATH], jp_elf[MAX_PATH], dir[MAX_PATH], elf[MAX_PATH], disc[MAX_PATH], jp[MAX_PATH], ini[MAX_PATH];
    path_join(table_path, MAX_PATH, g_root, L"lang");
    path_join(letters_path, MAX_PATH, table_path, L"letras.txt");
    path_join(table_path, MAX_PATH, table_path, code);
    wcsncat(table_path, L".txt", MAX_PATH - wcslen(table_path) - 1);
    path_join(jp_elf, MAX_PATH, g_root, L"game\\jp\\PSP_GAME\\SYSDIR\\NPJH50465_EBOOT.reloc.elf");
    path_join(dir, MAX_PATH, g_root, L"game\\lang");
    path_join(dir, MAX_PATH, dir, code);
    path_join(elf, MAX_PATH, dir, L"eboot.reloc.elf");
    path_join(disc, MAX_PATH, dir, L"disc");
    path_join(jp, MAX_PATH, g_root, L"game\\jp");
    path_join(ini, MAX_PATH, dir, L"lang.ini");

    int ok = 0;
    size_t elf_size = 0;
    char *table = slurp(table_path, NULL), *letters_text = slurp(letters_path, NULL);
    uint8_t *img = (uint8_t *)slurp(jp_elf, &elf_size);
    lang_letters letters;
    if (!table || !letters_text) { logf_(L"ERROR: falta %s o lang\\letras.txt.", table_path); goto done; }
    if (!img) { logf_(L"ERROR: falta el EBOOT japonés reubicado: prepara el juego primero."); goto done; }
    if (lang_letters_parse(letters_text, &letters) < 0) { logf_(L"ERROR: lang\\letras.txt está mal escrito."); goto done; }

    /* el segmento cargable del ELF: ahí están las frases, en p_vaddr */
    uint32_t seg_off = 0, seg_size = 0, seg_addr = 0;
    if (elf_size >= 52 && !memcmp(img, "\x7f" "ELF", 4)) {
        const uint32_t phoff = *(uint32_t *)(img + 28);
        const uint16_t phnum = *(uint16_t *)(img + 44);
        for (int i = 0; i < phnum && phoff + (i + 1) * 32u <= elf_size; i++) {
            const uint32_t *ph = (const uint32_t *)(img + phoff + i * 32);
            if (ph[0] == 1) { seg_off = ph[1]; seg_addr = ph[2]; seg_size = ph[4]; break; }
        }
    }
    if (!seg_size || seg_off + (size_t)seg_size > elf_size) { logf_(L"ERROR: el EBOOT reubicado no es válido."); goto done; }

    char name_u8[128];
    const int n = lang_apply(table, &letters, img + seg_off, seg_size, seg_addr, name_u8, sizeof name_u8, lang_problem, NULL);
    mkdirs(dir);
    FILE *f = _wfopen(elf, L"wb");
    if (!f || fwrite(img, 1, elf_size, f) != elf_size) { if (f) fclose(f); logf_(L"ERROR: no se pudo escribir %s.", elf); goto done; }
    fclose(f);
    int fonts;
    {   /* la fuente con las letras nuevas, en una copia de Diva2ExData.cpk */
        wchar_t jp_cpk[MAX_PATH], out_cpk[MAX_PATH], afs[MAX_PATH];
        path_join(jp_cpk, MAX_PATH, jp, L"PSP_GAME\\USRDIR\\media\\afs\\Diva2ExData.cpk");
        path_join(afs, MAX_PATH, disc, L"PSP_GAME\\USRDIR\\media\\afs");
        path_join(out_cpk, MAX_PATH, afs, L"Diva2ExData.cpk");
        mkdirs(afs);
        logf_(L"  fuente: %d letras nuevas en Diva2ExData.cpk...", letters.n);
        fonts = build_lang_cpk(jp_cpk, out_cpk, &letters, code);
        if (!fonts) logf_(L"  Aviso: sin la fuente nueva, los acentos se verán como kana.");
    }
    f = _wfopen(ini, L"wb");
    if (f) {
        char id[32];
        launcher_id(id, sizeof id);
        fprintf(f, "# Generado por el launcher desde lang\\%ls.txt. Se rehace al cambiar la traducción.\nnombre = %s\n%s", code, name_u8[0] ? name_u8 : "?", fonts ? id : "");   /* sin id, lang_stale lo rehace */
        fclose(f);
    }
    logf_(L"Idioma %s: %d frases traducidas.", code, n);
    ok = 1;
done:
    free(table); free(letters_text); free(img);
    return ok;
}

/* ---- arte del juego: buscar un archivo dentro de la ISO --------------------- */

/* Busca "PSP_GAME/PIC1.PNG" (por ejemplo) en la ISO y lo copia a dst. */
static int iso_lookup_dir(uint32_t lba, uint32_t size, const char *path, uint32_t *out_lba, uint32_t *out_size) {
    const char *slash = strchr(path, '/');
    const size_t want = slash ? (size_t)(slash - path) : strlen(path);
    uint8_t *d = (uint8_t *)malloc(size);
    if (!d || !iso_read(lba, size, d)) { free(d); return 0; }
    int found = 0;
    iso_rec r;
    for (uint32_t pos = 0, next; pos < size && !found; pos = next) {
        const int k = iso_record(d, size, pos, &next, &r);
        if (k < 0) break;
        if (k == 0 || strlen(r.name) != want || _strnicmp(r.name, path, want)) continue;
        if (slash && r.dir) found = iso_lookup_dir(r.lba, r.size, slash + 1, out_lba, out_size);
        else if (!slash && !r.dir) { *out_lba = r.lba; *out_size = r.size; found = 1; }
    }
    free(d);
    return found;
}

static int iso_extract_file(const wchar_t *iso, const char *path, const wchar_t *dst) {
    g_isof = CreateFileW(iso, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (g_isof == INVALID_HANDLE_VALUE) return 0;
    uint8_t pvd[2048];
    uint32_t lba, size;
    int ok = iso_read(16, 2048, pvd) && !memcmp(pvd + 1, "CD001", 5) &&
             iso_lookup_dir(*(uint32_t *)(pvd + 156 + 2), *(uint32_t *)(pvd + 156 + 10), path, &lba, &size) &&
             iso_copy(lba, size, dst);
    CloseHandle(g_isof);
    return ok;
}

/* ---- opciones -------------------------------------------------------------- */

/* El lector y el escritor de settings.ini son los del juego (src/host/settings.c):
 * así una opción nueva no puede perderse al guardar desde el launcher. */
static char g_data_dir_a[MAX_PATH * 2];

static void load_options(void) {
    wchar_t d[MAX_PATH], ini[MAX_PATH]; path_join(d, MAX_PATH, g_root, L"game\\data");
    mkdirs(d);
    path_join(ini, MAX_PATH, d, L"settings.ini");
    g_had_settings = file_exists(ini);
    WideCharToMultiByte(CP_ACP, 0, d, -1, g_data_dir_a, sizeof g_data_dir_a, NULL, NULL);
    settings_load(g_data_dir_a);
    if (!g_settings.lang[0] && !game_ready()) {   /* sin juego preparado no se ha elegido nada: el idioma de Windows */
        const LANGID ui = PRIMARYLANGID(GetUserDefaultUILanguage());
        if (ui != LANG_JAPANESE) strcpy(g_settings.lang, ui == LANG_SPANISH ? "es-MX" : ui == LANG_PORTUGUESE ? "pt-BR" : "en");
    }
    ui_lang_update();
}

/* Todo cambio de idioma pasa por aquí: la interfaz lo sigue. */
static void save_options(void) { settings_save(g_data_dir_a); ui_lang_update(); }

/* ---- jugar ----------------------------------------------------------------- */

static wchar_t g_status_text[256] = L"";
static void set_status(const wchar_t *s) { wcsncpy(g_status_text, s, 255); g_status_text[255] = 0; InvalidateRect(g_wnd, NULL, FALSE); }

/* ---- idiomas incluidos: lang\<código>.txt, armados en game\lang\<código>\ --------------- */

/* Si un idioma incluido no está armado, algo de lo que sale es más nuevo (sus tablas, letras.txt o la
 * fuente) o lo armó otro launcher (que puede componer distinto tras una actualización). */
static int lang_stale(const wchar_t *code) {
    wchar_t p[MAX_PATH], lang[MAX_PATH];
    path_join(p, MAX_PATH, g_root, L"game\\lang");
    path_join(p, MAX_PATH, p, code);
    path_join(p, MAX_PATH, p, L"lang.ini");
    const uint64_t built = mtime(p);
    if (!built) return 1;
    path_join(lang, MAX_PATH, g_root, L"lang");
    const wchar_t *const deps[] = { L".txt", L"_imagenes.txt" };
    for (int i = 0; i < 2; i++) {
        path_join(p, MAX_PATH, lang, code);
        wcsncat(p, deps[i], MAX_PATH - wcslen(p) - 1);
        if (mtime(p) > built) return 1;
    }
    path_join(p, MAX_PATH, lang, L"letras.txt");
    if (mtime(p) > built) return 1;
    path_join(p, MAX_PATH, g_root, L"fonts\\MPLUSRounded1c-Bold.ttf");
    if (mtime(p) > built) return 1;
    char id[32], line[256];
    launcher_id(id, sizeof id);
    path_join(p, MAX_PATH, g_root, L"game\\lang");
    path_join(p, MAX_PATH, p, code);
    path_join(p, MAX_PATH, p, L"lang.ini");
    FILE *f = _wfopen(p, L"rb");
    int same = 0;
    while (f && fgets(line, sizeof line, f)) same |= !strcmp(line, id);
    if (f) fclose(f);
    return !same;
}

/* Arma los idiomas incluidos (todos, o solo los desactualizados). Devuelve cuántos armó. */
static int build_builtin_langs(int only_stale) {
    wchar_t pat[MAX_PATH];
    path_join(pat, MAX_PATH, g_root, L"lang\\*.txt");
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat, &fd);
    int n = 0;
    prune_langs();
    if (h == INVALID_HANDLE_VALUE) return 0;
    do {
        wchar_t code[64];
        wcsncpy(code, fd.cFileName, 63); code[63] = 0;
        wchar_t *dot = wcsrchr(code, L'.');
        if (dot) *dot = 0;
        if (!_wcsicmp(code, L"letras") || wcschr(code, L'_')) continue;   /* letras.txt y <código>_imagenes.txt */
        if (base_name()[0]) {   /* sobre una ISO traducida saldrían a medias: traducen el texto japonés */
            wchar_t dir[MAX_PATH];
            path_join(dir, MAX_PATH, g_root, L"game\\lang");
            path_join(dir, MAX_PATH, dir, code);
            if (GetFileAttributesW(dir) != INVALID_FILE_ATTRIBUTES) delete_tree(dir);
            char c8[64];
            WideCharToMultiByte(CP_UTF8, 0, code, -1, c8, sizeof c8, NULL, NULL);
            if (!strcmp(g_settings.lang, c8)) { g_settings.lang[0] = 0; save_options(); }
            continue;
        }
        if (only_stale && !lang_stale(code)) continue;
        logf_(L"  idioma %s...", code);
        n += build_lang(code);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return n;
}

static int game_ready(void) {
    wchar_t a[MAX_PATH], b[MAX_PATH];
    path_join(a, MAX_PATH, g_root, L"build\\game\\diva_extend.exe");
    path_join(b, MAX_PATH, g_root, L"game\\jp\\PSP_GAME\\SYSDIR\\NPJH50465_EBOOT.reloc.elf");
    return file_exists(a) && file_exists(b);
}

static DWORD WINAPI relink_thread(LPVOID arg) {
    (void)arg;
    if (!ffmpeg_ready()) fetch_ffmpeg();
    if (!sdk_changed()) { PostMessageW(g_wnd, WM_APP_DONE, 4, 0); return 0; }
    logf_(L"El runtime cambió con la actualización: volviendo a enlazar el juego...");
    PostMessageW(g_wnd, WM_APP_DONE, update_game() ? 4 : 5, 0);
    return 0;
}

/* Botón «Android»: exporta junto al launcher (mismo disco: enlaces duros, sin espacio extra). Se borra antes
 * lo exportado la vez anterior: los idiomas quitados y las partidas viejas no deben quedarse. */
static DWORD WINAPI android_thread(LPVOID arg) {
    (void)arg;
    wchar_t dest[MAX_PATH];
    path_join(dest, MAX_PATH, g_root, L"Android\\DivaExtendRecomp");
    delete_tree(dest);
    PostMessageW(g_wnd, WM_APP_DONE, export_android(dest) ? 9 : 10, 0);
    return 0;
}

/* Al abrir el launcher, los idiomas incluidos que falten o hayan cambiado con una actualización (así un
 * idioma nuevo sale en «Idioma» sin tener que pulsar JUGAR antes). */
static DWORD WINAPI langs_thread(LPVOID arg) {
    (void)arg;
    PostMessageW(g_wnd, WM_APP_DONE, 8, build_builtin_langs(1));
    return 0;
}

static HANDLE g_game;   /* el juego lanzado, para no abrir otro encima (las dos copias pisarían las partidas) */

static void play(void) {
    if (g_game && WaitForSingleObject(g_game, 0) == WAIT_TIMEOUT) { set_status(T(L"El juego ya está en marcha.")); return; }
    /* una actualización trajo otro runtime (el exe viejo podría no arrancar) o faltan las DLL de los
     * vídeos (instalaciones anteriores a la 0.8; se intenta una vez por sesión) */
    if (sdk_changed() || (package_mode() && !g_ffmpeg_tried && !ffmpeg_ready())) {
        if (InterlockedCompareExchange(&g_busy, 1, 0) != 0) return;
        set_status(sdk_changed() ? T(L"Actualizando el juego al runtime nuevo (unos segundos)...")
                                 : T(L"Descargando FFmpeg para los vídeos del juego (77 MB, una sola vez)..."));
        CloseHandle(CreateThread(NULL, 0, relink_thread, NULL, 0, NULL));
        return;
    }
    /* una traducción incluida que falte o haya cambiado (actualización del port) se rehace aquí: ~1 s */
    if (build_builtin_langs(1)) scan_langs();
    save_options();
    wchar_t exe[MAX_PATH], cwd[MAX_PATH], cmd[2048], logp[MAX_PATH];
    path_join(exe, MAX_PATH, g_root, L"build\\game\\diva_extend.exe");
    path_join(cwd, MAX_PATH, g_root, L"build\\game");
    path_join(logp, MAX_PATH, cwd, L"run.txt");
    wchar_t elf[MAX_PATH], disc[MAX_PATH];
    path_join(elf, MAX_PATH, g_root, L"game\\jp\\PSP_GAME\\SYSDIR\\NPJH50465_EBOOT.reloc.elf");
    path_join(disc, MAX_PATH, g_root, L"game\\jp");
    const int li = lang_index();
    if (li) {   /* traducción: su EBOOT (textos) y su disco (enlaces a game\jp + sus archivos) */
        wchar_t dir[MAX_PATH], wid[32];
        MultiByteToWideChar(CP_UTF8, 0, g_lang_id[li - 1], -1, wid, 32);
        path_join(dir, MAX_PATH, g_root, L"game\\lang");
        path_join(dir, MAX_PATH, dir, wid);
        path_join(elf, MAX_PATH, dir, L"eboot.reloc.elf");
        path_join(disc, MAX_PATH, dir, L"disc");
    }
    _snwprintf(cmd, 2048, L"\"%s\" \"%s\" \"%s\" \"%s\\game\\data\"", exe, elf, disc, g_root);
    SECURITY_ATTRIBUTES sa = { sizeof sa, NULL, TRUE };
    wchar_t prevp[MAX_PATH];   /* si el juego se cerró y lo vuelves a abrir, su registro no se pierde */
    path_join(prevp, MAX_PATH, cwd, L"run.prev.txt");
    MoveFileExW(logp, prevp, MOVEFILE_REPLACE_EXISTING);
    HANDLE lf = CreateFileW(logp, GENERIC_WRITE, FILE_SHARE_READ, &sa, CREATE_ALWAYS, 0, NULL);
    STARTUPINFOW si = { sizeof si };
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdError = lf; si.hStdOutput = lf; si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    SetEnvironmentVariableW(L"DIVAEX_MUTE", L"0");
    SetEnvironmentVariableW(L"DIVAEX_AUTO", L"0");
    SetEnvironmentVariableW(L"DIVAEX_UI", (const wchar_t *const[]){ L"es", L"en", L"ja", L"pt" }[g_ui]);   /* sus avisos, en el idioma de la interfaz */
    PROCESS_INFORMATION pi;
    /* el juego es de consola (escribe su registro en run.txt): sin CREATE_NO_WINDOW abriría una terminal */
    if (CreateProcessW(NULL, cmd, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, cwd, &si, &pi)) {
        if (g_game) CloseHandle(g_game);
        g_game = pi.hProcess;
        CloseHandle(pi.hThread);
        set_status(T(L"¡A cantar! El juego está en marcha."));
    } else set_status(T(L"No se pudo iniciar el juego."));
    if (lf != INVALID_HANDLE_VALUE) CloseHandle(lf);
}

/* ---- dibujo: superficies de 32 bits, mezcla y formas ------------------------ */

#define WIN_W 960
#define WIN_H 540
#define C_TEAL  0x39C5BBu
#define C_TEAL2 0x86CECBu
#define C_PINK  0xE4007Fu
#define C_WHITE 0xFFFFFFu
#define C_GREY  0xAAB4C8u
#define C_DIM   0x6E7787u   /* textos secundarios y deshabilitados */
#define C_INK   0x0C1016u   /* paneles: casi negro, sin tinte azul */
#define C_TEAL3 0x2A9990u   /* turquesa pulsado */

typedef struct { int w, h; uint32_t *px; HBITMAP bmp; HDC dc; } surf;

static int surf_make(surf *s, int w, int h) {
    BITMAPINFO bi = { 0 };
    bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
    s->dc = CreateCompatibleDC(NULL);
    s->bmp = CreateDIBSection(s->dc, &bi, DIB_RGB_COLORS, (void **)&s->px, NULL, 0);
    if (!s->bmp) return 0;
    SelectObject(s->dc, s->bmp);
    s->w = w; s->h = h;
    return 1;
}

static inline uint32_t mix(uint32_t dst, uint32_t rgb, int a /* 0..255 */) {
    const int r = (rgb >> 16) & 255, g = (rgb >> 8) & 255, b = rgb & 255;
    const int dr = (dst >> 16) & 255, dg = (dst >> 8) & 255, db = dst & 255;
    return ((uint32_t)(dr + ((r - dr) * a >> 8)) << 16) | ((uint32_t)(dg + ((g - dg) * a >> 8)) << 8) | (uint32_t)(db + ((b - db) * a >> 8));
}

/* Rectángulo redondeado con borde suavizado y transparencia. */
static void fill_rrect(surf *s, int x, int y, int w, int h, int r, uint32_t rgb, int alpha) {
    for (int j = 0; j < h; j++) {
        const int py = y + j;
        if (py < 0 || py >= s->h) continue;
        for (int i = 0; i < w; i++) {
            const int px = x + i;
            if (px < 0 || px >= s->w) continue;
            int cov = 256;
            const int cx = i < r ? r : i >= w - r ? w - r - 1 : -1, cy = j < r ? r : j >= h - r ? h - r - 1 : -1;
            if (cx >= 0 && cy >= 0) {
                const float dx = (float)(i - cx), dy = (float)(j - cy);
                const float d = sqrtf(dx * dx + dy * dy) - (float)r + 0.5f;
                if (d >= 1.0f) continue;
                if (d > 0.0f) cov = (int)((1.0f - d) * 256.0f);
            }
            uint32_t *p = &s->px[py * s->w + px];
            *p = mix(*p, rgb, alpha * cov >> 8);
        }
    }
}

/* Contorno redondeado (aproximado como anillo entre dos rellenos). */
static void stroke_rrect(surf *s, int x, int y, int w, int h, int r, uint32_t rgb, int alpha, int thick) {
    for (int j = 0; j < h; j++) {
        const int py = y + j;
        if (py < 0 || py >= s->h) continue;
        for (int i = 0; i < w; i++) {
            const int px = x + i;
            if (px < 0 || px >= s->w) continue;
            const int cx = i < r ? r : i >= w - r ? w - r - 1 : i, cy = j < r ? r : j >= h - r ? h - r - 1 : j;
            float d;
            if ((i < r || i >= w - r) && (j < r || j >= h - r)) {
                const float dx = (float)(i - cx), dy = (float)(j - cy);
                d = (float)r - sqrtf(dx * dx + dy * dy);
            } else {
                const int e = i < j ? i : j, e2 = (w - 1 - i) < (h - 1 - j) ? (w - 1 - i) : (h - 1 - j);
                d = (float)(e < e2 ? e : e2);
            }
            (void)cx; (void)cy;
            if (d < -0.5f || d > (float)thick + 0.5f) continue;
            float cov = 1.0f;
            if (d < 0.5f) cov = d + 0.5f;
            else if (d > (float)thick - 0.5f) cov = (float)thick + 0.5f - d;
            if (cov <= 0.0f) continue;
            uint32_t *p = &s->px[py * s->w + px];
            *p = mix(*p, rgb, (int)(alpha * cov));
        }
    }
}

static HFONT g_f_title, g_f_sub, g_f_btn, g_f_big, g_f_txt, g_f_small, g_f_check;

static HFONT font(const wchar_t *face, int px, int weight) {
    return CreateFontW(-px, 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                       CLEARTYPE_QUALITY, DEFAULT_PITCH, face);
}

static void text(surf *s, HFONT f, uint32_t rgb, int x, int y, int w, int h, UINT fmt, const wchar_t *t) {
    SelectObject(s->dc, f);
    SetBkMode(s->dc, TRANSPARENT);
    SetTextColor(s->dc, RGB((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255));
    RECT r = { x, y, x + w, y + h };
    DrawTextW(s->dc, t, -1, &r, fmt | DT_NOPREFIX);
}

/* Etiqueta en mayúsculas y con algo de aire entre letras (encabezados y pestañas). */
static void caps(surf *s, HFONT f, uint32_t rgb, int x, int y, int w, int h, UINT fmt, const wchar_t *t) {
    wchar_t u[96];
    wcsncpy(u, t, 95); u[95] = 0;
    CharUpperW(u);
    SetTextCharacterExtra(s->dc, 1);
    text(s, f, rgb, x, y, w, h, fmt, u);
    SetTextCharacterExtra(s->dc, 0);
}

/* Botón secundario: un bloque claro y plano, sin contorno. */
static void flat_button(surf *s, int x, int y, int w, int h, const wchar_t *label, int on, int hov, int prs) {
    fill_rrect(s, x, y, w, h, 4, C_WHITE, !on ? 10 : prs ? 22 : hov ? 46 : 26);
    text(s, g_f_btn, on ? C_WHITE : C_DIM, x, y, w, h, DT_CENTER | DT_VCENTER | DT_SINGLELINE, label);
}

/* Casilla de verificación: llena de turquesa con su marca, o solo el borde. */
static void draw_check(surf *s, int x, int y, int on, int hov) {
    if (on) {
        fill_rrect(s, x, y, 18, 18, 3, hov ? C_TEAL2 : C_TEAL, 255);
        text(s, g_f_check, C_INK, x, y, 18, 18, DT_CENTER | DT_VCENTER | DT_SINGLELINE, L"\x2713");
    } else stroke_rrect(s, x, y, 18, 18, 3, C_WHITE, hov ? 200 : 110, 2);
}

/* ---- imágenes con WIC ---------------------------------------------------------- */

static IWICImagingFactory *g_wic;

static uint32_t *load_image(const wchar_t *path, int *w, int *h) {
    if (!g_wic || !file_exists(path)) return NULL;
    IWICBitmapDecoder *dec = NULL; IWICBitmapFrameDecode *fr = NULL; IWICFormatConverter *cv = NULL;
    uint32_t *px = NULL; UINT uw = 0, uh = 0;
    if (SUCCEEDED(IWICImagingFactory_CreateDecoderFromFilename(g_wic, path, NULL, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &dec)) &&
        SUCCEEDED(IWICBitmapDecoder_GetFrame(dec, 0, &fr)) &&
        SUCCEEDED(IWICImagingFactory_CreateFormatConverter(g_wic, &cv)) &&
        SUCCEEDED(IWICFormatConverter_Initialize(cv, (IWICBitmapSource *)fr, &GUID_WICPixelFormat32bppBGRA,
                                                 WICBitmapDitherTypeNone, NULL, 0.0, WICBitmapPaletteTypeCustom)) &&
        SUCCEEDED(IWICBitmapSource_GetSize((IWICBitmapSource *)cv, &uw, &uh))) {
        px = (uint32_t *)malloc((size_t)uw * uh * 4);
        if (px && FAILED(IWICBitmapSource_CopyPixels((IWICBitmapSource *)cv, NULL, uw * 4, uw * uh * 4, (BYTE *)px))) { free(px); px = NULL; }
    }
    if (cv) IWICFormatConverter_Release(cv);
    if (fr) IWICBitmapFrameDecode_Release(fr);
    if (dec) IWICBitmapDecoder_Release(dec);
    *w = (int)uw; *h = (int)uh;
    return px;
}

/* Muestreo bilineal de una imagen BGRA (sin premultiplicar). */
static uint32_t sample(const uint32_t *img, int iw, int ih, float u, float v, int *alpha) {
    float x = u * iw - 0.5f, y = v * ih - 0.5f;
    if (x < 0) x = 0; if (y < 0) y = 0;
    int x0 = (int)x, y0 = (int)y, x1 = x0 + 1 < iw ? x0 + 1 : x0, y1 = y0 + 1 < ih ? y0 + 1 : y0;
    const float fx = x - x0, fy = y - y0;
    float acc[4] = { 0 };
    const uint32_t q[4] = { img[y0 * iw + x0], img[y0 * iw + x1], img[y1 * iw + x0], img[y1 * iw + x1] };
    const float wq[4] = { (1 - fx) * (1 - fy), fx * (1 - fy), (1 - fx) * fy, fx * fy };
    for (int k = 0; k < 4; k++)
        for (int c = 0; c < 4; c++) acc[c] += (float)((q[k] >> (c * 8)) & 255) * wq[k];
    *alpha = (int)acc[3];
    return ((uint32_t)acc[2] << 16) | ((uint32_t)acc[1] << 8) | (uint32_t)acc[0];
}

/* ---- escena ----------------------------------------------------------------- */

static surf g_back, g_bg;
static uint32_t *g_icon; static int g_icon_w, g_icon_h;
static int g_has_art;

/* Fondo: el arte del juego (PIC1.PNG de tu ISO) a pantalla completa, con un velo
 * oscuro a la izquierda para leer; sin ISO, un degradado turquesa. */
/* Las pantallas de carga (load_00..31.png de Diva2ExData.cpk) salen de tu copia del juego cuando se
 * eligen, a game\data\launcher\fondos. Son texturas de 512×512 con la pantalla de 480×272 en medio. */
#define LOAD_SCREENS 32
#define DATA_CPK L"game\\jp\\PSP_GAME\\USRDIR\\media\\afs\\Diva2ExData.cpk"
static int g_bg_random;   /* la pantalla al azar de esta sesión (1..32) */

static int load_screen_file(int n, wchar_t *out) {
    wchar_t dir[MAX_PATH], name[32], cpkp[MAX_PATH];
    path_join(dir, MAX_PATH, g_root, L"game\\data\\launcher\\fondos");
    _snwprintf(name, 32, L"load_%02d.png", n - 1);
    path_join(out, MAX_PATH, dir, name);
    if (file_exists(out)) return 1;
    path_join(cpkp, MAX_PATH, g_root, DATA_CPK);
    FILE *f = _wfopen(cpkp, L"rb");
    if (!f) return 0;
    cpk c;
    cpk_entry e;
    char an[32];
    snprintf(an, sizeof an, "load_%02d.png", n - 1);
    uint8_t *png = cpk_open(f, &c) && cpk_find(&c, an, &e) && e.size == e.extract ? cpk_read(f, &e) : NULL;
    if (png) {
        mkdirs(dir);
        FILE *o = _wfopen(out, L"wb");
        if (o) { fwrite(png, 1, e.size, o); fclose(o); }
        free(png);
    }
    cpk_close(&c);
    fclose(f);
    return png && file_exists(out);
}

static int load_screens_available(void) {
    wchar_t p[MAX_PATH];
    path_join(p, MAX_PATH, g_root, DATA_CPK);
    return file_exists(p);
}

static void build_background(void) {
    wchar_t pic[MAX_PATH], ico[MAX_PATH];
    path_join(pic, MAX_PATH, g_root, L"game\\data\\launcher\\PIC1.PNG");
    path_join(ico, MAX_PATH, g_root, L"game\\data\\launcher\\ICON0.PNG");
    if (!file_exists(pic)) path_join(pic, MAX_PATH, g_root, L"game\\jp\\PSP_GAME\\PIC1.PNG");   /* ya extraída */
    if (!file_exists(ico)) path_join(ico, MAX_PATH, g_root, L"game\\jp\\PSP_GAME\\ICON0.PNG");
    int iw = 0, ih = 0;
    uint32_t *img = NULL;
    int n = g_settings.background;
    if (n < 0) { if (!g_bg_random) g_bg_random = 1 + rand() % LOAD_SCREENS; n = g_bg_random; }
    wchar_t load[MAX_PATH];
    if (n > 0 && load_screen_file(n, load) && (img = load_image(load, &iw, &ih)) && iw == 512 && ih == 512) {
        for (int y = 0; y < 272; y++) memmove(img + y * 480, img + (y + 120) * 512 + 16, 480 * 4);   /* recorta la pantalla */
        iw = 480; ih = 272;
    } else {
        free(img);
        img = load_image(pic, &iw, &ih);
    }
    g_has_art = img != NULL;
    free(g_icon);
    g_icon = load_image(ico, &g_icon_w, &g_icon_h);
    for (int y = 0; y < WIN_H; y++)
        for (int x = 0; x < WIN_W; x++) {
            uint32_t c;
            if (img) {
                /* "cover": llena la ventana conservando la proporción */
                const float sx = (float)WIN_W / iw, sy = (float)WIN_H / ih, sc = sx > sy ? sx : sy;
                const float u = ((x - (WIN_W - iw * sc) / 2) / sc) / iw, v = ((y - (WIN_H - ih * sc) / 2) / sc) / ih;
                int a;
                c = sample(img, iw, ih, u < 0 ? 0 : u > 1 ? 1 : u, v < 0 ? 0 : v > 1 ? 1 : v, &a);
            } else c = mix(0x1A2230u, C_INK, y * 255 / WIN_H);
            /* La franja de la izquierda casi tapa el arte (ahí se lee); después se abre en
             * un tramo corto, y abajo oscurece un poco para el panel de opciones. */
            int veil = x < 420 ? 236 : x < 560 ? 236 - (x - 420) * 176 / 140 : 60;
            const int low = y > 300 ? (y - 300) * 60 / (WIN_H - 300) : 0;
            const int top = y < 84 ? (84 - y) * 190 / 84 : 0;   /* para leer las pestañas de arriba */
            veil += low > top ? low : top;
            if (veil > 240) veil = 240;
            g_bg.px[y * WIN_W + x] = mix(c, C_INK, img ? veil : 0);
        }
    free(img);
}

static float g_time;   /* para la barra de progreso mientras se prepara */
static int g_redraw;   /* fotogramas por pintar: en reposo, ninguno. Unos cuantos, porque algún panel resalta con las casillas del anterior */
#define REDRAW 5

/* ---- widgets ----------------------------------------------------------------- */

enum { W_BUTTON, W_SELECT, W_TOGGLE, W_SLIDER };
enum { A_PLAY = 1, A_PREPARE, A_PICK, A_SAVES, A_LOG, A_RENDER, A_SCALE, A_WINDOW, A_SMOOTH, A_FPS, A_FPS60, A_VSYNC, A_VOLUME, A_DLC, A_LANG, A_CTL, A_UPDATE, A_BG, A_TEXF, A_ANISO, A_WIDE, A_NEWS, A_LOGSAVE, A_ANDROID };
typedef struct { int kind, id; RECT r; } widget;
static widget g_w[32]; static int g_nw;
static int g_hover = -1, g_press = -1, g_drag = -1;
static int g_show_log;

/* ---- pantalla de DLC ---------------------------------------------------------------- */

static int g_show_dlc, g_dlc_tab, g_dlc_scroll, g_dlc_hover = -1;
static volatile LONG g_dlc_busy;
static wchar_t g_dlc_msg[320];
enum { DH_TAB = 1, DH_TOGGLE, DH_REMOVE, DH_ADD_ZIP, DH_ADD_DIR, DH_KEY, DH_PAD, DH_RESET };   /* g_dh: DLC o controles */
static int g_show_ctl, g_ctl_wait = -1;   /* panel de controles; botón que espera su tecla */
static int g_ctl_pad_wait = -1;            /* botón de la PSP que espera un botón del mando */
static ULONGLONG g_ctl_pad_until;          /* la espera se cancela sola a los 6 s */
typedef struct { RECT r; int action, arg; } dlc_hit;
static dlc_hit g_dh[160];
static int g_ndh;
static void draw_dlc(surf *s);
static void draw_ctl(surf *s);
static void nav_draw(surf *s);

static void dlc_hit_add(int x, int y, int w, int h, int action, int arg) {
    if (g_ndh < (int)(sizeof g_dh / sizeof *g_dh)) { SetRect(&g_dh[g_ndh].r, x, y, x + w, y + h); g_dh[g_ndh].action = action; g_dh[g_ndh].arg = arg; g_ndh++; }
}

/* Pestañas: 0 canciones (B, y D sin canción), 1 módulos (C), 2 cuarto (E–H), 3 otros. */
static int dlc_tab_of(char c) { return c == 'B' || c == 'D' ? 0 : c == 'C' ? 1 : c >= 'E' && c <= 'H' ? 2 : 3; }

/* El audio (D) de una canción (B) del mismo paquete no se lista aparte: va con ella. */
static int dlc_hidden(const dlc_item *it, int n, int i) {
    if (it[i].category != 'D') return 0;
    for (int k = 0; k < n; k++)
        if (it[k].category == 'B' && it[k].number == it[i].number && !wcscmp(it[k].pack, it[i].pack)) return 1;
    return 0;
}

#define LOG_LINES 120
static wchar_t *g_lines[LOG_LINES]; static int g_nlines;
static int g_step;   /* paso actual de la preparación (0..6) */

static void log_push(wchar_t *s) {
    if (g_nlines == LOG_LINES) { free(g_lines[0]); memmove(g_lines, g_lines + 1, (LOG_LINES - 1) * sizeof *g_lines); g_nlines--; }
    g_lines[g_nlines++] = s;
}

/* Registro vacío: muestra el final de build\game\run.txt (la última partida) o una explicación. */
static void log_fill_idle(void) {
    if (g_nlines || g_busy) return;
    wchar_t p[MAX_PATH]; path_join(p, MAX_PATH, g_root, L"build\\game\\run.txt");
    FILE *f = _wfopen(p, L"rb");
    if (f) {
        static char tail[8192];
        _fseeki64(f, 0, SEEK_END);
        const long long size = _ftelli64(f), from = size > (long long)sizeof tail - 1 ? size - ((long long)sizeof tail - 1) : 0;
        _fseeki64(f, from, SEEK_SET);
        const size_t n = fread(tail, 1, sizeof tail - 1, f);
        fclose(f);
        tail[n] = 0;
        if (n) {
            log_push(_wcsdup(L"Última partida (build\\game\\run.txt):"));
            char *line = tail;
            if (from) { char *nl = strchr(line, '\n'); line = nl ? nl + 1 : line; }   /* línea incompleta */
            while (*line) {
                char *nl = strchr(line, '\n');
                if (nl) *nl = 0;
                const size_t len = strlen(line);
                if (len && line[len - 1] == '\r') line[len - 1] = 0;
                if (*line) {
                    wchar_t w[512]; MultiByteToWideChar(CP_UTF8, 0, line, -1, w, 512); w[511] = 0;
                    wchar_t *d = (wchar_t *)malloc((wcslen(w) + 3) * sizeof *d);
                    _snwprintf(d, wcslen(w) + 3, L"  %s", w);
                    log_push(d);
                }
                if (!nl) break;
                line = nl + 1;
            }
            while (g_nlines > 11) { free(g_lines[1]); memmove(g_lines + 1, g_lines + 2, (g_nlines - 2) * sizeof *g_lines); g_nlines--; }
            return;
        }
    }
    log_push(_wcsdup(T(L"Aquí verás el progreso al preparar el juego.")));
    log_push(_wcsdup(T(L"Después de jugar, aquí aparece lo que escribió el juego.")));
}

/* «Exportar registro»: un .txt en el Escritorio para adjuntarlo a un issue, con la versión, Windows, la
 * gráfica, settings.ini, el registro del launcher y las dos últimas partidas. La carpeta del usuario sale
 * como %USERPROFILE%, porque lleva su nombre. Nada del juego: solo lo que escribieron launcher y juego. */
static char g_prof[2][MAX_PATH];   /* C:\Users\x y C:/Users/x */
static void put_masked(FILE *f, const char *s) {
    for (;;) {
        const char *at = NULL;
        size_t al = 0;
        for (int k = 0; k < 2; k++) {
            const size_t l = strlen(g_prof[k]);
            const char *h = l ? strstr(s, g_prof[k]) : NULL;
            if (h && (!at || h < at)) { at = h; al = l; }
        }
        if (!at) { fputs(s, f); return; }
        fwrite(s, 1, (size_t)(at - s), f);
        fputs("%USERPROFILE%", f);
        s = at + al;
    }
}
static void put_file(FILE *f, const wchar_t *path, const char *title) {
    fprintf(f, "\n==== %s ====\n", title);
    FILE *in = _wfopen(path, L"rb");
    if (!in) { fputs("(no existe)\n", f); return; }
    _fseeki64(in, 0, SEEK_END);   /* solo el final: un registro de horas no cabe en un issue */
    const long long size = _ftelli64(in);
    _fseeki64(in, size > 262144 ? size - 262144 : 0, SEEK_SET);
    static char line[4096];
    if (size > 262144) { fputs("(...)\n", f); if (!fgets(line, sizeof line, in)) line[0] = 0; }
    while (fgets(line, sizeof line, in)) put_masked(f, line);
    fclose(in);
}
static void export_log(void) {
    wchar_t prof[MAX_PATH], desk[MAX_PATH], out[MAX_PATH], name[96], p[MAX_PATH];
    g_prof[0][0] = g_prof[1][0] = 0;
    if (GetEnvironmentVariableW(L"USERPROFILE", prof, MAX_PATH)) {
        WideCharToMultiByte(CP_UTF8, 0, prof, -1, g_prof[0], MAX_PATH, NULL, NULL);
        strcpy(g_prof[1], g_prof[0]);
        for (char *c = g_prof[1]; *c; c++) if (*c == '\\') *c = '/';
    }
    if (FAILED(SHGetFolderPathW(NULL, CSIDL_DESKTOPDIRECTORY, NULL, 0, desk))) wcscpy(desk, g_root);
    SYSTEMTIME t; GetLocalTime(&t);
    _snwprintf(name, 96, L"DivaExtendRecomp-registro-%04d%02d%02d-%02d%02d%02d.txt", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    path_join(out, MAX_PATH, desk, name);
    FILE *f = _wfopen(out, L"wb");
    if (!f) { set_status(T(L"No se pudo guardar el registro.")); return; }
    RTL_OSVERSIONINFOW v = { sizeof v };
    LONG (WINAPI *rtl)(RTL_OSVERSIONINFOW *) = (LONG (WINAPI *)(RTL_OSVERSIONINFOW *))(void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion");
    if (rtl) rtl(&v);
    DISPLAY_DEVICEW dd = { sizeof dd };
    char gpu[256] = "?";
    for (DWORD i = 0; EnumDisplayDevicesW(NULL, i, &dd, 0); i++)
        if (dd.StateFlags & DISPLAY_DEVICE_PRIMARY_DEVICE) { WideCharToMultiByte(CP_UTF8, 0, dd.DeviceString, -1, gpu, sizeof gpu, NULL, NULL); break; }
    fprintf(f, "DivaExtendRecomp %s\nWindows %lu.%lu.%lu\nGPU: %s\nFecha: %04d-%02d-%02d %02d:%02d\n", DIVAEX_VERSION,
            v.dwMajorVersion, v.dwMinorVersion, v.dwBuildNumber, gpu, t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute);
    path_join(p, MAX_PATH, g_root, L"game\\data\\settings.ini");
    put_file(f, p, "settings.ini");
    fputs("\n==== Launcher ====\n", f);
    for (int i = 0; i < g_nlines; i++) {
        char u8[2048];
        WideCharToMultiByte(CP_UTF8, 0, g_lines[i], -1, u8, sizeof u8, NULL, NULL);
        put_masked(f, u8);
        fputc('\n', f);
    }
    path_join(p, MAX_PATH, g_root, L"build\\game\\run.txt");
    put_file(f, p, "run.txt");
    path_join(p, MAX_PATH, g_root, L"build\\game\\run.prev.txt");
    put_file(f, p, "run.prev.txt");
    fclose(f);
    wchar_t msg[256], arg[MAX_PATH + 16];
    _snwprintf(msg, 256, T(L"Registro guardado en el Escritorio: %s"), name);
    msg[255] = 0;
    set_status(msg);
    _snwprintf(arg, MAX_PATH + 16, L"/select,\"%s\"", out);
    if (g_wnd) ShellExecuteW(NULL, L"open", L"explorer.exe", arg, NULL, SW_SHOWNORMAL);
    else logf_(L"%s", msg);
}

static void add_widget(int kind, int id, int x, int y, int w, int h) {
    /* con 20 sitios y 20 controles, «Actualizar a…» escribía fuera y el launcher se cerraba al abrir */
    if (g_nw >= (int)(sizeof g_w / sizeof g_w[0])) return;
    g_w[g_nw].kind = kind; g_w[g_nw].id = id;
    SetRect(&g_w[g_nw].r, x, y, x + w, y + h);
    g_nw++;
}

static void layout(void) {
    g_nw = 0;
    add_widget(W_BUTTON, A_PLAY, 48, 270, 340, 56);
    add_widget(W_BUTTON, A_PREPARE, 48, 336, 340, 40);
    add_widget(W_BUTTON, A_PICK, 48, 384, 108, 38);
    add_widget(W_BUTTON, A_SAVES, 164, 384, 108, 38);
    add_widget(W_BUTTON, A_ANDROID, 280, 384, 108, 38);
    add_widget(W_BUTTON, A_LOGSAVE, 776, 262, 148, 26);   /* dentro del registro; solo con él abierto */
    add_widget(W_SELECT, A_LANG, 592, 138, 324, 30);
    add_widget(W_SELECT, A_BG, 592, 172, 324, 30);
    add_widget(W_SELECT, A_RENDER, 592, 206, 324, 30);
    add_widget(W_SELECT, A_SCALE, 592, 240, 324, 30);
    add_widget(W_SELECT, A_WINDOW, 592, 274, 324, 30);
    add_widget(W_SELECT, A_TEXF, 592, 308, 324, 30);
    add_widget(W_SELECT, A_FPS60, 592, 342, 324, 30);
    add_widget(W_TOGGLE, A_SMOOTH, 592, 380, 156, 28);
    add_widget(W_TOGGLE, A_FPS, 760, 380, 156, 28);
    add_widget(W_TOGGLE, A_VSYNC, 592, 410, 156, 28);
    add_widget(W_TOGGLE, A_ANISO, 760, 410, 156, 28);
    add_widget(W_TOGGLE, A_WIDE, 592, 440, 156, 28);
    add_widget(W_SLIDER, A_VOLUME, 592, 476, 324, 28);
    add_widget(W_BUTTON, A_LOG, 846, 22, 90, 30);
    add_widget(W_BUTTON, A_DLC, 756, 22, 90, 30);
    add_widget(W_BUTTON, A_CTL, 652, 22, 104, 30);
    if (g_update_tag[0]) add_widget(W_BUTTON, A_UPDATE, 452, 22, 190, 30);
    if (g_news) add_widget(W_BUTTON, A_NEWS, g_update_tag[0] ? 262 : 452, 22, 190, 30);   /* el último: al irse no mueve a los demás */
}

static int enabled(int id) {
    if (g_busy && (id == A_PLAY || id == A_PREPARE || id == A_PICK || id == A_ANDROID)) return 0;
    if (g_busy && id == A_UPDATE) return 0;
    if (id == A_PLAY || id == A_ANDROID) return game_ready();
    if (id == A_LOGSAVE) return g_show_log;
    if (id == A_PREPARE) return g_iso_path[0] != 0;
    if (id == A_BG) return load_screens_available();
    if (id == A_TEXF || id == A_ANISO || id == A_WIDE) return g_settings.renderer != DIVAEX_SOFTWARE;
    return 1;
}

/* Hz del monitor donde está el launcher (el juego lee el suyo al empezar cada canción), o 0. */
static int monitor_hz(void) {
    MONITORINFOEXW mi = { .cbSize = sizeof mi };
    DEVMODEW dm = { .dmSize = sizeof dm };
    if (GetMonitorInfoW(MonitorFromWindow(g_wnd, MONITOR_DEFAULTTOPRIMARY), (MONITORINFO *)&mi) &&
        EnumDisplaySettingsW(mi.szDevice, ENUM_CURRENT_SETTINGS, &dm) && dm.dmDisplayFrequency > 1)
        return (int)dm.dmDisplayFrequency;
    return 0;
}

static void select_text(int id, wchar_t *out) {
    const wchar_t *const WIN[] = { T(L"Ventana"), T(L"Sin bordes"), T(L"Pantalla completa") };
    switch (id) {
    case A_RENDER: {
        const wchar_t *const RENDER[DIVAEX_RENDERERS] = { L"OpenGL 3.3", L"Vulkan (beta)", L"Direct3D 11 (beta)", T(L"Software (sin GPU)") };
        wcscpy(out, RENDER[g_settings.renderer]);
        break;
    }
    case A_BG:
        if (g_settings.background > 0) _snwprintf(out, 64, T(L"Pantalla de carga %d"), g_settings.background);
        else wcscpy(out, g_settings.background < 0 ? T(L"Pantalla de carga al azar") : T(L"Portada del juego"));
        break;
    case A_SCALE: _snwprintf(out, 64, L"%dx  ·  %d×%d", g_settings.scale, 480 * g_settings.scale, 272 * g_settings.scale); break;
    case A_WINDOW: wcscpy(out, WIN[g_settings.window_mode]); break;
    case A_TEXF: wcscpy(out, g_settings.tex_filter == 1 ? T(L"Suaves") : g_settings.tex_filter == 2 ? T(L"Píxel nítido") : T(L"Como el juego")); break;
    case A_FPS60:   /* 2: 60, y en las canciones los Hz del monitor donde esté la ventana del juego */
        if (g_settings.fps60 != 2) wcscpy(out, g_settings.fps60 ? L"60" : T(L"30 (como la PSP)"));
        else if (monitor_hz() > 60) _snwprintf(out, 64, T(L"60 · %d en canciones"), monitor_hz());
        else wcscpy(out, T(L"60 · el monitor en canciones"));
        break;
    case A_LANG: { const int li = lang_index(); wcsncpy(out, li ? g_lang_name[li - 1] : base_name()[0] ? base_name() : T(L"Japonés (original)"), 63); out[63] = 0; break; }
    default: out[0] = 0;
    }
}

static const wchar_t *select_label(int id) {
    return id == A_RENDER ? T(L"Gráficos") : id == A_SCALE ? T(L"Resolución") : id == A_LANG ? T(L"Idioma") : id == A_BG ? T(L"Fondo") : id == A_TEXF ? T(L"Texturas") : id == A_FPS60 ? L"FPS" : T(L"Pantalla");
}

static void draw_button(surf *s, const widget *w, int i) {
    wchar_t update_label[64];
    _snwprintf(update_label, 64, T(L"Actualizar a %s"), g_update_tag);
    const int x = w->r.left, y = w->r.top, bw = w->r.right - x, bh = w->r.bottom - y;
    const int on = enabled(w->id), hov = on && g_hover == i, prs = on && g_press == i;
    const wchar_t *label = w->id == A_PLAY ? T(L"\x25B6  JUGAR") : w->id == A_PREPARE ? T(L"Preparar juego")
                         : w->id == A_PICK ? T(L"Elegir ISO") : w->id == A_SAVES ? T(L"Partidas") : w->id == A_ANDROID ? L"Android"
                         : w->id == A_DLC ? (g_show_dlc ? T(L"Cerrar") : L"DLC")
                         : w->id == A_CTL ? (g_show_ctl ? T(L"Cerrar") : T(L"Controles"))
                         : w->id == A_UPDATE ? update_label
                         : w->id == A_NEWS ? T(L"¿Qué hay de nuevo?")
                         : w->id == A_LOGSAVE ? T(L"Exportar registro")
                         : g_show_log ? T(L"Ocultar") : T(L"Registro");
    if (w->id == A_PLAY) {   /* el único bloque de color de la pantalla */
        fill_rrect(s, x, y, bw, bh, 4, !on ? 0x262D38u : prs ? C_TEAL3 : hov ? C_TEAL2 : C_TEAL, 255);
        caps(s, g_f_big, on ? C_INK : C_DIM, x, y, bw, bh, DT_CENTER | DT_VCENTER | DT_SINGLELINE, label);
        return;
    }
    if (w->id == A_LOG || w->id == A_DLC || w->id == A_CTL || w->id == A_UPDATE || w->id == A_NEWS) {
        /* pestañas de arriba: solo texto; la abierta lleva una raya debajo */
        const int open = (w->id == A_LOG && g_show_log) || (w->id == A_DLC && g_show_dlc) || (w->id == A_CTL && g_show_ctl);
        const uint32_t c = w->id == A_UPDATE ? C_PINK : w->id == A_NEWS ? (hov ? C_TEAL2 : C_TEAL) : open || hov ? C_WHITE : C_GREY;
        caps(s, g_f_btn, on ? c : C_DIM, x, y, bw, bh, DT_CENTER | DT_VCENTER | DT_SINGLELINE, label);
        if (open || (hov && w->id != A_UPDATE && w->id != A_NEWS)) fill_rrect(s, x + 18, y + bh, bw - 36, 2, 0, open ? C_TEAL : C_GREY, open ? 255 : 120);
        return;
    }
    flat_button(s, x, y, bw, bh, label, on, hov, prs);
}

static void draw_select(surf *s, const widget *w, int i) {
    const int x = w->r.left, y = w->r.top, bw = w->r.right - x, bh = w->r.bottom - y;
    wchar_t v[64]; select_text(w->id, v);
    const int hov = g_hover == i, on = enabled(w->id);
    /* label a la izquierda (100 px: click() y el mando cuentan con ese ancho), valor con ‹ › a la derecha */
    text(s, g_f_txt, C_GREY, x, y, 96, bh, DT_LEFT | DT_VCENTER | DT_SINGLELINE, select_label(w->id));
    const int bx = x + 100, bwid = bw - 100;
    if (hov && on) fill_rrect(s, bx, y, bwid, bh, 4, C_WHITE, 16);
    const uint32_t arrow = !on ? C_DIM : hov ? C_TEAL : C_GREY;
    text(s, g_f_big, arrow, bx + 4, y - 2, 22, bh, DT_CENTER | DT_VCENTER | DT_SINGLELINE, L"\x2039");
    text(s, g_f_big, arrow, bx + bwid - 26, y - 2, 22, bh, DT_CENTER | DT_VCENTER | DT_SINGLELINE, L"\x203A");
    text(s, g_f_txt, on ? C_WHITE : C_DIM, bx + 28, y, bwid - 56, bh, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, v);
    fill_rrect(s, x, y + bh + 3, bw, 1, 0, C_WHITE, 18);   /* separador */
}

/* La opción que cambia cada interruptor. */
static int *toggle_value(int id) {
    switch (id) {
    case A_SMOOTH: return &g_settings.smooth;
    case A_FPS:    return &g_settings.show_fps;
    case A_ANISO:  return &g_settings.aniso;   /* 0 o 16 (lo que dé la gráfica) */
    case A_WIDE:   return &g_settings.wide;
    default:       return &g_settings.vsync;
    }
}

static void draw_toggle(surf *s, const widget *w, int i) {
    const int x = w->r.left, y = w->r.top, bh = w->r.bottom - y;
    const int on = *toggle_value(w->id) != 0, usable = enabled(w->id);
    draw_check(s, x, y + (bh - 18) / 2, on, usable && g_hover == i);
    text(s, g_f_txt, !usable ? C_DIM : on ? C_WHITE : C_GREY, x + 28, y, 124, bh, DT_LEFT | DT_VCENTER | DT_SINGLELINE,
         w->id == A_SMOOTH ? T(L"Suavizado") : w->id == A_FPS ? T(L"Mostrar FPS")
         : w->id == A_ANISO ? T(L"Anisotrópico") : w->id == A_WIDE ? T(L"Pantalla ancha") : L"VSync");
}

static void draw_slider(surf *s, const widget *w, int i) {
    const int x = w->r.left, y = w->r.top, bw = w->r.right - x, bh = w->r.bottom - y;
    text(s, g_f_txt, C_GREY, x, y, 96, bh, DT_LEFT | DT_VCENTER | DT_SINGLELINE, T(L"Volumen"));
    const int tx = x + 100, tw = bw - 100 - 50;
    const int fill = tw * g_settings.volume / 100, act = g_hover == i || g_drag == i;
    fill_rrect(s, tx, y + bh / 2 - 1, tw, 2, 0, C_WHITE, 50);
    fill_rrect(s, tx, y + bh / 2 - 1, fill, 2, 0, C_TEAL, 255);
    fill_rrect(s, tx + fill - 3, y + bh / 2 - 8, 6, 16, 2, act ? C_TEAL2 : C_WHITE, 255);
    wchar_t t[16]; _snwprintf(t, 16, L"%d%%", g_settings.volume);
    text(s, g_f_txt, C_GREY, tx + tw + 10, y, 44, bh, DT_RIGHT | DT_VCENTER | DT_SINGLELINE, t);
}

static void paint(HDC out) {
    surf *s = &g_back;
    memcpy(s->px, g_bg.px, (size_t)WIN_W * WIN_H * 4);

    /* columna izquierda, sobre la franja oscura del fondo */
    text(s, g_f_title, C_WHITE, 46, 42, 360, 52, DT_LEFT | DT_SINGLELINE | DT_NOCLIP, L"Project DIVA");
    text(s, g_f_sub, C_PINK, 46, 88, 360, 52, DT_LEFT | DT_SINGLELINE | DT_NOCLIP, L"extend");
    text(s, g_f_small, C_DIM, 48, 510, 340, 16, DT_LEFT | DT_SINGLELINE, L"DivaExtendRecomp  v" DIVAEX_VERSION);
    if (g_icon) {   /* ICON0.PNG de tu copia */
        const int iw = 144, ih = 80, ix = 48, iy = 166;
        for (int j = 0; j < ih; j++)
            for (int i = 0; i < iw; i++) {
                int a; const uint32_t c = sample(g_icon, g_icon_w, g_icon_h, (i + 0.5f) / iw, (j + 0.5f) / ih, &a);
                uint32_t *p = &s->px[(iy + j) * WIN_W + ix + i];
                *p = mix(*p, c, a);
            }
    }
    {
        const wchar_t *fn = g_iso_path[0] ? wcsrchr(g_iso_path, L'\\') : NULL;
        const int tx = g_icon ? 206 : 48, tw = g_icon ? 182 : 340;
        text(s, g_f_txt, fn ? C_GREY : C_DIM, tx, 170, tw, 76,
             DT_LEFT | DT_WORDBREAK | DT_END_ELLIPSIS, fn ? fn + 1 : game_ready() ? T(L"Preparada") : T(L"Elige tu ISO para empezar"));
    }

    for (int i = 0; i < g_nw; i++) {
        const widget *w = &g_w[i];
        if (w->kind == W_BUTTON && w->id != A_LOGSAVE) draw_button(s, w, i);
    }

    /* progreso */
    if (g_busy || g_step) {
        const int px = 48, py = 440, pw = 340;
        fill_rrect(s, px, py, pw, 2, 0, C_WHITE, 40);
        const int done = g_busy ? g_step - 1 : g_step;
        fill_rrect(s, px, py, pw * (done < 0 ? 0 : done) / 6 + (g_busy ? (int)(pw / 6 * (0.5f + 0.5f * sinf(g_time * 4))) : 0), 2, 0, C_TEAL, 255);
    }
    text(s, g_f_txt, C_WHITE, 48, 452, 340, 48, DT_LEFT | DT_WORDBREAK | DT_END_ELLIPSIS, g_status_text);

    /* panel de opciones: un bloque oscuro liso, sin contorno */
    fill_rrect(s, 572, 96, 364, 420, 6, C_INK, 225);
    caps(s, g_f_small, C_DIM, 592, 112, 300, 18, DT_LEFT | DT_SINGLELINE, T(L"Opciones"));
    for (int i = 0; i < g_nw; i++) {
        const widget *w = &g_w[i];
        if (w->kind == W_SELECT) draw_select(s, w, i);
        else if (w->kind == W_TOGGLE) draw_toggle(s, w, i);
        else if (w->kind == W_SLIDER) draw_slider(s, w, i);
    }

    /* registro */
    if (g_show_log) {
        fill_rrect(s, 572, 64, 364, 232, 6, 0x07090Du, 245);
        const int first = g_nlines > 11 ? g_nlines - 11 : 0;
        for (int i = first, row = 0; i < g_nlines; i++, row++)
            text(s, g_f_small, C_GREY, 588, 76 + row * 17, 332, 17, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS, g_lines[i]);
        for (int i = 0; i < g_nw; i++) if (g_w[i].id == A_LOGSAVE) draw_button(s, &g_w[i], i);
    }
    if (!g_has_art && !g_show_dlc && !g_show_ctl && !g_show_log)
        text(s, g_f_small, C_DIM, 572, 72, 364, 18, DT_RIGHT | DT_SINGLELINE, T(L"Al elegir tu ISO se mostrará su arte"));
    if (g_show_dlc) draw_dlc(s);
    if (g_show_ctl) draw_ctl(s);

    nav_draw(s);
    BitBlt(out, 0, 0, WIN_W, WIN_H, s->dc, 0, 0, SRCCOPY);
}

static void dlc_button(surf *s, int x, int y, int w, int h, const wchar_t *label, int action) {
    const int hov = g_dlc_hover >= 0 && g_dh[g_dlc_hover].action == action && !g_dlc_busy;
    flat_button(s, x, y, w, h, label, !g_dlc_busy, hov, 0);
    dlc_hit_add(x, y, w, h, action, 0);
}

static void draw_dlc(surf *s) {
    g_ndh = 0;
    fill_rrect(s, 28, 64, 904, 452, 6, C_INK, 255);
    text(s, g_f_btn, C_WHITE, 52, 76, 300, 26, DT_LEFT | DT_SINGLELINE, T(L"DLC y contenido extra"));
    text(s, g_f_small, C_GREY, 52, 100, 480, 16, DT_LEFT | DT_SINGLELINE,
         T(L"Arrastra aquí carpetas o .zip con archivos .EDAT. Nada se descarga ni se sube."));
    dlc_button(s, 584, 76, 150, 32, T(L"Añadir .zip…"), DH_ADD_ZIP);
    dlc_button(s, 744, 76, 164, 32, T(L"Añadir carpeta…"), DH_ADD_DIR);
    if (g_dlc_busy) {
        text(s, g_f_txt, C_WHITE, 52, 260, 856, 30, DT_CENTER | DT_SINGLELINE, T(L"Añadiendo el paquete… (copia los archivos a tu biblioteca)"));
        return;
    }
    int n;
    const dlc_item *it = dlc_lib_items(&n);
    const wchar_t *const TABS[4] = { T(L"Canciones"), T(L"Módulos"), T(L"Cuarto"), T(L"Otros") };
    for (int t = 0; t < 4; t++) {
        int on = 0, all = 0;
        for (int i = 0; i < n; i++)
            if (dlc_tab_of(it[i].category) == t && !dlc_hidden(it, n, i)) { all++; on += it[i].enabled; }
        wchar_t label[48];
        _snwprintf(label, 48, L"%s  %d/%d", TABS[t], on, all);
        const int x = 52 + t * 150, sel = t == g_dlc_tab;
        text(s, g_f_txt, sel ? C_WHITE : C_GREY, x, 122, 140, 28, DT_LEFT | DT_VCENTER | DT_SINGLELINE, label);
        fill_rrect(s, x, 150, 140, sel ? 2 : 1, 0, sel ? C_TEAL : C_WHITE, sel ? 255 : 30);
        dlc_hit_add(x, 122, 140, 28, DH_TAB, t);
    }
    /* filas: cabecera por paquete y sus elementos */
    const int top = 160, rows = 11, rh = 26;
    int row = 0, shown = 0;
    const wchar_t *pack = NULL;
    for (int i = 0; i < n; i++) {
        if (dlc_tab_of(it[i].category) != g_dlc_tab || dlc_hidden(it, n, i)) continue;
        if (!pack || wcscmp(pack, it[i].pack)) {
            pack = it[i].pack;
            const int r = row++ - g_dlc_scroll;
            if (r >= 0 && r < rows) {
                const int y = top + r * rh;
                text(s, g_f_small, C_PINK, 52, y + 6, 700, 18, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS, pack);
                const int hov = g_dlc_hover >= 0 && g_dh[g_dlc_hover].action == DH_REMOVE && g_dh[g_dlc_hover].arg == i;
                text(s, g_f_small, hov ? C_WHITE : C_GREY, 808, y + 6, 100, 18, DT_RIGHT | DT_SINGLELINE, T(L"Quitar paquete"));
                dlc_hit_add(808, y + 4, 100, 20, DH_REMOVE, i);
            }
        }
        const int r = row++ - g_dlc_scroll;
        shown++;
        if (r < 0 || r >= rows) continue;
        const int y = top + r * rh, on = it[i].enabled;
        const int hov = g_dlc_hover >= 0 && g_dh[g_dlc_hover].action == DH_TOGGLE && g_dh[g_dlc_hover].arg == i;
        draw_check(s, 64, y + 4, on, hov);
        text(s, g_f_txt, on ? C_WHITE : C_GREY, 96, y, 640, rh, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, it[i].name);
        wchar_t slot[24];
        _snwprintf(slot, 24, L"%c/%03d", it[i].category, it[i].number);
        text(s, g_f_small, C_GREY, 780, y, 128, rh, DT_RIGHT | DT_VCENTER | DT_SINGLELINE, slot);
        dlc_hit_add(52, y, 720, rh, DH_TOGGLE, i);
    }
    if (!shown)
        text(s, g_f_txt, C_GREY, 52, top + 40, 856, 30, DT_CENTER | DT_SINGLELINE, T(L"Nada aquí todavía."));
    if (row > rows) {   /* barra de desplazamiento */
        const int track = rows * rh, bar = track * rows / row, pos = (track - bar) * g_dlc_scroll / (row - rows);
        fill_rrect(s, 918, top + pos, 4, bar, 2, C_WHITE, 70);
    }
    text(s, g_f_small, g_dlc_msg[0] ? C_WHITE : C_GREY, 52, 454, 856, 50, DT_LEFT | DT_WORDBREAK,
         g_dlc_msg[0] ? g_dlc_msg : T(L"Después de activar o desactivar algo, en el juego: Opciones → Importar cont. adic. (en japonés, 追加データインポート). "
                                      L"Lo que el juego no encuentre al jugarlo te devuelve a la lista sin colgarse."));
}

/* ---- controles ------------------------------------------------------------------ */

#define PB(n) (1u << (n))   /* botón del mando con la numeración de SDL3 (ver settings.h) */
static const struct { unsigned mask; const wchar_t *name; } PAD_OPT[] = {
    { PB(0), L"Cruz / A" }, { PB(1), L"Círculo / B" }, { PB(2), L"Cuadrado / X" }, { PB(3), L"Triángulo / Y" },
    { PB(11), L"Cruceta arriba" }, { PB(14), L"Cruceta derecha" }, { PB(12), L"Cruceta abajo" }, { PB(13), L"Cruceta izquierda" },
    { PB(9), L"L1 / LB" }, { PB(21), L"L2 / LT" }, { PB(9) | PB(21), L"L1 o L2 / LB o LT" },
    { PB(10), L"R1 / RB" }, { PB(22), L"R2 / RT" }, { PB(10) | PB(22), L"R1 o R2 / RB o RT" },
    { PB(6), L"Options / Start" }, { PB(4), L"Share / Back" }, { PB(20), L"Panel táctil" },
    { PB(7), L"L3" }, { PB(8), L"R3" }, { 0, L"Ninguno" },
};
#define PAD_OPTS ((int)(sizeof PAD_OPT / sizeof PAD_OPT[0]))

static int pad_opt(unsigned mask) {
    for (int k = 0; k < PAD_OPTS; k++) if (PAD_OPT[k].mask == mask) return k;
    return -1;
}

static void key_name(int vk, wchar_t *out, int n) {
    if (!vk) { wcsncpy(out, T(L"Ninguno"), n - 1); out[n - 1] = 0; return; }
    UINT sc = MapVirtualKeyW((UINT)vk, MAPVK_VK_TO_VSC);
    if ((vk >= VK_PRIOR && vk <= VK_DOWN) || vk == VK_INSERT || vk == VK_DELETE) sc |= 0x100;   /* extendida: «Up» y no «Num 8» */
    if (!GetKeyNameTextW((LONG)(sc << 16), out, n)) _snwprintf(out, n, L"0x%02X", vk);
}

static void draw_ctl(surf *s) {
    g_ndh = 0;
    fill_rrect(s, 28, 64, 904, 452, 6, C_INK, 255);
    text(s, g_f_btn, C_WHITE, 52, 76, 300, 26, DT_LEFT | DT_SINGLELINE, T(L"Controles"));
    text(s, g_f_small, C_GREY, 52, 100, 680, 16, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS,
         T(L"Elige una casilla y pulsa la tecla o el botón del mando que quieras. ◀ ▶ dan más opciones (L1 o L2…). Se guarda al momento."));
    dlc_button(s, 744, 76, 164, 32, T(L"Restablecer"), DH_RESET);
    const wchar_t *const PSP[DIVAEX_BUTTONS] = { T(L"Arriba"), T(L"Derecha"), T(L"Abajo"), T(L"Izquierda"), T(L"Cruz"), T(L"Círculo"),
                                                 T(L"Cuadrado"), T(L"Triángulo"), L"L", L"R", L"START", L"SELECT" };
    const int top = 148, rh = 26, kx = 240, kw = 250, px = 520, pw = 388;
    caps(s, g_f_small, C_DIM, 52, 126, 170, 18, DT_LEFT | DT_SINGLELINE, T(L"Botón de la PSP"));
    caps(s, g_f_small, C_DIM, kx, 126, kw, 18, DT_LEFT | DT_SINGLELINE, T(L"Teclado"));
    caps(s, g_f_small, C_DIM, px, 126, pw, 18, DT_LEFT | DT_SINGLELINE, T(L"Mando"));
    for (int i = 0; i < DIVAEX_BUTTONS; i++) {
        const int y = top + i * rh;
        text(s, g_f_txt, C_WHITE, 52, y, 170, rh, DT_LEFT | DT_VCENTER | DT_SINGLELINE, PSP[i]);
        const int hk = g_dlc_hover >= 0 && g_dh[g_dlc_hover].action == DH_KEY && g_dh[g_dlc_hover].arg == i, wait = g_ctl_wait == i;
        fill_rrect(s, kx, y + 2, kw, rh - 4, 4, C_WHITE, hk ? 34 : 14);
        if (wait) stroke_rrect(s, kx, y + 2, kw, rh - 4, 4, C_PINK, 230, 1);
        wchar_t name[64];
        if (wait) wcscpy(name, T(L"Pulsa una tecla… (Esc cancela)"));
        else key_name(g_settings.keys[i], name, 64);
        text(s, g_f_txt, wait ? C_PINK : C_WHITE, kx, y, kw, rh, DT_CENTER | DT_VCENTER | DT_SINGLELINE, name);
        dlc_hit_add(kx, y + 2, kw, rh - 4, DH_KEY, i);
        const int hp = g_dlc_hover >= 0 && g_dh[g_dlc_hover].action == DH_PAD && g_dh[g_dlc_hover].arg == i, pwait = g_ctl_pad_wait == i;
        fill_rrect(s, px, y + 2, pw, rh - 4, 4, C_WHITE, hp ? 34 : 14);
        if (pwait) stroke_rrect(s, px, y + 2, pw, rh - 4, 4, C_PINK, 230, 1);
        text(s, g_f_big, hp ? C_TEAL : C_GREY, px + 6, y - 2, 24, rh, DT_CENTER | DT_VCENTER | DT_SINGLELINE, L"\x2039");
        text(s, g_f_big, hp ? C_TEAL : C_GREY, px + pw - 30, y - 2, 24, rh, DT_CENTER | DT_VCENTER | DT_SINGLELINE, L"\x203A");
        const int k = pad_opt(g_settings.pads[i]);
        text(s, g_f_txt, pwait ? C_PINK : C_WHITE, px + 28, y, pw - 56, rh, DT_CENTER | DT_VCENTER | DT_SINGLELINE,
             pwait ? T(L"Pulsa un botón del mando…") : k >= 0 ? T(PAD_OPT[k].name) : T(L"Personalizado"));
        dlc_hit_add(px, y + 2, pw, rh - 4, DH_PAD, i);
    }
    text(s, g_f_small, C_GREY, 52, top + DIVAEX_BUTTONS * rh + 10, 856, 34, DT_LEFT | DT_WORDBREAK,
         T(L"Mandos de Xbox, PlayStation, Nintendo y otros. Los botones van por su posición: Cruz / A es siempre el de abajo."));
}

/* Un botón de la PSP recibe la tecla (o el botón del mando) que tenía otro: ese otro se queda con la vieja. */
static void ctl_set_key(int i, int vk) {
    for (int k = 0; k < DIVAEX_BUTTONS; k++) if (k != i && g_settings.keys[k] == vk) g_settings.keys[k] = g_settings.keys[i];
    g_settings.keys[i] = vk;
    save_options();
}

/* Igual que con las teclas: si otro botón de la PSP ya usaba ese, se queda con el de este. */
static void ctl_set_pad(int i, unsigned m) {
    for (int j = 0; j < DIVAEX_BUTTONS; j++) if (j != i && m && g_settings.pads[j] == m) g_settings.pads[j] = g_settings.pads[i];
    g_settings.pads[i] = m;
    save_options();
}

static void ctl_click(int x, int y) {
    POINT p = { x, y };
    for (int k = 0; k < g_ndh; k++) {
        if (!PtInRect(&g_dh[k].r, p)) continue;
        const int a = g_dh[k].arg;
        switch (g_dh[k].action) {
        case DH_KEY: g_ctl_pad_wait = -1; g_ctl_wait = g_ctl_wait == a ? -1 : a; break;
        case DH_PAD: {
            g_ctl_wait = -1;
            const int edge = x < g_dh[k].r.left + 32 ? -1 : x >= g_dh[k].r.right - 32 ? 1 : 0;
            if (!edge) {   /* esperar el botón que pulse en el mando */
                g_ctl_pad_wait = g_ctl_pad_wait == a ? -1 : a;
                g_ctl_pad_until = GetTickCount64() + 6000;
                break;
            }
            g_ctl_pad_wait = -1;
            const int cur = pad_opt(g_settings.pads[a]);
            ctl_set_pad(a, PAD_OPT[cur < 0 ? 0 : (cur + (edge < 0 ? PAD_OPTS - 1 : 1)) % PAD_OPTS].mask);
            break;
        }
        case DH_RESET: settings_reset_controls(); g_ctl_wait = g_ctl_pad_wait = -1; save_options(); break;
        }
        return;
    }
    g_ctl_wait = g_ctl_pad_wait = -1;
}

static int dlc_rows_total(void) {
    int n, rows = 0;
    const dlc_item *it = dlc_lib_items(&n);
    const wchar_t *pack = NULL;
    for (int i = 0; i < n; i++) {
        if (dlc_tab_of(it[i].category) != g_dlc_tab || dlc_hidden(it, n, i)) continue;
        if (!pack || wcscmp(pack, it[i].pack)) { pack = it[i].pack; rows++; }
        rows++;
    }
    return rows;
}

static DWORD WINAPI dlc_add_thread(LPVOID arg) {
    wchar_t *src = (wchar_t *)arg;
    wchar_t *msg = (wchar_t *)calloc(320, sizeof *msg);
    if (msg && dlc_lib_add(src, msg, 320) < 0 && !msg[0]) wcscpy(msg, T(L"No se pudo añadir."));
    free(src);
    PostMessageW(g_wnd, WM_APP_DLC, 0, (LPARAM)msg);
    return 0;
}

static void dlc_add(const wchar_t *src) {
    if (InterlockedCompareExchange(&g_dlc_busy, 1, 0) != 0) return;
    g_dlc_msg[0] = 0;
    CloseHandle(CreateThread(NULL, 0, dlc_add_thread, _wcsdup(src), 0, NULL));
}

static void dlc_pick(int folder) {
    wchar_t path[MAX_PATH] = L"";
    if (!folder) {
        OPENFILENAMEW of = { sizeof of };
        of.hwndOwner = g_wnd; of.lpstrFilter = L"Paquete de DLC (*.zip)\0*.zip\0";
        of.lpstrFile = path; of.nMaxFile = MAX_PATH; of.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
        of.lpstrTitle = T(L"Elige un paquete de DLC");
        if (!GetOpenFileNameW(&of)) return;
    } else {
        IFileOpenDialog *d = NULL;
        IShellItem *item = NULL;
        PWSTR got = NULL;
        if (SUCCEEDED(CoCreateInstance(&CLSID_FileOpenDialog, NULL, CLSCTX_INPROC_SERVER, &IID_IFileOpenDialog, (void **)&d))) {
            IFileOpenDialog_SetOptions(d, FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
            IFileOpenDialog_SetTitle(d, T(L"Elige una carpeta con archivos .EDAT"));
            if (SUCCEEDED(IFileOpenDialog_Show(d, g_wnd)) && SUCCEEDED(IFileOpenDialog_GetResult(d, &item)) &&
                SUCCEEDED(IShellItem_GetDisplayName(item, SIGDN_FILESYSPATH, &got))) {
                wcsncpy(path, got, MAX_PATH - 1);
                CoTaskMemFree(got);
            }
            if (item) IShellItem_Release(item);
            IFileOpenDialog_Release(d);
        }
        if (!path[0]) return;
    }
    dlc_add(path);
}

static void dlc_click(int x, int y) {
    POINT p = { x, y };
    int n;
    const dlc_item *it = dlc_lib_items(&n);
    for (int k = 0; k < g_ndh && !g_dlc_busy; k++) {
        if (!PtInRect(&g_dh[k].r, p)) continue;
        const int a = g_dh[k].arg;
        switch (g_dh[k].action) {
        case DH_TAB: g_dlc_tab = a; g_dlc_scroll = 0; break;
        case DH_ADD_ZIP: dlc_pick(0); break;
        case DH_ADD_DIR: dlc_pick(1); break;
        case DH_TOGGLE: {
            const int was = it[a].enabled;
            if (dlc_lib_enable(a, !was, g_dlc_msg, 320) == 0)
                _snwprintf(g_dlc_msg, 320, T(L"%s %s (%c/%03d). Para que el juego lo note: Opciones → Importar cont. adic. (en japonés, 追加データインポート)."),
                           was ? T(L"Desactivado:") : T(L"Activado:"), it[a].name, it[a].category, it[a].number);
            break;
        }
        case DH_REMOVE: {
            wchar_t q[200];
            _snwprintf(q, 200, T(L"¿Quitar el paquete «%s»? Sus archivos van a la papelera."), it[a].pack);
            if (MessageBoxW(g_wnd, q, APP_TITLE, MB_YESNO | MB_ICONQUESTION) == IDYES) {
                wchar_t pack[80];
                wcscpy(pack, it[a].pack);
                dlc_lib_remove_pack(pack);
                _snwprintf(g_dlc_msg, 320, T(L"Paquete «%s» quitado."), pack);
                g_dlc_scroll = 0;
            }
            break;
        }
        }
        return;
    }
}

/* ---- acciones ------------------------------------------------------------------ */

static void load_art_from_iso(void) {
    wchar_t dir[MAX_PATH], pic[MAX_PATH], ico[MAX_PATH];
    path_join(dir, MAX_PATH, g_root, L"game\\data\\launcher"); mkdirs(dir);
    path_join(pic, MAX_PATH, dir, L"PIC1.PNG");
    path_join(ico, MAX_PATH, dir, L"ICON0.PNG");
    iso_extract_file(g_iso_path, "PSP_GAME/PIC1.PNG", pic);
    iso_extract_file(g_iso_path, "PSP_GAME/ICON0.PNG", ico);
    build_background();
}

/* Un trabajo largo en su hilo, con el registro vacío y a la vista. */
static void start_job(LPTHREAD_START_ROUTINE thread, int step, const wchar_t *status) {
    if (InterlockedCompareExchange(&g_busy, 1, 0) != 0) return;
    for (int k = 0; k < g_nlines; k++) free(g_lines[k]);
    g_nlines = 0; g_step = step; g_show_log = 1; g_show_dlc = g_show_ctl = 0;
    set_status(status);
    CloseHandle(CreateThread(NULL, 0, thread, NULL, 0, NULL));
}

static void install_lang(const wchar_t *patch) {
    if (g_busy) return;   /* el hilo en marcha puede estar usando g_patch_path */
    wcsncpy(g_patch_path, patch, MAX_PATH - 1);
    start_job(lang_thread, 0, T(L"Instalando la traducción... (unos minutos, no cierres el launcher)"));
}

static void use_iso(const wchar_t *file) {
    wcscpy(g_iso_path, file);
    remember_iso();
    load_art_from_iso();
    set_status(T(L"ISO elegida. Pulsa «Preparar juego» (unos minutos, solo la primera vez)."));
}

static void pick_iso(void) {
    OPENFILENAMEW of = { sizeof of };
    wchar_t file[MAX_PATH] = L"";
    of.hwndOwner = g_wnd; of.lpstrFilter = L"Imagen ISO de PSP (*.iso)\0*.iso\0Todos\0*.*\0";
    of.lpstrFile = file; of.nMaxFile = MAX_PATH; of.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    of.lpstrTitle = T(L"Elige tu ISO de Project DIVA extend");
    if (GetOpenFileNameW(&of)) use_iso(file);
}

static void click(int i, int mx) {
    const widget *w = &g_w[i];
    if (!enabled(w->id)) return;
    const int left_half = mx < w->r.left + 100 + (w->r.right - w->r.left - 100) / 2;
    switch (w->id) {
    case A_PLAY: play(); break;
    case A_UPDATE: {
        wchar_t q[400];
        _snwprintf(q, 400, T(L"Hay una versión nueva (%s). ¿Descargarla e instalarla?\n\nEl launcher se reinicia al terminar. Tu juego, tus partidas y tus opciones se conservan."), g_update_tag);
        if (MessageBoxW(g_wnd, q, APP_TITLE, MB_YESNO | MB_ICONQUESTION) != IDYES) break;
        if (FindWindowW(L"psprecomp_window", NULL)) { set_status(T(L"Cierra el juego antes de actualizar.")); break; }
        start_job(update_thread, 0, T(L"Actualizando el launcher... no lo cierres."));
        break;
    }
    case A_NEWS:
        ShellExecuteW(g_wnd, L"open", RELEASE_PAGE DIVAEX_VERSION, NULL, NULL, SW_SHOWNORMAL);
        g_news = 0; layout();
        break;
    case A_PICK: pick_iso(); break;
    case A_SAVES: {
        wchar_t p[MAX_PATH]; path_join(p, MAX_PATH, g_root, L"game\\data\\ms\\PSP\\SAVEDATA"); mkdirs(p);
        ShellExecuteW(g_wnd, L"open", p, NULL, NULL, SW_SHOWNORMAL);
        break;
    }
    case A_LOGSAVE: export_log(); break;
    case A_ANDROID:
        if (MessageBoxW(g_wnd, T(L"Exporta el juego para la app de Android: se crea la carpeta Android\\DivaExtendRecomp junto al launcher (en este disco no ocupa espacio extra).\n\nDespués:\n1. Cópiala entera a la memoria interna del teléfono, junto a Download (unos 2 GB).\n2. Instala la APK de Android de la página de la versión en GitHub.\n3. Al abrir la app, dale «Acceso a todos los archivos».\n\nTarda unos minutos la primera vez. ¿Exportar ahora?"), APP_TITLE, MB_YESNO | MB_ICONQUESTION) != IDYES) break;
        start_job(android_thread, 0, T(L"Exportando para Android... no cierres el launcher."));
        break;
    case A_LOG: g_show_log = !g_show_log; g_show_dlc = g_show_ctl = 0; if (g_show_log) log_fill_idle(); break;
    case A_CTL: g_show_ctl = !g_show_ctl; g_show_dlc = g_show_log = 0; g_ctl_wait = -1; break;
    case A_DLC:
        g_show_dlc = !g_show_dlc;
        g_show_log = g_show_ctl = 0;
        if (g_show_dlc && !g_dlc_busy) { dlc_lib_scan(); g_dlc_scroll = 0; }
        break;
    case A_PREPARE:
        /* ya al día: no se rehace nada salvo que se pida (para reparar una instalación rota) */
        if (prepare_up_to_date() &&
            MessageBoxW(g_wnd, T(L"Tu juego ya está preparado y al día: no hace falta hacer nada.\n\n¿Prepararlo otra vez desde cero de todos modos? (Tarda unos minutos.)"),
                        APP_TITLE, MB_YESNO | MB_ICONINFORMATION | MB_DEFBUTTON2) != IDYES) {
            set_status(T(L"Tu juego ya está preparado y al día. ¡Pulsa JUGAR!"));
            break;
        }
        start_job(prepare_thread, 1, T(L"Preparando... no cierres el launcher."));
        break;
    case A_BG: {
        const int v = g_settings.background, idx = v == 0 ? 0 : v < 0 ? 1 : v + 1, next = (idx + (left_half ? LOAD_SCREENS + 1 : 1)) % (LOAD_SCREENS + 2);
        g_settings.background = next == 0 ? 0 : next == 1 ? -1 : next - 1;
        g_bg_random = 0;   /* «al azar» vuelve a sortear */
        save_options();
        build_background();
        break;
    }
    case A_LANG: {
        /* da la vuelta (japonés → … → último → japonés); instalar otra traducción es arrastrarla a la ventana */
        const int li = (lang_index() + (left_half ? g_nlangs : 1)) % (g_nlangs + 1);
        if (li == 0) g_settings.lang[0] = 0;
        else strcpy(g_settings.lang, g_lang_id[li - 1]);
        save_options();
        break;
    }
    case A_RENDER:   /* OpenGL → Vulkan → Direct3D 11 → software, y vuelta */
        g_settings.renderer = (g_settings.renderer + (left_half ? DIVAEX_RENDERERS - 1 : 1)) % DIVAEX_RENDERERS;
        save_options();
        break;
    case A_SCALE: g_settings.scale += left_half ? -1 : 1; if (g_settings.scale < 1) g_settings.scale = 1; if (g_settings.scale > 8) g_settings.scale = 8; save_options(); break;
    case A_WINDOW: g_settings.window_mode = (g_settings.window_mode + (left_half ? 2 : 1)) % 3; save_options(); break;
    case A_TEXF: g_settings.tex_filter = (g_settings.tex_filter + (left_half ? 2 : 1)) % 3; save_options(); break;
    case A_FPS60: {   /* 30, 60, 60 y los del monitor en las canciones; este último solo si pasa de 60 Hz */
        const int n = monitor_hz() > 60 || g_settings.fps60 == 2 ? 3 : 2;
        g_settings.fps60 = (g_settings.fps60 + (left_half ? n - 1 : 1)) % n;
        save_options();
        break;
    }
    case A_SMOOTH: case A_FPS: case A_VSYNC: case A_ANISO: case A_WIDE: {
        int *v = toggle_value(w->id);
        *v = *v ? 0 : w->id == A_ANISO ? 16 : 1;
        save_options();
        break;
    }
    }
}

static void slide(int i, int mx) {
    const widget *w = &g_w[i];
    const int tx = w->r.left + 100, tw = w->r.right - w->r.left - 150;
    int v = (mx - tx) * 100 / tw;
    g_settings.volume = v < 0 ? 0 : v > 100 ? 100 : v;
}

static int hit(int x, int y) {
    POINT p = { x, y };
    for (int i = 0; i < g_nw; i++)
        if (PtInRect(&g_w[i].r, p) && (g_w[i].id != A_LOGSAVE || g_show_log) &&
            ((!g_show_dlc && !g_show_ctl) || g_w[i].id == A_DLC || g_w[i].id == A_LOG || g_w[i].id == A_CTL)) return i;
    return -1;
}

/* ---- moverse con el mando o las flechas ------------------------------------------- */

/* Lo que puede tener el foco: un widget (w) o una casilla de un panel (dh). */
typedef struct { RECT r; int w, dh; } nav_target;
#define NAV_MAX 200
static RECT g_nav_r;     /* el foco, por su rectángulo: las casillas de los paneles se rehacen en cada frame */
static int g_nav_on;     /* 0: manda el ratón y no se dibuja el foco */
static int g_nav_edit;   /* una lista o el volumen elegidos con A: izquierda/derecha cambian su valor */

static int nav_targets(nav_target *t) {
    const int panel = g_show_dlc || g_show_ctl;
    int n = 0;
    for (int i = 0; i < g_nw && n < NAV_MAX; i++) {
        const int id = g_w[i].id;
        if (!enabled(id) || (panel && id != A_DLC && id != A_LOG && id != A_CTL)) continue;
        t[n].r = g_w[i].r; t[n].w = i; t[n].dh = -1; n++;
    }
    for (int k = 0; panel && k < g_ndh && n < NAV_MAX; k++) { t[n].r = g_dh[k].r; t[n].w = -1; t[n].dh = k; n++; }
    return n;
}

/* El objetivo con el foco: el mismo rectángulo o, si ya no está (se cerró un panel), el más cercano. */
static int nav_current(const nav_target *t, int n) {
    const long cx = (g_nav_r.left + g_nav_r.right) / 2, cy = (g_nav_r.top + g_nav_r.bottom) / 2;
    int best = -1;
    long bd = 0;
    for (int k = 0; k < n; k++) {
        if (EqualRect(&t[k].r, &g_nav_r)) return k;
        const long dx = (t[k].r.left + t[k].r.right) / 2 - cx, dy = (t[k].r.top + t[k].r.bottom) / 2 - cy;
        if (best < 0 || dx * dx + dy * dy < bd) { best = k; bd = dx * dx + dy * dy; }
    }
    return best;
}

static void nav_focus(const nav_target *t) {
    if (!EqualRect(&t->r, &g_nav_r)) g_nav_edit = 0;
    g_nav_on = 1;
    g_nav_r = t->r;
    g_hover = t->w;
    g_dlc_hover = t->dh;
}

/* La primera pulsación solo muestra el foco: en JUGAR si se puede, si no en lo primero. */
static int nav_start(nav_target *t, int *n) {
    *n = nav_targets(t);
    if (!*n) return -1;
    if (g_nav_on) return nav_current(t, *n);
    int k = 0;
    for (int i = 0; i < *n; i++) if (t[i].w >= 0 && g_w[t[i].w].id == A_PLAY) { k = i; break; }
    nav_focus(&t[k]);
    return -1;
}

static int nav_editable(const nav_target *t) {
    return t->w >= 0 && (g_w[t->w].kind == W_SELECT || g_w[t->w].kind == W_SLIDER);
}

/* En edición, izquierda/derecha cambian la lista o el volumen. */
static void nav_adjust(const nav_target *t, int dx) {
    const widget *w = &g_w[t->w];
    if (w->kind == W_SELECT) { click(t->w, dx < 0 ? w->r.left + 101 : w->r.right - 1); return; }
    const int v = g_settings.volume + 5 * dx;
    g_settings.volume = v < 0 ? 0 : v > 100 ? 100 : v;
    save_options();
}

static void nav_move(int dx, int dy) {
    nav_target t[NAV_MAX];
    int n;
    const int cur = nav_start(t, &n);
    if (cur < 0) return;
    if (g_nav_edit) {
        if (dx) { nav_adjust(&t[cur], dx); return; }
        g_nav_edit = 0;   /* arriba/abajo terminan la edición y siguen moviendo */
    }
    /* Primero lo que está en la misma fila (o columna) y más cerca; si no hay, lo que cae dentro de
     * un cono de 45°; si tampoco, lo más cercano en esa dirección. */
    const RECT c = t[cur].r;
    const long cx = (c.left + c.right) / 2, cy = (c.top + c.bottom) / 2;
    int best = -1, best_tier = 3;
    long bs = 0;
    for (int k = 0; k < n; k++) {
        const RECT o = t[k].r;
        const long ox = (o.left + o.right) / 2 - cx, oy = (o.top + o.bottom) / 2 - cy;
        const long along = dx ? ox * dx : oy * dy, across = dx ? labs(oy) : labs(ox);
        if (k == cur || along <= 0) continue;
        const int overlap = dx ? o.top < c.bottom && c.top < o.bottom : o.left < c.right && c.left < o.right;
        const int tier = overlap ? 0 : across <= along ? 1 : 2;
        const long score = tier == 0 ? along * 4096 + across : along + 2 * across;
        if (tier < best_tier || (tier == best_tier && score < bs)) { best = k; best_tier = tier; bs = score; }
    }
    if (best >= 0) nav_focus(&t[best]);
}

static void nav_press(void) {
    nav_target t[NAV_MAX];
    int n;
    const int cur = nav_start(t, &n);
    if (cur < 0) return;
    const RECT r = t[cur].r;
    if (nav_editable(&t[cur])) g_nav_edit = !g_nav_edit;   /* A entra y sale de la edición */
    else if (t[cur].w >= 0) click(t[cur].w, (r.left + r.right) / 2);
    else if (g_show_ctl) ctl_click((r.left + r.right) / 2, (r.top + r.bottom) / 2);
    else dlc_click((r.left + r.right) / 2, (r.top + r.bottom) / 2);
}

static void nav_back(void) {
    if (g_nav_edit) g_nav_edit = 0;
    else if (g_ctl_wait >= 0) g_ctl_wait = -1;
    else g_show_dlc = g_show_ctl = g_show_log = 0;
}

static void nav_draw(surf *s) {
    if (!g_nav_on) return;
    nav_target t[NAV_MAX];
    const int n = nav_targets(t), cur = n ? nav_current(t, n) : -1;
    if (cur < 0) { g_nav_on = 0; return; }
    nav_focus(&t[cur]);   /* sigue a su casilla si el panel se rehízo */
    const RECT r = t[cur].r;
    /* rosa: elegido; turquesa más grueso: cambiando su valor con izquierda/derecha */
    if (g_nav_edit) stroke_rrect(s, r.left - 5, r.top - 5, r.right - r.left + 10, r.bottom - r.top + 10, 7, C_TEAL, 255, 3);
    else stroke_rrect(s, r.left - 4, r.top - 4, r.right - r.left + 8, r.bottom - r.top + 8, 6, C_PINK, 235, 2);
}

/* El mando: SDL3 (junto al juego, en build\game) para PlayStation, Nintendo y demás; si no está, XInput. */
enum { P_UP = 1, P_DOWN = 2, P_LEFT = 4, P_RIGHT = 8, P_A = 16, P_B = 32, P_START = 64 };
#define PAD_MAX 8
static struct {
    _Bool (*Init)(uint32_t);
    _Bool (*SetHint)(const char *, const char *);
    void (*PumpEvents)(void);
    void (*FlushEvents)(uint32_t, uint32_t);
    uint32_t *(*GetGamepads)(int *);
    void *(*OpenGamepad)(uint32_t);
    void (*CloseGamepad)(void *);
    _Bool (*GamepadConnected)(void *);
    _Bool (*GetGamepadButton)(void *, int);
    int16_t (*GetGamepadAxis)(void *, int);
    void (*free)(void *);
} lsdl;
static void *g_lpad[PAD_MAX];
static uint32_t g_lpad_id[PAD_MAX];
static int g_nlpad, g_lpad_wait;

static int lsdl_ready(void) {
    static int state;   /* 0 sin probar, 1 listo, -1 no hay */
    if (state) return state > 0;
    state = -1;
    wchar_t dll[MAX_PATH];
    path_join(dll, MAX_PATH, g_root, L"build\\game\\SDL3.dll");
    HMODULE m = file_exists(dll) ? LoadLibraryExW(dll, NULL, LOAD_WITH_ALTERED_SEARCH_PATH) : NULL;
    if (!m) return 0;
#define LSDL(field, name) if (!(*(FARPROC *)&lsdl.field = GetProcAddress(m, name))) return 0;
    LSDL(Init, "SDL_Init") LSDL(SetHint, "SDL_SetHint") LSDL(PumpEvents, "SDL_PumpEvents") LSDL(FlushEvents, "SDL_FlushEvents")
    LSDL(GetGamepads, "SDL_GetGamepads") LSDL(OpenGamepad, "SDL_OpenGamepad") LSDL(CloseGamepad, "SDL_CloseGamepad")
    LSDL(GamepadConnected, "SDL_GamepadConnected") LSDL(GetGamepadButton, "SDL_GetGamepadButton")
    LSDL(GetGamepadAxis, "SDL_GetGamepadAxis") LSDL(free, "SDL_free")
#undef LSDL
    lsdl.SetHint("SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS", "1");   /* SDL no tiene ventana aquí; el foco lo mira pad_poll */
    if (!lsdl.Init(0x2000 /* SDL_INIT_GAMEPAD */)) return 0;
    state = 1;
    return 1;
}

/* Con el juego delante, el mando es suyo: se sueltan para no pelear por el DualSense. */
static void pad_release(void) {
    for (int i = 0; i < g_nlpad; i++) lsdl.CloseGamepad(g_lpad[i]);
    g_nlpad = 0;
    g_lpad_wait = 0;
}

static unsigned stick_dirs(int x, int y) {
    return (y < -16384 ? P_UP : 0) | (y > 16384 ? P_DOWN : 0) | (x < -16384 ? P_LEFT : 0) | (x > 16384 ? P_RIGHT : 0);
}

/* Los botones con la numeración de SDL3 (21 y 22 los gatillos), como en settings.ini; *dirs, el stick. */
static uint32_t pad_read_raw(unsigned *dirs) {
    uint32_t b = 0;
    *dirs = 0;
    if (lsdl_ready()) {
        lsdl.PumpEvents();
        lsdl.FlushEvents(0, 0xFFFFFFFFu);
        for (int i = g_nlpad - 1; i >= 0; i--)
            if (!lsdl.GamepadConnected(g_lpad[i])) { lsdl.CloseGamepad(g_lpad[i]); g_lpad[i] = g_lpad[--g_nlpad]; g_lpad_id[i] = g_lpad_id[g_nlpad]; }
        if (g_lpad_wait-- <= 0) {   /* buscar mandos nuevos, una vez por segundo */
            g_lpad_wait = 30;
            int count = 0;
            uint32_t *ids = lsdl.GetGamepads(&count);
            for (int i = 0; ids && i < count && g_nlpad < PAD_MAX; i++) {
                int known = 0;
                for (int k = 0; k < g_nlpad; k++) known |= g_lpad_id[k] == ids[i];
                void *gp = known ? NULL : lsdl.OpenGamepad(ids[i]);
                if (gp) { g_lpad[g_nlpad] = gp; g_lpad_id[g_nlpad++] = ids[i]; }
            }
            if (ids) lsdl.free(ids);
        }
        for (int i = 0; i < g_nlpad; i++) {
            void *gp = g_lpad[i];
            for (int id = 0; id < 21; id++) if (lsdl.GetGamepadButton(gp, id)) b |= 1u << id;
            if (lsdl.GetGamepadAxis(gp, 4) > 30 * 128) b |= 1u << 21;   /* el umbral de XInput */
            if (lsdl.GetGamepadAxis(gp, 5) > 30 * 128) b |= 1u << 22;
            *dirs |= stick_dirs(lsdl.GetGamepadAxis(gp, 0), lsdl.GetGamepadAxis(gp, 1));
        }
        return b;
    }
    /* XInput: preguntar por un hueco vacío es lento, así que sin mando se prueba uno cada cuarto de segundo */
    static int slot = -1, next, wait;
    XINPUT_STATE st;
    if (slot >= 0 && XInputGetState((DWORD)slot, &st) != ERROR_SUCCESS) slot = -1;
    if (slot < 0) {
        if (wait-- > 0) return 0;
        wait = 8;
        const int trying = next;
        next = (next + 1) % 4;
        if (XInputGetState((DWORD)trying, &st) != ERROR_SUCCESS) return 0;
        slot = trying;
    }
    static const struct { WORD x; int id; } X[] = {   /* como xinput_pad del runtime */
        { XINPUT_GAMEPAD_DPAD_UP, 11 }, { XINPUT_GAMEPAD_DPAD_RIGHT, 14 }, { XINPUT_GAMEPAD_DPAD_DOWN, 12 }, { XINPUT_GAMEPAD_DPAD_LEFT, 13 },
        { XINPUT_GAMEPAD_A, 0 }, { XINPUT_GAMEPAD_B, 1 }, { XINPUT_GAMEPAD_X, 2 }, { XINPUT_GAMEPAD_Y, 3 },
        { XINPUT_GAMEPAD_LEFT_SHOULDER, 9 }, { XINPUT_GAMEPAD_RIGHT_SHOULDER, 10 }, { XINPUT_GAMEPAD_START, 6 },
        { XINPUT_GAMEPAD_BACK, 4 }, { XINPUT_GAMEPAD_LEFT_THUMB, 7 }, { XINPUT_GAMEPAD_RIGHT_THUMB, 8 },
    };
    for (size_t i = 0; i < sizeof X / sizeof X[0]; i++) if (st.Gamepad.wButtons & X[i].x) b |= 1u << X[i].id;
    if (st.Gamepad.bLeftTrigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD) b |= 1u << 21;
    if (st.Gamepad.bRightTrigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD) b |= 1u << 22;
    *dirs = stick_dirs(st.Gamepad.sThumbLX, -1 - st.Gamepad.sThumbLY);
    return b;
}

static void send_key(WORD vk) {
    INPUT in[2] = { 0 };
    in[0].type = in[1].type = INPUT_KEYBOARD;
    in[0].ki.wVk = in[1].ki.wVk = vk;
    in[1].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(2, in, sizeof in[0]);
}

/* En cada tic (30 por segundo). Una dirección mantenida se repite tras 0,4 s. */
static void pad_poll(void) {
    static unsigned prev;
    static uint32_t prev_raw;
    static int held;
    const HWND fg = GetForegroundWindow();
    const int dialog = fg && fg != g_wnd && GetWindow(fg, GW_OWNER) == g_wnd;   /* un «¿Seguro?» o elegir archivo */
    if (fg != g_wnd && !dialog) { if (g_nlpad) pad_release(); prev = 0; prev_raw = 0; return; }
    unsigned stick;
    const uint32_t raw = pad_read_raw(&stick), pressed = raw & ~prev_raw;
    prev_raw = raw;
    if (g_ctl_pad_wait >= 0) {   /* «Controles» espera un botón: el primero que se pulse (el A que abrió la espera ya estaba) */
        if (pressed) { ctl_set_pad(g_ctl_pad_wait, pressed & (0u - pressed)); g_ctl_pad_wait = -1; }
        else if (GetTickCount64() > g_ctl_pad_until) g_ctl_pad_wait = -1;
        prev = P_UP | P_DOWN | P_LEFT | P_RIGHT | P_A | P_B | P_START;   /* nada de lo que siga pulsado navega */
        g_redraw = REDRAW;
        return;
    }
    const unsigned now = stick | (raw >> 11 & 1 ? P_UP : 0) | (raw >> 12 & 1 ? P_DOWN : 0) | (raw >> 13 & 1 ? P_LEFT : 0)
                       | (raw >> 14 & 1 ? P_RIGHT : 0) | (raw & 1 ? P_A : 0) | (raw >> 1 & 1 ? P_B : 0) | (raw >> 6 & 1 ? P_START : 0);
    const unsigned dirs = now & (P_UP | P_DOWN | P_LEFT | P_RIGHT);
    unsigned fire = now & ~prev;
    if (dirs && dirs == (prev & (P_UP | P_DOWN | P_LEFT | P_RIGHT))) { if (++held >= 12 && held % 4 == 0) fire |= dirs; }
    else held = 0;
    prev = now;
    if (!fire) return;
    g_redraw = REDRAW;
    if (dialog) {   /* los diálogos de Windows se manejan con teclas: se las mandamos */
        if (fire & P_UP) send_key(VK_UP);
        if (fire & P_DOWN) send_key(VK_DOWN);
        if (fire & P_LEFT) send_key(VK_LEFT);
        if (fire & P_RIGHT) send_key(VK_RIGHT);
        if (fire & P_A) send_key(VK_SPACE);
        if (fire & P_B) send_key(VK_ESCAPE);
        return;
    }
    if (fire & P_UP) nav_move(0, -1);
    if (fire & P_DOWN) nav_move(0, 1);
    if (fire & P_LEFT) nav_move(-1, 0);
    if (fire & P_RIGHT) nav_move(1, 0);
    if (fire & P_A) nav_press();
    if (fire & P_B) nav_back();
    if ((fire & P_START) && enabled(A_PLAY)) play();
}

static LRESULT CALLBACK wndproc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m != WM_TIMER && m != WM_PAINT && m != WM_ERASEBKGND) g_redraw = REDRAW;   /* ratón, teclas, avisos de los hilos... */
    switch (m) {
    case WM_TIMER:
        g_time += 1.0f / 30.0f;
        if (g_news && g_time > NEWS_SECONDS && !(g_hover >= 0 && g_hover < g_nw && g_w[g_hover].id == A_NEWS)) {
            g_news = 0; layout();   /* se va solo, salvo con el ratón encima */
            if (g_hover >= g_nw) g_hover = -1;
            g_redraw = REDRAW;
        }
        pad_poll();
        if (g_busy || g_redraw > 0) { g_redraw--; InvalidateRect(h, NULL, FALSE); }
        return 0;
    case WM_PAINT: { PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); paint(dc); EndPaint(h, &ps); return 0; }
    case WM_ERASEBKGND: return 1;
    case WM_MOUSEMOVE: {
        const int x = GET_X_LPARAM(l), y = GET_Y_LPARAM(l);
        static int last_x = -1, last_y = -1;   /* el ratón que se mueve de verdad quita el foco del mando */
        if (x != last_x || y != last_y) { last_x = x; last_y = y; g_nav_on = 0; }
        if (g_drag >= 0) { slide(g_drag, x); return 0; }
        g_hover = hit(x, y);
        g_dlc_hover = -1;
        if (g_show_dlc || g_show_ctl) {
            POINT p = { x, y };
            for (int k = 0; k < g_ndh; k++) if (PtInRect(&g_dh[k].r, p)) { g_dlc_hover = k; break; }
        }
        TRACKMOUSEEVENT t = { sizeof t, TME_LEAVE, h, 0 }; TrackMouseEvent(&t);
        return 0;
    }
    case WM_MOUSELEAVE: g_hover = -1; return 0;
    case WM_SETCURSOR:
        if (LOWORD(l) == HTCLIENT && ((g_hover >= 0 && enabled(g_w[g_hover].id)) || g_dlc_hover >= 0)) { SetCursor(LoadCursor(NULL, IDC_HAND)); return TRUE; }
        break;
    case WM_LBUTTONDOWN: {
        const int x = GET_X_LPARAM(l), y = GET_Y_LPARAM(l);
        g_press = hit(x, y);
        if (g_press >= 0 && g_w[g_press].kind == W_SLIDER) { g_drag = g_press; SetCapture(h); slide(g_drag, x); }
        return 0;
    }
    case WM_LBUTTONUP: {
        const int x = GET_X_LPARAM(l), y = GET_Y_LPARAM(l);
        if (g_drag >= 0) { ReleaseCapture(); g_drag = -1; save_options(); g_press = -1; return 0; }
        const int i = hit(x, y);
        if (i >= 0 && i == g_press) click(i, x);
        else if (i < 0 && g_show_dlc) dlc_click(x, y);
        else if (i < 0 && g_show_ctl) ctl_click(x, y);
        g_press = -1;
        return 0;
    }
    case WM_KEYDOWN:
        if (g_ctl_pad_wait >= 0) { if (w == VK_ESCAPE) g_ctl_pad_wait = -1; return 0; }
        if (g_show_ctl && g_ctl_wait >= 0) {
            if (w != VK_ESCAPE) ctl_set_key(g_ctl_wait, (int)w);
            g_ctl_wait = -1;
            return 0;
        }
        switch (w) {   /* las flechas, Intro y Esc mueven el mismo foco que el mando */
        case VK_UP: nav_move(0, -1); return 0;
        case VK_DOWN: nav_move(0, 1); return 0;
        case VK_LEFT: nav_move(-1, 0); return 0;
        case VK_RIGHT: nav_move(1, 0); return 0;
        case VK_RETURN: case VK_SPACE: nav_press(); return 0;
        case VK_ESCAPE: nav_back(); return 0;
        }
        break;
    case WM_MOUSEWHEEL:
        if (g_show_dlc) {
            g_dlc_scroll -= GET_WHEEL_DELTA_WPARAM(w) / WHEEL_DELTA * 3;
            const int max = dlc_rows_total() - 11;
            if (g_dlc_scroll > max) g_dlc_scroll = max;
            if (g_dlc_scroll < 0) g_dlc_scroll = 0;
        }
        return 0;
    case WM_DROPFILES: {
        HDROP d = (HDROP)w;
        wchar_t path[MAX_PATH];
        if (DragQueryFileW(d, 0, path, MAX_PATH)) {
            const size_t pl = wcslen(path);
            const int iso = pl > 4 && !_wcsicmp(path + pl - 4, L".iso");
            if (iso && !game_ready()) { if (!g_busy) use_iso(path); }   /* aún sin preparar, es la del juego, traducida o no */
            else if (iso || (pl > 7 && !_wcsicmp(path + pl - 7, L".xdelta"))) install_lang(path);
            else { g_show_dlc = 1; g_show_log = g_show_ctl = 0; dlc_add(path); }
        }
        DragFinish(d);
        return 0;
    }
    case WM_APP_UPDATE:
        layout();   /* aparece el botón «Actualizar a …» */
        if (!g_busy) set_status(T(L"Hay una versión nueva: pulsa «Actualizar»."));
        return 0;
    case WM_APP_DLC: {
        wchar_t *msg = (wchar_t *)l;
        if (msg) { wcsncpy(g_dlc_msg, msg, 319); free(msg); }
        g_dlc_busy = 0;
        g_dlc_tab = 0;
        g_dlc_scroll = 0;
        return 0;
    }
    case WM_APP_LOG: {
        wchar_t *s = (wchar_t *)l;
        if (s[0] == L'[' && s[2] == L'/') g_step = s[1] - L'0';
        log_push(s);
        if (g_busy) set_status(s[0] == L' ' ? s + 2 : s);
        return 0;
    }
    case WM_APP_DONE:
        if (w == 6) {   /* actualización instalada: abrir el launcher nuevo y cerrar este */
            wchar_t exe[MAX_PATH];
            path_join(exe, MAX_PATH, g_root, L"DivaExtendRecomp.exe");
            STARTUPINFOW si = { sizeof si };
            PROCESS_INFORMATION pi;
            if (CreateProcessW(exe, NULL, NULL, NULL, FALSE, 0, NULL, g_root, &si, &pi)) {
                CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
                g_busy = 0;
                DestroyWindow(h);
                return 0;
            }
            w = 7;
        }
        if (w == 8) { g_busy = 0; if (l) { scan_langs(); set_status(T(L"Idiomas actualizados. ¡Pulsa JUGAR!")); } return 0; }
        if (w == 9 || w == 10) {   /* «Android»: 9 bien (se abre la carpeta), 10 falló */
            g_busy = 0;
            set_status(w == 9 ? T(L"Listo: copia la carpeta DivaExtendRecomp al teléfono, junto a Download.") : T(L"No se pudo exportar para Android: mira el registro."));
            wchar_t p[MAX_PATH];
            path_join(p, MAX_PATH, g_root, L"Android");
            if (w == 9) ShellExecuteW(h, L"open", p, NULL, NULL, SW_SHOWNORMAL);
            return 0;
        }
        if (w == 7) { g_busy = 0; set_status(T(L"No se pudo actualizar: mira el registro.")); return 0; }
        if (w == 4 || w == 5) {   /* reenlace al pulsar JUGAR: 4 bien (y se lanza), 5 falló */
            g_busy = 0;
            if (w == 4) play();
            else { g_show_log = 1; set_status(T(L"No se pudo actualizar el juego: mira el registro o pulsa «Preparar juego».")); }
            return 0;
        }
        if (w >= 2) {   /* instalación de una traducción: 2 bien, 3 falló */
            g_busy = 0;
            scan_langs();
            save_options();
            set_status(w == 2 ? T(L"Traducción instalada y elegida en «Idioma». ¡Pulsa JUGAR!") : T(L"No se pudo instalar la traducción: mira el registro."));
            return 0;
        }
        g_busy = 0; g_step = w ? 6 : 0;
        scan_langs();   /* los idiomas incluidos recién armados */
        save_options();
        set_status(w ? T(L"¡Listo! Tu juego está preparado. Pulsa JUGAR.") : T(L"La preparación falló: mira el registro."));
        return 0;
    case WM_CLOSE:
        if (g_busy && MessageBoxW(h, T(L"Se está preparando el juego. ¿Salir de todos modos?"), APP_TITLE, MB_YESNO | MB_ICONWARNING) != IDYES) return 0;
        break;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR args, int show) {
    (void)prev;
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
        if (!sha1_file(argv[2], hex) || !extend_known_sha1(hex)) return 2;
        wcscpy(g_root, argv[3]);
        return extract_iso(argv[2], argv[3]) ? 0 : 1;
    }
    if (!find_root()) {
        MessageBoxW(NULL, L"No encuentro la carpeta del proyecto (CMakeLists.txt y scripts\\build.ps1).", APP_TITLE, MB_ICONERROR);
        return 1;
    }
    dlc_lib_text = T;
    dlc_lib_init(g_root);
    /* Modo de prueba de la biblioteca de DLC, sobre la carpeta de proyecto que se indique:
     *   launcher --dlc-list <raíz> | --dlc-add <raíz> <carpeta o zip> | --dlc-set <raíz> <n> <0|1>
     * Escribe en stdout (UTF-8). */
    if (args && !wcsncmp(args, L"--dlc-", 6)) {
        int argc; LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
        if (argc < 3) return 1;
        dlc_lib_init(argv[2]);
        wchar_t msg[320] = L"";
        int rc = 0;
        if (!wcscmp(argv[1], L"--dlc-add") && argc == 4) rc = dlc_lib_add(argv[3], msg, 320) < 0;
        else if (!wcscmp(argv[1], L"--dlc-set") && argc == 5) { dlc_lib_scan(); rc = dlc_lib_enable(_wtoi(argv[3]), _wtoi(argv[4]), msg, 320) != 0; }
        else dlc_lib_scan();
        int n;
        const dlc_item *it = dlc_lib_items(&n);
        HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
        for (int i = -1; i < n; i++) {
            wchar_t line[400];
            if (i < 0) _snwprintf(line, 400, L"%s\n", msg);
            else _snwprintf(line, 400, L"%d %c/%03d %s %s | %s\n", i, it[i].category, it[i].number, it[i].enabled ? L"ON " : L"off", it[i].name, it[i].pack);
            char u8[1200];
            const int len = WideCharToMultiByte(CP_UTF8, 0, line, -1, u8, sizeof u8, NULL, NULL);
            DWORD put;
            if (len > 1) WriteFile(out, u8, (DWORD)len - 1, &put, NULL);
        }
        return rc;
    }
    /* Modo de prueba: launcher --prepare <iso> hace «Preparar juego» sin ventana (registro en stdout). */
    if (args && !wcsncmp(args, L"--prepare ", 10)) {
        int argc; LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
        if (argc != 3) return 1;
        wcsncpy(g_iso_path, argv[2], MAX_PATH - 1);
        prepare_thread(NULL);
        return game_ready() ? 0 : 1;
    }
    /* Modo de prueba: launcher --lang-install <parche.xdelta> instala una traducción sin ventana
     * (usa la ISO recordada en game\data\launcher\iso.txt). */
    if (args && !wcsncmp(args, L"--lang-install ", 15)) {
        int argc; LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
        if (argc != 3) return 1;
        load_options();
        recall_iso();
        wcsncpy(g_patch_path, argv[2], MAX_PATH - 1);
        lang_thread(NULL);
        return g_lang_ok ? 0 : 1;
    }
    /* Modo de prueba: launcher --update-check | --update-install (sin reiniciar). DIVAEX_UPDATE_API cambia la dirección.
     * Código: 0 instalada (o hay versión nueva con --update-check), 2 no hay nada nuevo, 1 falló. */
    if (args && !wcsncmp(args, L"--update-", 9)) {
        if (!update_check()) return 2;
        logf_(L"%s %s %hs", g_update_tag, g_update_url, g_update_sha);
        return !wcsncmp(args, L"--update-check", 14) ? 0 : update_install() ? 0 : 1;
    }
    /* Modo de prueba: launcher --prepared dice si «Preparar juego» tendría algo que hacer (0 al día, 1 no). */
    if (args && !wcsncmp(args, L"--prepared", 10)) { recall_iso(); return prepare_up_to_date() ? 0 : 1; }
    /* Modo de prueba: launcher --relink vuelve a enlazar si el runtime cambió (lo que hace JUGAR). Código 2 = no hacía falta. */
    /* launcher --export-android <carpeta>: el juego preparado, listo para la app de Android */
    if (args && !wcsncmp(args, L"--export-android ", 17)) {
        int argc; LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
        if (argc != 3) return 1;
        load_options();
        return export_android(argv[2]) ? 0 : 1;
    }
    if (args && !wcsncmp(args, L"--relink", 8)) return !sdk_changed() ? 2 : update_game() ? 0 : 1;
    /* Modo de prueba: launcher --lang-update rehace los idiomas incluidos desactualizados (lo que hace JUGAR). */
    if (args && !wcscmp(args, L"--export-log")) { log_fill_idle(); export_log(); return 0; }   /* prueba del botón */
    if (args && !wcscmp(args, L"--lang-update")) { load_options(); logf_(L"%d idiomas rehechos.", build_builtin_langs(1)); return 0; }
    /* Modo de prueba: launcher --lang-build <código> arma game\lang\<código>\ desde lang\<código>.txt. */
    if (args && !wcsncmp(args, L"--lang-build ", 13)) {
        int argc; LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
        if (argc != 3) return 1;
        return build_lang(argv[2]) ? 0 : 1;
    }
    /* Modo de prueba: launcher --shot <archivo.png> dibuja un frame y lo guarda (sin ventana). */
    const int shot = args && !wcsncmp(args, L"--shot ", 7);

    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER, &IID_IWICImagingFactory, (void **)&g_wic);
    srand(GetTickCount());
    /* Bahnschrift (Windows 10 y después) para títulos y botones; Segoe UI para leer. */
    g_f_title = font(L"Bahnschrift SemiBold", 46, FW_SEMIBOLD);
    g_f_sub = font(L"Bahnschrift Light", 46, FW_LIGHT);
    g_f_btn = font(L"Bahnschrift SemiBold", 15, FW_SEMIBOLD);
    g_f_big = font(L"Bahnschrift Bold", 22, FW_BOLD);
    g_f_txt = font(L"Segoe UI", 14, FW_NORMAL);
    g_f_small = font(L"Bahnschrift SemiBold", 12, FW_SEMIBOLD);
    g_f_check = font(L"Segoe UI Symbol", 14, FW_BOLD);
    surf_make(&g_back, WIN_W, WIN_H); surf_make(&g_bg, WIN_W, WIN_H);
    load_options();
    recall_iso();
    scan_langs();
    if (!shot) news_check();
    layout();
    build_background();
    set_status(game_ready() ? T(L"Tu juego está preparado. ¡Pulsa JUGAR!") : T(L"Elige tu ISO para empezar."));

    if (shot) {
        int argc; LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
        g_time = 0.6f;
        if (argc == 4 && !wcscmp(argv[3], L"registro")) { g_show_log = 1; log_fill_idle(); }
        if (argc == 4 && !wcscmp(argv[3], L"dlc")) { g_show_dlc = 1; dlc_lib_scan(); }
        if (argc == 4 && !wcscmp(argv[3], L"controles")) { g_show_ctl = 1; g_ctl_wait = 4; }
        if (argc == 4 && !wcsncmp(argv[3], L"fondo", 5)) { g_settings.background = _wtoi(argv[3] + 5); build_background(); }
        if (argc == 4 && !wcscmp(argv[3], L"actualizar")) { wcscpy(g_update_tag, L"v9.9"); layout(); }
        if (argc == 4 && !wcscmp(argv[3], L"novedades")) { g_news = 1; layout(); }
        if (argc == 4 && !wcscmp(argv[3], L"novedades-actualizar")) { g_news = 1; wcscpy(g_update_tag, L"v9.9"); layout(); }
        if (argc == 4 && !wcscmp(argv[3], L"foco")) {   /* JUGAR → derecha (Idioma) → abajo ×5 (Suavizado) → abajo (Volumen) → A (edición) */
            nav_move(0, 1); nav_move(1, 0); for (int k = 0; k < 5; k++) nav_move(0, 1);
            nav_move(0, 1); nav_press();
        }
        if (argc == 4 && !wcscmp(argv[3], L"foco-arriba")) {   /* desde Registro, izquierda */
            nav_move(0, 1); nav_move(1, 0); nav_move(0, -1); nav_move(1, 0); nav_move(1, 0); nav_move(-1, 0); nav_move(-1, 0); nav_move(-1, 0);
        }
        if (argc == 4 && !wcscmp(argv[3], L"foco-controles")) {   /* panel de controles: abajo dos veces */
            g_show_ctl = 1;
            HDC scr0 = GetDC(NULL); paint(scr0); ReleaseDC(NULL, scr0);   /* arma las casillas */
            nav_move(0, 1); nav_move(0, 1); nav_move(0, 1); nav_press();
        }
        HDC scr = GetDC(NULL); paint(scr); ReleaseDC(NULL, scr);   /* dibuja en g_back */
        /* guardar g_back como PNG con WIC */
        IWICStream *st = NULL; IWICBitmapEncoder *enc = NULL; IWICBitmapFrameEncode *fe = NULL;
        if (argc >= 3 && g_wic && SUCCEEDED(IWICImagingFactory_CreateStream(g_wic, &st)) &&
            SUCCEEDED(IWICStream_InitializeFromFilename(st, argv[2], GENERIC_WRITE)) &&
            SUCCEEDED(IWICImagingFactory_CreateEncoder(g_wic, &GUID_ContainerFormatPng, NULL, &enc)) &&
            SUCCEEDED(IWICBitmapEncoder_Initialize(enc, (IStream *)st, WICBitmapEncoderNoCache)) &&
            SUCCEEDED(IWICBitmapEncoder_CreateNewFrame(enc, &fe, NULL)) && SUCCEEDED(IWICBitmapFrameEncode_Initialize(fe, NULL))) {
            WICPixelFormatGUID pf = GUID_WICPixelFormat32bppBGRA;
            for (int k = 0; k < WIN_W * WIN_H; k++) g_back.px[k] |= 0xFF000000u;
            IWICBitmapFrameEncode_SetSize(fe, WIN_W, WIN_H);
            IWICBitmapFrameEncode_SetPixelFormat(fe, &pf);
            IWICBitmapFrameEncode_WritePixels(fe, WIN_H, WIN_W * 4, WIN_W * WIN_H * 4, (BYTE *)g_back.px);
            IWICBitmapFrameEncode_Commit(fe); IWICBitmapEncoder_Commit(enc);
        }
        if (fe) IWICBitmapFrameEncode_Release(fe);
        if (enc) IWICBitmapEncoder_Release(enc);
        if (st) IWICStream_Release(st);
        return 0;
    }

    WNDCLASSW wc = { 0 };
    wc.lpfnWndProc = wndproc; wc.hInstance = inst; wc.lpszClassName = L"DivaExtendLauncher";
    wc.hCursor = LoadCursor(NULL, IDC_ARROW); wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));   /* src/recursos/icono.rc */
    RegisterClassW(&wc);
    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT r = { 0, 0, WIN_W, WIN_H };
    AdjustWindowRect(&r, style, FALSE);
    g_wnd = CreateWindowExW(0, wc.lpszClassName, APP_TITLE, style, CW_USEDEFAULT, CW_USEDEFAULT,
                            r.right - r.left, r.bottom - r.top, NULL, NULL, inst, NULL);
    DragAcceptFiles(g_wnd, TRUE);
    if (package_mode()) {
        delete_old(g_root);
        CloseHandle(CreateThread(NULL, 0, update_check_thread, NULL, 0, NULL));
    }
    if (game_ready()) { g_busy = 1; CloseHandle(CreateThread(NULL, 0, langs_thread, NULL, 0, NULL)); }
    ShowWindow(g_wnd, show);
    SetTimer(g_wnd, 1, 33, NULL);
    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    return 0;
}
