/* DivaExtendRecomp: host mínimo para el primer arranque.
 *
 * Carga el EBOOT descifrado, registra el código recompilado, abre la ventana y
 * arranca el módulo. Un watchdog cierra el proceso tras N segundos y escribe el
 * estado en stderr, para depurar el arranque por iteraciones.
 *
 * Adaptado de src/host/main.c de ProjectDivaRecomp (MIT, Rhalekey), sin sus
 * extras (traducción, mods, opciones...), que se añadirán después.
 *
 *   diva_extend <eboot.elf> <carpeta del disco> <carpeta de datos> [segundos]
 */
#ifdef __ANDROID__
#define _GNU_SOURCE   /* cpu_set_t y sched_setaffinity */
#endif
#include <psprecomp/cpu.h>
#include <psprecomp/dispatch.h>
#include <psprecomp/hle.h>
#include <psprecomp/mem.h>
#include <psprecomp/module.h>
#include <psprecomp/window.h>

#ifdef _WIN32
#include <direct.h>
#include <process.h>
#else
#include <pthread.h>
#include <sys/stat.h>
#include <unistd.h>
#define _mkdir(dir) mkdir(dir, 0755)
#define _strdup strdup
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <psprecomp/port.h>
#ifdef _WIN32
#include <shellapi.h>
#else
#include <SDL3/SDL.h>
#endif
#ifdef __ANDROID__
#include <dlfcn.h>
#include <sched.h>
#include <pthread.h>
#include <android/choreographer.h>
#include <android/looper.h>
#include <SDL3/SDL_main.h>   /* main pasa a ser SDL_main, al que llama SDLActivity */
#endif

#include "audio_out.h"
#include "overlay.h"
#include "settings.h"
#include "sampler.h"

/* En portátiles con dos GPU, Windows da la integrada a todo programa que no pida
 * otra cosa. Estos dos símbolos exportados piden la dedicada a los drivers de
 * NVIDIA (Optimus) y AMD (PowerXpress). Medido en una canción con Iris Xe frente
 * a una RTX 3050: casi todo el tiempo de la GE se iba en el driver de Intel. */
#if defined(_WIN32) && !defined(DIVAEX_INTEGRATED_GPU)   /* la variante de pruebas diva_extend_igpu no la pide; en Linux lo decide PRIME */
__declspec(dllexport) unsigned long NvOptimusEnablement = 1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
#endif

#include <psprecomp/render.h>

/* Captura del lado GL (lo que muestra la ventana), complementaria a la del
 * framebuffer emulado: un renderizador GL puede dibujar escenas que nunca vuelven
 * a la VRAM del juego. */
static char g_gl_shot[1100];
static void on_gl_shot(const uint8_t *bgra, int w, int h) {
    FILE *f = fopen(g_gl_shot, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (int i = 0; i < w * h; i++) {
        const uint8_t rgb[3] = { bgra[i * 4 + 2], bgra[i * 4 + 1], bgra[i * 4 + 0] };
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

void psp_recomp_register(void); /* generado: build/generated/divaex_register.c */

#ifdef __ANDROID__
/* Los teléfonos mezclan núcleos rápidos y lentos. El juego (su hilo principal y el del GE se turnan:
 * es un solo hilo de trabajo) va al doble en uno rápido: se queda en los de frecuencia más alta. Los
 * hilos que se crean después lo heredan. */
static void android_fast_cores(void) {
    long best = 0, freq[CPU_SETSIZE];
    int n = 0;
    for (; n < CPU_SETSIZE; n++) {
        char path[96];
        snprintf(path, sizeof path, "/sys/devices/system/cpu/cpu%d/cpufreq/cpuinfo_max_freq", n);
        FILE *f = fopen(path, "r");
        if (!f) break;
        if (fscanf(f, "%ld", &freq[n]) != 1) freq[n] = 0;
        fclose(f);
        if (freq[n] > best) best = freq[n];
    }
    cpu_set_t set;
    CPU_ZERO(&set);
    int fast = 0;
    for (int i = 0; i < n; i++) if (freq[i] == best) { CPU_SET(i, &set); fast++; }
    if (fast && fast < n && sched_setaffinity(0, sizeof set, &set) == 0)
        fprintf(stderr, "[host] %d de %d núcleos (los rápidos, %ld MHz)\n", fast, n, best / 1000);
}

/* Los refrescos de la pantalla, del Choreographer de Android, para el reloj del juego
 * (psp_display_vsync): con uno propio de 59,94 Hz contra la pantalla de 60, cada 10 s se veían de 2 a 5
 * imágenes dos veces. El periodo sale de los refrescos seguidos. */
static void vsync_frame(int64_t frame_ns, void *data) {
    static int64_t last;
    static double period_ns;
    const int64_t d = last ? frame_ns - last : 0;
    last = frame_ns;
    if (d > 4000000 && d < 50000000 && (period_ns == 0 || d < period_ns * 1.5))
        period_ns = period_ns == 0 ? (double)d : period_ns + ((double)d - period_ns) / 16;
    if (period_ns > 0) {
        struct timespec mono, rt;
        clock_gettime(CLOCK_MONOTONIC, &mono);
        timespec_get(&rt, TIME_UTC);
        const int64_t to_rt = ((int64_t)rt.tv_sec - mono.tv_sec) * 1000000000 + (rt.tv_nsec - mono.tv_nsec);
        psp_display_vsync((uint64_t)((frame_ns + to_rt) / 1000), (uint32_t)(period_ns / 1000 + 0.5));
    }
    AChoreographer_postFrameCallback64(AChoreographer_getInstance(), vsync_frame, data);
}

static void *vsync_thread(void *arg) {
    (void)arg;
    ALooper_prepare(0);
    AChoreographer_postFrameCallback64(AChoreographer_getInstance(), vsync_frame, NULL);
    for (;;) ALooper_pollOnce(-1, NULL, NULL, NULL);
    return NULL;
}

static void android_vsync_start(void) {
    pthread_t t;
    if (pthread_create(&t, NULL, vsync_thread, NULL) == 0) pthread_detach(t);
}

/* Android: la carpeta de la app en el almacenamiento compartido (lo que exporta el launcher del PC). */
static char g_android_root[1024];

/* El C del juego no va en la APK: es <carpeta>/lib/libdivagame.so. Android solo carga código de la
 * carpeta privada de la app, y desde Android 14 solo si es de solo lectura: se copia ahí. */
static int android_load_game(void) {
    char src[1100], dst[1100];
    snprintf(src, sizeof src, "%s/lib/libdivagame.so", g_android_root);
    snprintf(dst, sizeof dst, "%s/libdivagame.so", SDL_GetAndroidInternalStoragePath());
    FILE *in = fopen(src, "rb");
    if (!in) { fprintf(stderr, "[host] falta %s\n", src); return -1; }
    unlink(dst);
    FILE *out = fopen(dst, "wb");
    if (!out) { fclose(in); fprintf(stderr, "[host] no se pudo escribir %s\n", dst); return -1; }
    static char buf[1 << 20];
    size_t n;
    int ok = 1;
    while ((n = fread(buf, 1, sizeof buf, in)) > 0) ok &= fwrite(buf, 1, n, out) == n;
    fclose(in);
    ok &= fclose(out) == 0;
    chmod(dst, 0500);
    if (!ok) { fprintf(stderr, "[host] no se pudo copiar libdivagame.so\n"); return -1; }
    void *h = dlopen(dst, RTLD_NOW);
    void (*reg)(void) = h ? (void (*)(void))dlsym(h, "psp_recomp_register") : NULL;
    if (!reg) { fprintf(stderr, "[host] libdivagame.so no carga: %s\n", dlerror()); return -1; }
    reg();
    return 0;
}
#endif

/* Lo que el sonido tarda en llegar a la tarjeta (el mismo valor que ProjectDivaRecomp). */
#define AUDIO_LEAD_US 46000u

/* DIVAEX_MUTE=1: el audio sigue su ritmo real, pero a volumen cero (pruebas sin manos). */
static int g_mute;
/* Estadísticas de audio (para el log cada 5 s): bloques, pico de muestra y volumen pedido. */
static volatile LONG g_aud_blocks, g_aud_peak, g_aud_vmax;
static void audio_sink(int slot, const int16_t *samples, uint32_t frames, int stereo, uint32_t vl, uint32_t vr) {
    InterlockedIncrement(&g_aud_blocks);
    {
        const uint32_t n = frames * (stereo ? 2u : 1u);
        int peak = 0;
        for (uint32_t i = 0; i < n; i += 7) { const int a = samples[i] < 0 ? -samples[i] : samples[i]; if (a > peak) peak = a; }
        if (peak > g_aud_peak) g_aud_peak = peak;
        const LONG v = (LONG)(vl > vr ? vl : vr);
        if (v > g_aud_vmax) g_aud_vmax = v;
    }
    if (g_mute) vl = vr = 0;
    else if (g_settings.volume < 100) { vl = vl * (uint32_t)g_settings.volume / 100u; vr = vr * (uint32_t)g_settings.volume / 100u; }
    audio_out_submit(slot, samples, frames, stereo, vl, vr);
}

/* La PSP dibuja sus propias pantallas al guardar; aquí no se dibujan, así que un mensaje lo dice.
 * shortcut: en español fijo; pasará a los textos traducibles cuando existan. */
static void on_savedata_event(int event) {
    const char *msg = event == PSP_SAVEDATA_SAVED ? "Partida guardada"
                    : event == PSP_SAVEDATA_DELETED ? "Partida borrada"
                    : event == PSP_SAVEDATA_FAILED ? "No se pudo guardar la partida"
                    : event == PSP_SAVEDATA_UNREADABLE ? "No se pudo leer la partida" : NULL;
    if (msg) psp_render_gl_show_message(msg);
}

#define MODULE_SPAN         0x01800000u
#define USER_MEMORY_END     0x0A000000u
#define START_STACK_SIZE    0x00040000u
#define ORIGINAL_REFRESH_HZ 59.94

static unsigned  g_seconds;
static ULONGLONG g_started_ms;
static char      g_data_dir[1024];

static void on_dispatch_miss(uint32_t addr) {
    fprintf(stderr, "[host] salto a dirección desconocida 0x%08X (pc 0x%08X, ra 0x%08X)\n",
            addr, psp_cpu.pc, psp_cpu.r[PSP_REG_RA]);
    _Exit(3);
}

#ifdef _WIN32
static LONG WINAPI on_crash(EXCEPTION_POINTERS *e) {
    fprintf(stderr, "[host] excepción 0x%08lX en %p (pc guest 0x%08X, ra 0x%08X)\n",
            e->ExceptionRecord->ExceptionCode, e->ExceptionRecord->ExceptionAddress,
            psp_cpu.pc, psp_cpu.r[PSP_REG_RA]);
    _Exit(4);
}
#endif

/* Modo de prueba sin manos. DIVAEX_AUTO es una lista de pasos separados por
 * comas ("up,circle,circle"); desde el segundo 20 pulsa un botón cada 3 s durante
 * AUTO_HOLD_MS, y repite el último cuando se acaba la lista. "1" equivale a "circle".
 * Un paso "until:DIR=VAL" o "until:DIR!=VAL" (hexadecimal, palabra de 32 bits;
 * con "/botón" al final, pulsa ese botón cada 3 s mientras espera)
 * detiene la secuencia hasta que la memoria del juego cumpla la condición: así la
 * prueba espera a que aparezca una pantalla en vez de fiarse del reloj, que se
 * desvía entre corridas. Mientras está activo, el teclado y el mando no cuentan. */
#define AUTO_MAX 4096   /* pasos de 3 s: hasta ~3,4 h de prueba */
/* Cuánto se mantiene cada botón. Con 200 ms (6 frames) los menús a veces ya
 * repetían la pulsación y un ↓ avanzaba dos posiciones. */
#define AUTO_HOLD_MS 100
typedef struct { uint32_t button, addr, val; int until; /* 0 botón, 1 igual, 2 distinto */ } auto_step;
static auto_step g_auto_seq[AUTO_MAX];
static int g_auto_n;

static uint32_t button_bit(const char *name) {
    static const struct { const char *n; uint32_t b; } T[] = {
        {"select", 0x0001}, {"start", 0x0008}, {"up", 0x0010}, {"right", 0x0020},
        {"down", 0x0040}, {"left", 0x0080}, {"l", 0x0100}, {"r", 0x0200},
        {"triangle", 0x1000}, {"circle", 0x2000}, {"cross", 0x4000}, {"square", 0x8000},
        {"none", 0}, {"1", 0x2000},
    };
    for (size_t i = 0; i < sizeof T / sizeof T[0]; i++) if (!strcmp(name, T[i].n)) return T[i].b;
    fprintf(stderr, "[host] botón desconocido en DIVAEX_AUTO: %s\n", name);
    return 0;
}

static void auto_parse(const char *spec) {
    /* Antes se copiaba a un búfer de 512 caracteres y se guardaban 64 pasos: una
     * secuencia más larga se cortaba sin avisar y la prueba dejaba de pulsar a los 212 s. */
    char *buf = _strdup(spec);
    if (!buf) return;
    for (char *t = strtok(buf, ","); t && g_auto_n < AUTO_MAX; t = strtok(NULL, ",")) {
        auto_step st = {0};
        if (!strncmp(t, "until:", 6)) {
            char *eq = strchr(t + 6, '=');
            if (!eq) { fprintf(stderr, "[host] paso mal escrito en DIVAEX_AUTO: %s\n", t); continue; }
            st.until = eq > t + 6 && eq[-1] == '!' ? 2 : 1;
            st.addr = (uint32_t)strtoul(t + 6, NULL, 16);
            char *slash;
            st.val = (uint32_t)strtoul(eq + 1, &slash, 16);
            if (*slash == '/') st.button = button_bit(slash + 1);   /* se pulsa cada 3 s mientras espera */
        } else {
            st.button = button_bit(t);
        }
        g_auto_seq[g_auto_n++] = st;
    }
    free(buf);
    fprintf(stderr, "[host] DIVAEX_AUTO: %d pasos\n", g_auto_n);
}

static volatile ULONGLONG g_autoplay_ms;
static void auto_press(ULONGLONG elapsed_ms) {
    static int idx;
    if (GetTickCount64() - g_autoplay_ms < 300) return;   /* en la canción manda el autoplay */
    static ULONGLONG step_ms = 20000;   /* cuándo empezó el paso actual */
    if (!g_auto_n || elapsed_ms < 20000) return;
    while (idx < g_auto_n - 1) {
        const auto_step *st = &g_auto_seq[idx];
        if (st->until) {
            const uint32_t v = psp_read32(st->addr);
            if ((st->until == 1) != (v == st->val)) {
                psp_ctrl_force((elapsed_ms - step_ms) % 3000 < AUTO_HOLD_MS ? st->button : 0);
                return;
            }
            fprintf(stderr, "[host] DIVAEX_AUTO: paso %d cumplido a los %.1f s (%08X = %08X)\n", idx,
                    elapsed_ms / 1000.0, st->addr, v);
            idx++;
            step_ms = elapsed_ms;
        } else if (elapsed_ms - step_ms >= 3000) {
            idx++;
            step_ms += 3000;
        } else {
            break;
        }
    }
    const auto_step *st = &g_auto_seq[idx];
    if (idx == g_auto_n - 1 && !st->until)   /* el último paso se repite cada 3 s */
        while (elapsed_ms - step_ms >= 3000) step_ms += 3000;
    psp_ctrl_force(!st->until && elapsed_ms - step_ms < AUTO_HOLD_MS ? st->button : 0);
}

/* Avance rápido: mientras se mantiene Tab (con la ventana enfocada), la pantalla
 * refresca a 4x y el juego, cuya velocidad sigue al refresco, va 4 veces más
 * rápido. Sirve para saltar logos, avisos y cargas. DIVAEX_TURBO=1 lo deja fijo,
 * para las pruebas sin manos. */
#define TURBO_FACTOR 4.0
static int g_turbo_fixed;
/* FPS del monitor en las canciones (60fps = 2; DIVAEX_HZ=<n> lo fija a n Hz): el refresco sube. Notas, baile y vídeo siguen
 * el reloj real, así que solo hay más imágenes. Hay canción mientras el juicio de notas corre desde
 * SONG_PLAYING_RA; en la pausa no corre, y en el final y los resultados (que van por fotogramas) viene de otro sitio. */
#define SONG_GONE_MS 500   /* sin juicio este tiempo: ya no hay canción. Con 200, un tirón de la PC bajaba a 60 Hz un instante */
static double g_song_hz;           /* > 0: fijo (DIVAEX_HZ); 0: no */
static int g_song_hz_monitor;      /* 60fps = 2: el del monitor donde está la ventana, leído al empezar cada canción */
static volatile ULONGLONG g_song_frame_ms;

/* Frecuencia del monitor que tiene la ventana del juego, o 0 si no se sabe. */
static double monitor_hz(void) {
    void *win = psp_window_handle();
    if (!win) return 0.0;
#ifdef _WIN32
    MONITORINFOEXW mi = { .cbSize = sizeof mi };
    DEVMODEW dm = { .dmSize = sizeof dm };
    if (GetMonitorInfoW(MonitorFromWindow((HWND)win, MONITOR_DEFAULTTOPRIMARY), (MONITORINFO *)&mi) &&
        EnumDisplaySettingsW(mi.szDevice, ENUM_CURRENT_SETTINGS, &dm) && dm.dmDisplayFrequency > 1)
        return (double)dm.dmDisplayFrequency;
    return 0.0;
#else
    /* shortcut: se llama desde el hilo vigilante y SDL pide el principal para el vídeo; solo lee lo que SDL
     * ya guarda del modo actual. Si da problemas, leerlo en el hilo de la ventana. */
    const SDL_DisplayMode *m = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow((SDL_Window *)win));
    return m && m->refresh_rate > 1.0f ? (double)m->refresh_rate : 0.0;
#endif
}

static void turbo_poll(void) {
    /* DIVAEX_TURBO_AT=<desde ms>,<hasta ms>: turbo solo en ese intervalo (prueba de soltar Tab). */
    static int window = -1;
    static ULONGLONG from, to;
    if (window < 0) {
        const char *w = getenv("DIVAEX_TURBO_AT");
        window = w && strchr(w, ',') ? 1 : 0;
        if (window) { from = strtoull(w, NULL, 10); to = strtoull(strchr(w, ',') + 1, NULL, 10); }
    }
    const ULONGLONG t = GetTickCount64() - g_started_ms;
    /* La tecla solo cuenta con la ventana del juego en primer plano: GetAsyncKeyState
     * es de todo el sistema, y un Tab en otra aplicación aceleraba el juego. */
#ifdef _WIN32
    const int focused = psp_window_handle() && GetForegroundWindow() == (HWND)psp_window_handle();
    const int tab = focused && (GetAsyncKeyState(VK_TAB) & 0x8000) != 0;
#else
    const int tab = 0;   /* shortcut: Tab no acelera fuera de Windows; leerlo de SDL si hace falta */
#endif
    const int turbo = g_turbo_fixed || (window && t >= from && t < to) || tab;
    const int song = (g_song_hz > 0.0 || g_song_hz_monitor) && GetTickCount64() - g_song_frame_ms < SONG_GONE_MS;
    static int was_song;
    static double song_hz;
    if (song && !was_song) {
        song_hz = g_song_hz > 0.0 ? g_song_hz : monitor_hz();
        if (song_hz < ORIGINAL_REFRESH_HZ + 1.0) song_hz = ORIGINAL_REFRESH_HZ;   /* un monitor de 60 Hz: nada que ganar */
    }
    was_song = song;
    const double hz = turbo ? ORIGINAL_REFRESH_HZ * TURBO_FACTOR : song ? song_hz : ORIGINAL_REFRESH_HZ;
    static double now_hz = ORIGINAL_REFRESH_HZ;
    if (hz == now_hz) return;
    now_hz = hz;
    psp_display_set_refresh_rate(hz);
    fprintf(stderr, "[hz] %.2f (t=%llums)\n", hz, (unsigned long long)t);
}

/* Hooks en el código del juego (allegrexrecomp emit --hook <addr>), ver scripts/regen.ps1. */
static void guest_str(uint32_t addr, char *out, size_t n) {
    size_t i = 0;
    if (addr >= 0x08000000u && addr < 0x0A000000u)
        for (; i + 1 < n; i++) { const char c = (char)psp_read8(addr + (uint32_t)i); if (!c) break; out[i] = c; }
    out[i] = 0;
}

#define SONG_FRAME_HOOK 0x089BC2DCu   /* juicio de notas */
#define SONG_PLAYING_RA 0x08902F14u   /* su llamada desde 0x08902F0C: la canción está sonando */
#define PAD_HOOK        0x08A9C870u   /* lector del mando de Alchemy */
#define CRI_ERROR_HOOK  0x08B93CFCu   /* informe de errores de CRI: (mensaje, argumento) */
#define CRI_ERROR2_HOOK 0x08B93C7Cu   /* segundo informe de errores de CRI: (mensaje) */
/* Bucle de presentación (función 0x08ADC840): a0 = obj+0x1F8 justo antes; si vale 2, espera un
 * vblank extra y el juego va a 30 FPS. Con 1 no espera: lo mismo que el parche «60fps» de la
 * comunidad, que cambia la lectura por «ori a0, zero, 1». */
#define FPS60_HOOK      0x08ADC920u
static int g_60fps;   /* DIVAEX_60FPS=1 (experimental) */
/* La traducción española de la comunidad cambia «slti a0, a0, 37» por «ori t1, zero, 37» en
 * 0x0891273C: así las canciones a partir de la 37 (las del DLC) usan la misma pantalla previa,
 * ya traducida. El código recompilado es el japonés, pero el EBOOT cargado en memoria trae su
 * instrucción: si es la de la traducción, aquí se reproduce su efecto (justo después). */
#define SONG37_HOOK     0x08912740u
#define SONG37_AT       0x0891273Cu
#define SONG37_PATCHED  0x34090025u   /* ori t1, zero, 0x25 */

/* DIVAEX_HOOKS=1: cualquier otro hook de regen.ps1 imprime sus primeras 40 llamadas con
 * los argumentos. Para investigar una función basta con añadirla allí. */
static void trace_hook(uint32_t addr) {
    static volatile LONG hits[64];
    static uint32_t seen[64];
    static ULONGLONG hooks_from = (ULONGLONG)-1;   /* DIVAEX_HOOKS_FROM=<ms> */
    static uint32_t stack_hook = (uint32_t)-1;     /* DIVAEX_HOOK_STACK=<hex> */
    if (hooks_from == (ULONGLONG)-1) hooks_from = getenv("DIVAEX_HOOKS_FROM") ? strtoull(getenv("DIVAEX_HOOKS_FROM"), NULL, 10) : 0;
    if (stack_hook == (uint32_t)-1) stack_hook = getenv("DIVAEX_HOOK_STACK") ? (uint32_t)strtoul(getenv("DIVAEX_HOOK_STACK"), NULL, 16) : 0;
    const ULONGLONG t = GetTickCount64() - g_started_ms;
    if (t < hooks_from) return;
    int k = 0;
    while (k < 64 && seen[k] && seen[k] != addr) k++;
    if (k == 64) return;   /* shortcut: 64 direcciones distintas como mucho; de sobra para una investigación */
    seen[k] = addr;
    const LONG n = InterlockedIncrement(&hits[k]);
    if (n > 40) return;
    /* La pila del juego: las palabras que parecen direcciones de retorno del EBOOT. */
    if (addr == stack_hook) {
        fprintf(stderr, "[pila] %08X:", addr);
        const uint32_t sp = psp_cpu.r[PSP_REG_SP];
        int shown = 0;
        for (uint32_t o = 0; o < 0x600 && shown < 14; o += 4) {
            const uint32_t w = psp_read32(sp + o);
            if (w >= 0x08804000u && w < 0x08BE8000u && (w & 3) == 0) { fprintf(stderr, " %08X", w); shown++; }
        }
        fprintf(stderr, "\n");
    }
    fprintf(stderr, "[hook] %08X a0=%08X a1=%08X a2=%08X a3=%08X ra=%08X t=%llums\n", addr,
            psp_cpu.r[PSP_REG_A0], psp_cpu.r[PSP_REG_A1], psp_cpu.r[PSP_REG_A2], psp_cpu.r[PSP_REG_A3],
            psp_cpu.r[PSP_REG_RA], (unsigned long long)t);
}

/* DIVAEX_AUTOPLAY=1 (pruebas de C3): durante una canción pulsa cada nota a su tiempo, para acabarla y comparar
 * el juicio a 60 y a 144 Hz. El juicio (a0 = objeto de la partida) mira la nota actual en *(a0+0x84):
 * +0xEB0 tipo (0-3 normal; 4-7 doble, botón + flecha), +0xE30 botón (6 △, 7 ○, 8 ×, 9 □), +0xE48 lo que falta para su
 * tiempo, en segundos; a0+0xDE70 es la ventana del juicio (0,13 s). La pulsación llega al juego en el fotograma siguiente: se pulsa
 * un fotograma antes. DIVAEX_AUTOPLAY_LOG=1 imprime cada nota nueva. */
static int g_autoplay;
/* g_autoplay_ms (declarado junto a auto_press): último fotograma de canción con el autoplay al mando */
static void autoplay(uint32_t obj) {
    static uint32_t last_note;
    static float last_t, dt = 1.0f / 60.0f;
    static int released;
    const uint32_t note = psp_read32(obj + 0x84);
    g_autoplay_ms = GetTickCount64();
    if (!note) { psp_ctrl_force(0); return; }
    const uint32_t type = psp_read32(note + 0xEB0), btn = psp_read32(note + 0xE30);
    uint32_t tbits = psp_read32(note + 0xE48), wbits = psp_read32(obj + 0xDE70);
    float t, win; memcpy(&t, &tbits, 4); memcpy(&win, &wbits, 4);
    if (note == last_note && t < last_t && last_t - t < 0.1f) dt = dt * 0.9f + (last_t - t) * 0.1f;
    last_t = t;
    if (note != last_note) {
        static int logged;
        if (getenv("DIVAEX_AUTOPLAY_LOG") && logged++ < 400)
            fprintf(stderr, "[autoplay] nota %08X tipo %u botón %u falta %.4f s ventana %.3f dt=%.4f\n", note, type, btn, t, win, dt);
        last_note = note;
        released = 0;
    }
    static const uint32_t face[4] = { 0x1000, 0x2000, 0x4000, 0x8000 };   /* △ ○ × □ */
    static const uint32_t arrow[4] = { 0x0010, 0x0020, 0x0040, 0x0080 };  /* ↑ → ↓ ← */
    uint32_t want = 0;
    if (type < 4 && btn >= 6 && btn <= 9) want = face[btn - 6];
    else if (type < 8) want = face[type & 3] | arrow[type & 3];   /* doble: tabla 0x08C0585A (0x44 △↑, 0x88 ○→...) */
    /* un fotograma suelto entre notas: el juego cuenta la pulsación nueva, no el botón mantenido */
    if (!released) { released = 1; psp_ctrl_force(0); return; }
    psp_ctrl_force(t <= dt ? want : 0);   /* llega en el fotograma siguiente, con ~0 s de margen */
}

void psp_game_hook(uint32_t addr) {
    /* Juicio de notas: corre en cada frame de una canción y en ningún menú. El mezclador
     * solo recorta el retraso acumulado por un tirón mientras sabe que hay canción. */
    if (addr == SONG_FRAME_HOOK) {
        /* Desde 0x08902F0C mientras suena la canción; al acabar o perder, y en los resultados (que cuentan
         * por fotogramas), desde 0x08902564. */
        if (psp_cpu.r[PSP_REG_RA] == SONG_PLAYING_RA) {
            g_song_frame_ms = GetTickCount64();
            if (g_autoplay) autoplay(psp_cpu.r[PSP_REG_A0]);
        }
        audio_out_song_frame();
        return;
    }
    if (addr == FPS60_HOOK) { if (g_60fps) psp_cpu.r[PSP_REG_A0] = 1; return; }
    if (addr == SONG37_HOOK) {
        if (psp_read32(SONG37_AT) == SONG37_PATCHED) {   /* a0 vuelve a ser el valor leído en 0x08912730 */
            static int told;
            if (!told++) fprintf(stderr, "[idioma] instrucción de la traducción en 0x%08X activa (canción %u)\n",
                                 SONG37_AT, psp_read32(psp_cpu.r[PSP_REG_V0] + 16));
            psp_cpu.r[PSP_REG_A0] = psp_read32(psp_cpu.r[PSP_REG_V0] + 16);
            psp_cpu.r[9] = 37;   /* t1 */
        }
        return;
    }
    /* Lector del mando (a0 = mando, a1 = oyente que recibe los eventos), con DIVAEX_PADLOG=1:
     * cada cambio de botones, y el oyente cada 2 s. */
    if (addr == PAD_HOOK) {
        static int on = -1;
        if (on < 0) on = getenv("DIVAEX_PADLOG") != NULL;
        if (!on) return;
        static ULONGLONG next;
        static uint32_t last_buttons;
        const ULONGLONG now = GetTickCount64();
        const uint32_t buttons = psp_read32(psp_cpu.r[PSP_REG_A0] + 32);   /* los del frame anterior */
        if (buttons != last_buttons) {
            last_buttons = buttons;
            fprintf(stderr, "[pad] t=%.2fs botones %08X  gestor+28=%04X +24=%08X +32=%08X\n",
                    (double)(now - g_started_ms) / 1000.0, buttons, psp_read16(0x08CC5D18u + 28),
                    psp_read32(0x08CC5D18u + 24), psp_read32(0x08CC5D18u + 32));
        }
        if (now >= next) {
            next = now + 2000;
            const uint32_t l = psp_cpu.r[PSP_REG_A1];
            fprintf(stderr, "[pad] t=%llus mando=%08X oyente=%08X vtable=%08X ra=%08X\n",
                    (unsigned long long)((now - g_started_ms) / 1000), psp_cpu.r[PSP_REG_A0], l,
                    l ? psp_read32(l + 4) : 0, psp_cpu.r[PSP_REG_RA]);
        }
        return;
    }
    /* Los informes de error de CRI se imprimen siempre: son raros y explican un fallo de audio o de archivos. */
    if (addr == CRI_ERROR2_HOOK) {
        char msg[160];
        guest_str(psp_cpu.r[PSP_REG_A0], msg, sizeof msg);
        static volatile LONG n;
        if (InterlockedIncrement(&n) <= 40) fprintf(stderr, "[cri2] %s (ra 0x%08X)\n", msg, psp_cpu.r[PSP_REG_RA]);
        return;
    }
    if (addr == CRI_ERROR_HOOK) {
        char msg[160], arg[160];
        guest_str(psp_cpu.r[PSP_REG_A0], msg, sizeof msg);
        guest_str(psp_cpu.r[PSP_REG_A1], arg, sizeof arg);
        fprintf(stderr, "[cri] %s | a1=0x%08X \"%s\" (ra 0x%08X)\n", msg, psp_cpu.r[PSP_REG_A1], arg, psp_cpu.r[PSP_REG_RA]);
        return;
    }
    static int debug_hooks = -1;
    if (debug_hooks < 0) debug_hooks = getenv("DIVAEX_HOOKS") != NULL;
    if (debug_hooks) trace_hook(addr);
}

/* DIVAEX_SNAP=<ms>,<ms>,... y DIVAEX_SNAP_PAT=<v>,<v>,...: fotografía la RAM del juego
 * (0x08800000-0x0A000000) en esos instantes y, en la última, lista las direcciones
 * cuyo valor de 8, 16 o 32 bits siguió exactamente esa secuencia. Sirve para encontrar
 * una variable que se sabe cómo cambia (p. ej. la canción seleccionada: 0,1,2,3). */
#define SNAP_BASE 0x08800000u
#define SNAP_SIZE 0x01800000u
static void snap_poll(ULONGLONG elapsed) {
    static int n_times = -1, taken;
    static ULONGLONG times[16];
    static long pat[16];
    static int neg[16];   /* «!v»: distinto de v */
    static uint8_t *shots[16];
    if (n_times < 0) {
        n_times = 0;
        const char *t = getenv("DIVAEX_SNAP"), *p = getenv("DIVAEX_SNAP_PAT");
        if (!t || !p) return;
        for (const char *s = t; s && *s && n_times < 16; s = strchr(s, ',') ? strchr(s, ',') + 1 : NULL)
            times[n_times++] = strtoull(s, NULL, 10);
        int n_pat = 0;
        for (const char *s = p; s && *s && n_pat < 16; s = strchr(s, ',') ? strchr(s, ',') + 1 : NULL) {
            neg[n_pat] = *s == '!';
            pat[n_pat++] = strtol(*s == '!' ? s + 1 : s, NULL, 0);
        }
        if (n_pat != n_times) { fprintf(stderr, "[snap] hacen falta tantos valores como instantes\n"); n_times = 0; }
    }
    if (taken >= n_times || elapsed < times[taken]) return;
    const uint8_t *ram = (const uint8_t *)psp_mem_ptr(SNAP_BASE, SNAP_SIZE);
    shots[taken] = (uint8_t *)malloc(SNAP_SIZE);
    if (!ram || !shots[taken]) { n_times = 0; return; }
    memcpy(shots[taken], ram, SNAP_SIZE);
    fprintf(stderr, "[snap] foto %d a los %llu ms\n", taken, (unsigned long long)elapsed);
    if (++taken < n_times) return;
    static const int W[3] = { 1, 2, 4 };
    for (int wi = 0; wi < 3; wi++) {
        const int w = W[wi];
        int hits = 0;
        for (uint32_t o = 0; o + (uint32_t)w <= SNAP_SIZE && hits < 40; o += (uint32_t)w) {
            int ok = 1;
            for (int k = 0; k < n_times && ok; k++) {
                long v = w == 1 ? shots[k][o] : w == 2 ? (long)*(uint16_t *)(shots[k] + o) : (long)*(int32_t *)(shots[k] + o);
                ok = neg[k] ? v != pat[k] : v == pat[k];
            }
            if (ok) { fprintf(stderr, "[snap] %d bytes en 0x%08X\n", w, SNAP_BASE + o); hits++; }
        }
    }
    for (int k = 0; k < n_times; k++) free(shots[k]);
}

/* Modo de prueba: con segundos en la línea de órdenes o DIVAEX_SHOT_MS. */
static int g_test_mode;

#ifndef _WIN32
#define __stdcall
#endif
static unsigned __stdcall watchdog(void *arg) {
    (void)arg;
    const char *prof_env = getenv("DIVAEX_PROF_AT");   /* ms: cuándo empezar a contar funciones */
    const ULONGLONG prof_at = prof_env ? (ULONGLONG)atoi(prof_env) : 0;
    int prof_started = 0;
    psp_name_host_thread("host watchdog");
    /* DIVAEX_CPU_FROM=<ms>: medir la CPU por hilo desde ese momento hasta el final de la prueba. */
    const char *cpu_env = getenv("DIVAEX_CPU_FROM");
    int cpu_marked = 0;
    const char *ms_env = getenv("DIVAEX_SHOT_MS");
    const ULONGLONG shot_ms = ms_env && atoi(ms_env) > 0 ? (ULONGLONG)atoi(ms_env) : 5000;
    ULONGLONG next = g_started_ms + shot_ms;
    for (;;) {
        Sleep(50);
        const ULONGLONG now = GetTickCount64();
        auto_press(now - g_started_ms);
        if (cpu_env && !cpu_marked && now - g_started_ms >= (ULONGLONG)atoi(cpu_env)) { cpu_mark(); cpu_marked = 1; }
        snap_poll(now - g_started_ms);
        /* DIVAEX_POKE=<dirección hex>,<valor>,<desde ms>: escribe ese valor de 32 bits cada
         * 50 ms a partir de ese momento (para probar hipótesis: «¿y si este campo fuera 0?»). */
        {
            static int poke = -1;
            static uint32_t poke_at, poke_val;
            static ULONGLONG poke_from;
            if (poke < 0) {
                const char *s = getenv("DIVAEX_POKE");
                poke = 0;
                if (s && strchr(s, ',') && strchr(strchr(s, ',') + 1, ',')) {
                    poke_at = (uint32_t)strtoul(s, NULL, 16);
                    poke_val = (uint32_t)strtoul(strchr(s, ',') + 1, NULL, 0);
                    poke_from = strtoull(strchr(strchr(s, ',') + 1, ',') + 1, NULL, 10);
                    poke = 1;
                }
            }
            if (poke && now - g_started_ms >= poke_from) psp_write32(poke_at, poke_val);
        }
        turbo_poll();
        /* DIVAEX_TRACE_MS=<ms>[,<ms>...]: el renderizador GL anota cada dibujo de un frame (caja, w, textura)
         * en cada uno de esos momentos («gl: trace N» separa uno de otro). */
        {
            static int traced;
            const char *t = getenv("DIVAEX_TRACE_MS");
            for (int k = 0; t && *t; k++) {
                const long at = strtol(t, (char **)&t, 10);
                if (k == traced && now - g_started_ms >= (ULONGLONG)at) { psp_render_gl_trace_frame(); traced++; break; }
                if (*t == ',') t++; else break;
            }
        }
        if (prof_env && !prof_started && now - g_started_ms >= prof_at) { psp_prof_reset(); prof_started = 1; }
        if (now >= next && !g_test_mode) next = now + 3600000ull;   /* jugando: sin capturas ni estadísticas */
        if (now >= next) {
            if ((now - g_started_ms) % 5000 < shot_ms) fprintf(stderr, "[host] %llus  vblanks %llu  flips %llu  ge cmds %llu\n",
                    (unsigned long long)((now - g_started_ms) / 1000),
                    (unsigned long long)psp_display_vblanks(), (unsigned long long)psp_display_flips(),
                    (unsigned long long)psp_ge_command_count());
            fprintf(stderr, "[audio] bloques %ld  pico %ld  volumen max 0x%lX  subidas sin datos %llu  cola %.0f ms  recortes %llu%s%c",
                    g_aud_blocks, g_aud_peak, g_aud_vmax, (unsigned long long)audio_out_underruns(),
                    audio_out_queued_now(), (unsigned long long)audio_out_trims(),
                    g_mute ? "  (silenciado)" : "", 10);
            g_aud_peak = 0; g_aud_vmax = 0;
            /* Una captura del framebuffer cada 5 s (PPM), para ver el arranque. */
            char shot[1100];
            snprintf(shot, sizeof shot, "%s/frame_%06llums.ppm", g_data_dir,
                     (unsigned long long)(now - g_started_ms));
            /* DIVAEX_PEEK=<dirección hex>,<bytes>: vuelca esa memoria del juego cada 5 s
             * (palabras y, al lado, las mismas como float). */
            const char *peek = getenv("DIVAEX_PEEK");
            if (peek) {
                uint32_t at = (uint32_t)strtoul(peek, NULL, 16), len = 64;
                const char *comma = strchr(peek, ',');
                if (comma) len = (uint32_t)strtoul(comma + 1, NULL, 0);
                for (uint32_t o = 0; o < len; o += 16) {
                    fprintf(stderr, "[peek] %08X:", at + o);
                    for (uint32_t k = 0; k < 16 && o + k < len; k += 4) fprintf(stderr, " %08X", psp_read32(at + o + k));
                    fprintf(stderr, "  |");
                    for (uint32_t k = 0; k < 16 && o + k < len; k += 4) {
                        uint32_t w = psp_read32(at + o + k);
                        float fv;
                        memcpy(&fv, &w, 4);
                        fprintf(stderr, " %g", fv);
                    }
                    fprintf(stderr, "\n");
                }
            }
            /* DIVAEX_NOSHOT=1: estadísticas sí, capturas no (para medir rendimiento sin
             * los parones de leer la imagen de la GPU). */
            static int noshot = -1;
            if (noshot < 0) noshot = getenv("DIVAEX_NOSHOT") != NULL;
            if (!noshot) {
                psp_display_capture(shot);
                snprintf(g_gl_shot, sizeof g_gl_shot, "%s/frame_%06llums_gl.ppm", g_data_dir,
                         (unsigned long long)(now - g_started_ms));
                psp_render_gl_take_screenshot(on_gl_shot);
            }
            next += shot_ms;
        }
        if (g_seconds && now - g_started_ms >= g_seconds * 1000ull) {
            fprintf(stderr, "[host] fin de la prueba (%u s)\n", g_seconds);
            sampler_dump("sample.txt");
            if (getenv("DIVAEX_WATCH")) psp_mem_watch_dump();   /* últimos escritores (build de traza) */
            if (cpu_marked) cpu_report(stderr);
            if (getenv("DIVAEX_DUMP")) { psp_threadman_dump(stderr); psp_threadman_dump_times(stderr); psp_hle_dump_counts(stderr, 60); psp_hle_dump_recent(stderr); if (prof_started) psp_prof_dump(stderr, 0); }
            fflush(NULL);
            _Exit(0);
        }
        if (psp_window_closed()) _Exit(0);
    }
}

/* Un idioma (game/lang/<código>/disc) guarda solo lo que cambia: el disco es game/jp, y encima van
 * sus archivos y sus parches. Así no hacen falta enlaces duros ni copias del juego por idioma. */
static char g_jp_disc[1024], g_lang_disc[1024];

/* game/jp si `disc` es game/lang/<código>/disc (lo que pasa el launcher); si no, 0. */
static int lang_base(const char *disc) {
    char p[1024];
    snprintf(p, sizeof p, "%s", disc);
    for (int i = 0; i < 3; i++) {   /* quita «disc», «<código>» y «lang» */
        size_t n = strlen(p);
        while (n && (p[n - 1] == '/' || p[n - 1] == '\\')) p[--n] = 0;
        char *s = strrchr(p, '/'), *b = strrchr(p, '\\');
        if (b > s) s = b;
        if (!s || (i == 0 && strcmp(s + 1, "disc")) || (i == 2 && strcmp(s + 1, "lang"))) return 0;
        *s = 0;
    }
    snprintf(g_jp_disc, sizeof g_jp_disc, "%s/jp", p);
    char sys[1100];
    struct stat st;
    snprintf(sys, sizeof sys, "%s/PSP_GAME", g_jp_disc);
    if (stat(sys, &st) != 0) return 0;
    snprintf(g_lang_disc, sizeof g_lang_disc, "%s", disc);
    return 1;
}

/* Un archivo del disco con su parche al lado (el CPK de un idioma, ver overlay.h) se lee a través de él. */
static int open_overlay(const char *guest, const char *host, psp_io_virtual *out) {
    (void)guest;
    overlay *o = NULL;
    const size_t jl = strlen(g_jp_disc);
    if (g_lang_disc[0] && !strncmp(host, g_jp_disc, jl) && (host[jl] == '/' || host[jl] == '\\')) {
        char p[1100], ov[1200];
        struct stat st;
        snprintf(p, sizeof p, "%s%s", g_lang_disc, host + jl);
        snprintf(ov, sizeof ov, "%s" OVERLAY_EXT, p);
        if (stat(ov, &st) == 0) o = overlay_open_at(host, ov);                                  /* parche del idioma */
        else if (stat(p, &st) == 0 && (st.st_mode & S_IFMT) == S_IFREG) o = overlay_open_at(p, NULL);   /* archivo suyo */
    }
    if (!o) o = overlay_open(host);
    if (!o) return 0;
    out->size = overlay_size(o);
    out->ctx = o;
    out->read = overlay_read;
    out->close = overlay_close;
    return 1;
}

static int divaex_main(int argc, char **argv) {
    if (argc < 4) {
        fprintf(stderr, "uso: %s <eboot.elf> <carpeta del disco> <carpeta de datos> [segundos]\n", argv[0]);
        /* Abierto con doble clic: la terminal es solo suya, así que se esconde y se abre el launcher, que
         * es quien sabe qué EBOOT, disco y carpeta de datos tocan. Desde una terminal, solo el uso. */
#ifdef _WIN32
        DWORD procs[2];
        if (GetConsoleProcessList(procs, 2) == 1) {
            ShowWindow(GetConsoleWindow(), SW_HIDE);
            char dir[MAX_PATH], exe[MAX_PATH + 64];
            GetModuleFileNameA(NULL, dir, MAX_PATH);
            char *slash = strrchr(dir, '\\');
            if (slash) *slash = 0;
            /* paquete: <raíz>\build\game\diva_extend.exe → <raíz>\DivaExtendRecomp.exe; desarrollo: al lado */
            snprintf(exe, sizeof exe, "%s\\..\\..\\DivaExtendRecomp.exe", dir);
            if (GetFileAttributesA(exe) == INVALID_FILE_ATTRIBUTES) snprintf(exe, sizeof exe, "%s\\diva_launcher.exe", dir);
            if ((INT_PTR)ShellExecuteA(NULL, "open", exe, NULL, NULL, SW_SHOWNORMAL) <= 32)
                MessageBoxA(NULL, "Abre DivaExtendRecomp.exe para jugar: este archivo es el motor del juego y lo lanza el launcher.\n\n"
                                  "Open DivaExtendRecomp.exe to play: this file is the game engine, started by the launcher.",
                            "DivaExtendRecomp", MB_ICONINFORMATION);
        }
#endif
        return 2;
    }
    setvbuf(stderr, NULL, _IONBF, 0);
    g_seconds = argc > 4 ? (unsigned)strtoul(argv[4], NULL, 10) : 0;
    g_test_mode = g_seconds != 0 || getenv("DIVAEX_SHOT_MS") != NULL;
    snprintf(g_data_dir, sizeof g_data_dir, "%s", argv[3]);
    if (getenv("DIVAEX_AUTO") && strcmp(getenv("DIVAEX_AUTO"), "0") != 0) auto_parse(getenv("DIVAEX_AUTO"));
    g_autoplay = getenv("DIVAEX_AUTOPLAY") && atoi(getenv("DIVAEX_AUTOPLAY"));
#ifdef _WIN32
    SetUnhandledExceptionFilter(on_crash);
#endif

    char ms[1100];
    snprintf(ms, sizeof ms, "%s/ms", argv[3]);
    _mkdir(argv[3]);
    _mkdir(ms);

    if (psp_mem_init() != 0) { fprintf(stderr, "[host] no se pudo iniciar la memoria\n"); return 1; }
    /* DIVAEX_WATCH=<hex>: vigila las escrituras a esa dirección (ver psp_mem_watch_dump). */
    if (getenv("DIVAEX_WATCH")) psp_mem_watch_write((uint32_t)strtoul(getenv("DIVAEX_WATCH"), NULL, 16));
    psp_module m;
    if (psp_module_load(argv[1], MODULE_SPAN, &m) != 0) return 1;
    psp_cpu_reset();
    psp_hle_init();
    psp_threadman_set_realtime(1);
    psp_set_miss_handler(on_dispatch_miss);
    psp_display_set_refresh_rate(ORIGINAL_REFRESH_HZ);

    psp_sysmem_set_range((m.mem_end + 0xFFFu) & ~0xFFFu, USER_MEMORY_END);
    const uint32_t stack = psp_sysmem_alloc(START_STACK_SIZE, 1);
    if (!stack) { fprintf(stderr, "[host] sin memoria para la pila inicial\n"); return 1; }
    m.stack_top = stack + START_STACK_SIZE - 16;

    psp_io_set_root(argv[3]);
    psp_savedata_set_event_handler(on_savedata_event);
    psp_io_set_disc_root(lang_base(argv[2]) ? g_jp_disc : argv[2]);
    psp_io_set_open_hook(open_overlay);
#ifdef __ANDROID__
    if (android_load_game() != 0) return 1;
#else
    psp_recomp_register();
#endif
    fprintf(stderr, "[host] módulo 0x%08X..0x%08X  entry 0x%08X  gp 0x%08X  %d constructores  %u funciones\n",
            m.base, m.mem_end, m.entry, m.gp, m.nctors, psp_dispatch_count());

    settings_load(g_data_dir);
#ifdef __ANDROID__
    /* Medido en un Helio G96: escala 3, 60 FPS en una canción; 4 (lo habitual en el PC), 49. */
    if (g_settings.scale > 3) g_settings.scale = 3;
    g_settings.window_mode = 2;   /* siempre pantalla completa: en ventana se ven las barras de Android */
#endif
#ifndef _WIN32
    /* En WSL, Mesa dibuja por defecto con la CPU (llvmpipe), que le quita tiempo a WSLg para copiar
     * la ventana a Windows y el juego se ve trabado. /dev/dxg es la GPU de Windows: Mesa la usa con
     * d3d12, si la distribución lo trae (con uno que no existe, Mesa no abre nada). Lo que ponga el
     * usuario en el entorno gana. */
    if (access("/dev/dxg", F_OK) == 0 && !getenv("GALLIUM_DRIVER") && !getenv("LIBGL_ALWAYS_SOFTWARE") &&
        (access("/usr/lib/x86_64-linux-gnu/dri/d3d12_dri.so", F_OK) == 0 ||
         access("/usr/lib64/dri/d3d12_dri.so", F_OK) == 0 || access("/usr/lib/dri/d3d12_dri.so", F_OK) == 0))
        setenv("GALLIUM_DRIVER", "d3d12", 0);
#endif
    if (psp_window_start("DivaExtendRecomp", 2) != 0) {
        fprintf(stderr, "[host] no se pudo abrir la ventana\n");
        return 1;
    }
    /* Renderizador y opciones gráficas desde settings.ini (ver settings.c). Las variables
     * DIVAEX_RENDERER=gl|d3d11|software y DIVAEX_SCALE=1..8 lo anulan, para las pruebas.
     * El renderizador se elige antes de psp_ge_set_async(1). */
    const char *renderer = getenv("DIVAEX_RENDERER");
    if (renderer) { g_settings.software = !strcmp(renderer, "software"); g_settings.d3d11 = !strcmp(renderer, "d3d11"); }
    if (getenv("DIVAEX_SCALE")) g_settings.scale = atoi(getenv("DIVAEX_SCALE"));
    const int fps_mode = getenv("DIVAEX_60FPS") ? atoi(getenv("DIVAEX_60FPS")) : g_settings.fps60;   /* 0 30, 1 60, 2 monitor */
    g_60fps = fps_mode != 0;
    g_song_hz_monitor = fps_mode == 2;
    if (getenv("DIVAEX_HZ") && g_60fps) g_song_hz = atof(getenv("DIVAEX_HZ"));   /* sin 60 FPS el juego espera dos vblanks */
    if (!g_settings.software) {
        psp_render_gl_set_scale(g_settings.scale);
        psp_render_gl_set_present_filter(g_settings.smooth);
        /* Pantalla ancha: el lienzo ancho heredado del port del primer DIVA (hasta 976x512). Vista 2 muestra
         * más de la escena 3D en ventanas anchas; DIVAEX_WIDE (pruebas) da la vista: 0 apagado, 1 recorta. */
        const int wide = getenv("DIVAEX_WIDE") ? atoi(getenv("DIVAEX_WIDE")) : g_settings.wide ? 2 : 0;
        if (wide > 0) {
            psp_render_gl_set_wide(1);
            psp_render_gl_set_wide_view(wide);
        }
        psp_render_gl_set_texture_filter(getenv("DIVAEX_TEXFILTER") ? atoi(getenv("DIVAEX_TEXFILTER")) : g_settings.tex_filter);
        psp_render_gl_set_anisotropy(getenv("DIVAEX_ANISO") ? atoi(getenv("DIVAEX_ANISO")) : g_settings.aniso);
        /* El color del contador se mide contra el ritmo que toca: 30, o 60 con la opción. */
        psp_render_gl_set_overlay(g_settings.show_fps ? (g_60fps ? 60 : 30) : 0);
        /* DIVAEX_TEXDUMP=<carpeta>: guarda cada textura como <huella>.png (para encontrar las que hay que traducir) */
        if (getenv("DIVAEX_TEXDUMP")) psp_render_gl_set_dump_dir(getenv("DIVAEX_TEXDUMP"));
        {   /* texturas traducidas del idioma: <carpeta del EBOOT>\texturas\<huella>.rgba (las arma el launcher) */
            static char dir[1024];
            snprintf(dir, sizeof dir, "%s", argv[1]);
            char *slash = strrchr(dir, '\\');
            if (!slash) slash = strrchr(dir, '/');
            if (slash && (size_t)(slash - dir) + 10 < sizeof dir) {
                strcpy(slash + 1, "texturas");
                struct stat st;
                if (stat(dir, &st) == 0) psp_render_gl_set_language_dir(dir);
            }
        }
        /* Medido: con VSync los flips siguen sin bloquear (~0,07 ms) y el ritmo no cambia. */
        psp_render_gl_set_vsync(getenv("DIVAEX_VSYNC") ? strcmp(getenv("DIVAEX_VSYNC"), "0") != 0 : g_settings.vsync);
#ifdef PSPRECOMP_HAS_D3D11
        /* Direct3D 11 (en pruebas): lo mismo que OpenGL, dibujado con Direct3D 11. Si no arranca, OpenGL. */
        if (g_settings.d3d11 && psp_render_select("d3d11") == 0) psp_window_set_external(1);
        else
#endif
        if (psp_render_select("gl") == 0) psp_window_set_external(1);
        else fprintf(stderr, "[host] OpenGL no disponible, se usa el renderizador por software\n");
    }
    psp_window_set_mode(g_settings.window_mode);
    _Static_assert(DIVAEX_BUTTONS == PSP_BIND_COUNT, "settings.h y window.h numeran igual los botones");
    for (int i = 0; i < PSP_BIND_COUNT; i++) {
        psp_window_set_key(i, g_settings.keys[i]);
        psp_window_set_pad(i, g_settings.pads[i]);
    }
    fprintf(stderr, "[host] renderizador %s\n", psp_render_current()->name);
    psp_ge_set_async(1);

    g_turbo_fixed = getenv("DIVAEX_TURBO") && strcmp(getenv("DIVAEX_TURBO"), "0") != 0;
    g_mute = getenv("DIVAEX_MUTE") && strcmp(getenv("DIVAEX_MUTE"), "0") != 0;
    audio_out_start();
    psp_audio_set_sink(audio_sink);
    psp_audio_set_lead(AUDIO_LEAD_US);

    g_started_ms = GetTickCount64();
    sampler_start();
#ifdef _WIN32
    _beginthreadex(NULL, 0, watchdog, NULL, 0, NULL);
#else
    {
        pthread_t wd;
        if (pthread_create(&wd, NULL, (void *(*)(void *))(void *)watchdog, NULL) == 0) pthread_detach(wd);
    }
#endif
    psp_name_host_thread("host vblank");
    const uint32_t result = psp_module_start(&m);
    fprintf(stderr, "[host] module_start devolvió 0x%08X\n", result);

    /* DIVAEX_VBTRACE=1: cuándo corre cada interrupción de vblank (vbtrace.txt),
     * con el mismo reloj que la traza HLE. */
    FILE *vbt = getenv("DIVAEX_VBTRACE") ? fopen("vbtrace.txt", "w") : NULL;
    if (vbt) setvbuf(vbt, NULL, _IOFBF, 1 << 16);
    LARGE_INTEGER qf; QueryPerformanceFrequency(&qf);
    for (;;) {
        /* Espera al siguiente vblank y entrega su interrupción, salvo que el
         * hilo principal del juego haya llegado antes y ya lo haya hecho. */
        LARGE_INTEGER a, b;
        QueryPerformanceCounter(&a);
        psp_display_wait_vblank();
        QueryPerformanceCounter(&b);
        if (vbt) fprintf(vbt, "%12.3f vblank-intr %.3f ms\n", (double)a.QuadPart * 1000.0 / (double)qf.QuadPart,
                         (double)(b.QuadPart - a.QuadPart) * 1000.0 / (double)qf.QuadPart);
    }
}

/* Las llamadas del juego se anidan como llamadas del host: el hilo que lo arranca necesita la misma
 * pila que los del juego (64 MB). En Windows la fija el enlazador; en Linux se le da un hilo. */
#ifdef _WIN32
int main(int argc, char **argv) { return divaex_main(argc, argv); }
#else
static int g_argc, g_rc;
static char **g_argv;
static void *main_thread(void *arg) { (void)arg; g_rc = divaex_main(g_argc, g_argv); return NULL; }
int main(int argc, char **argv) {
#ifdef __ANDROID__
    /* SDLActivity no pasa argumentos: el juego, las partidas y el registro van en la carpeta de la app. */
    /* El juego es la carpeta que arma el launcher del PC («Exportar para Android»), copiada a la memoria
     * del teléfono como DivaExtendRecomp; la app pide «Acceso a todos los archivos» para leerla
     * (DivaActivity.java). Para pruebas, antes la carpeta privada de la app (ver docs/android.md). */
    const char *ext = SDL_GetAndroidExternalStoragePath(), *priv = SDL_GetAndroidInternalStoragePath();
    static char eboot[1100], disc[1100], data[1100], log[1100], shared[1100];
    static char *av[] = { "diva_extend", eboot, disc, data, NULL, NULL };
    struct stat st;
    snprintf(shared, sizeof shared, "%s/DivaExtendRecomp", getenv("EXTERNAL_STORAGE") ? getenv("EXTERNAL_STORAGE") : "/sdcard");
    const char *root = NULL;
    for (int tries = 0; !root && tries < 2; tries++) {
        snprintf(disc, sizeof disc, "%s/game/jp", priv ? priv : "");
        if (priv && stat(disc, &st) == 0) root = priv;
        snprintf(disc, sizeof disc, "%s/game/jp", shared);
        if (!root && stat(disc, &st) == 0) root = shared;
        if (!root && tries == 0)   /* quizá aún no tiene el permiso: tras el aviso se mira otra vez */
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "DivaExtendRecomp",
                "No encuentro el juego. En el PC, usa «Exportar para Android» en el launcher y copia esa carpeta "
                "a la memoria interna del teléfono con el nombre DivaExtendRecomp. Dale a esta app «Acceso a todos "
                "los archivos» en los ajustes de Android.\n\n"
                "Game not found. On your PC, use \"Export for Android\" in the launcher and copy that folder to the "
                "phone's internal storage as DivaExtendRecomp. Give this app \"All files access\" in Android's settings.",
                NULL);
    }
    if (!root) return 1;
    snprintf(g_android_root, sizeof g_android_root, "%s", root);
    snprintf(log, sizeof log, "%s/log.txt", root == priv && ext ? ext : root);   /* donde el jugador lo encuentra */
    freopen(log, "w", stderr);
    fprintf(stderr, "[host] carpeta del juego: %s\n", root);
    /* Siempre apaisado: con una ventana redimensionable SDL deja girar a vertical. */
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
    snprintf(eboot, sizeof eboot, "%s/game/jp/PSP_GAME/SYSDIR/NPJH50465_EBOOT.reloc.elf", root);
    snprintf(disc, sizeof disc, "%s/game/jp", root);
    snprintf(data, sizeof data, "%s/game/data", root);
    argc = 4;
    argv = av;
    /* Pruebas: env.txt en la carpeta privada de la app (la escribe adb con run-as; bench-android.ps1),
     * con líneas CLAVE=valor (DIVAEX_AUTO...). Dos claves son de aquí: SEGUNDOS (la duración de la
     * prueba, el 4.º argumento en el PC) y DATOS (otra carpeta de partidas, dentro de la privada). */
    static char env_path[1100], seconds[16];
    const char *env_dir = priv ? priv : root;
    snprintf(env_path, sizeof env_path, "%s/env.txt", env_dir);
    FILE *env = fopen(env_path, "r");
    if (env) {
        char line[2048];
        while (fgets(line, sizeof line, env)) {
            line[strcspn(line, "\r\n")] = 0;
            char *eq = strchr(line, '=');
            if (!eq || line[0] == '#') continue;
            *eq = 0;
            if (!strcmp(line, "SEGUNDOS")) { snprintf(seconds, sizeof seconds, "%s", eq + 1); av[4] = seconds; argc = 5; }
            else if (!strcmp(line, "DATOS")) snprintf(data, sizeof data, "%s/%s", env_dir, eq + 1);
            else setenv(line, eq + 1, 1);
            fprintf(stderr, "[host] env.txt: %s=%s\n", line, eq + 1);
        }
        fclose(env);
    }
    /* Medido en un Helio G96 (2 A76 y 6 A55): la canción a 60 FPS en vez de 53. DIVAEX_TODOS=1 lo quita. */
    if (!getenv("DIVAEX_TODOS")) android_fast_cores();
    if (!getenv("DIVAEX_SIN_VSYNC")) android_vsync_start();
    /* El idioma de settings.ini (lo elige el launcher del PC): su EBOOT y su disco, si se exportaron. */
    settings_load(data);
    char lang_eboot[1100];
    snprintf(lang_eboot, sizeof lang_eboot, "%s/game/lang/%s/eboot.reloc.elf", root, g_settings.lang);
    if (g_settings.lang[0] && stat(lang_eboot, &st) == 0) {
        snprintf(eboot, sizeof eboot, "%s", lang_eboot);
        snprintf(disc, sizeof disc, "%s/game/lang/%s/disc", root, g_settings.lang);
        fprintf(stderr, "[host] idioma %s\n", g_settings.lang);
    } else if (g_settings.lang[0]) {
        fprintf(stderr, "[host] el idioma %s no se exportó: japonés\n", g_settings.lang);
    }
#endif
    g_argc = argc;
    g_argv = argv;
    pthread_attr_t at;
    pthread_t t;
    pthread_attr_init(&at);
    pthread_attr_setstacksize(&at, 64u << 20);
    if (pthread_create(&t, &at, main_thread, NULL) != 0) return divaex_main(argc, argv);
    pthread_join(t, NULL);
    return g_rc;
}
#endif
