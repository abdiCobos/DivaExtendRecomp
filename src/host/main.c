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
#include <psprecomp/cpu.h>
#include <psprecomp/dispatch.h>
#include <psprecomp/hle.h>
#include <psprecomp/mem.h>
#include <psprecomp/module.h>
#include <psprecomp/window.h>

#include <direct.h>
#include <process.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

#include "audio_out.h"
#include "settings.h"
#include "sampler.h"

/* En portátiles con dos GPU, Windows da la integrada a todo programa que no pida
 * otra cosa. Estos dos símbolos exportados piden la dedicada a los drivers de
 * NVIDIA (Optimus) y AMD (PowerXpress). Medido en una canción con Iris Xe frente
 * a una RTX 3050: casi todo el tiempo de la GE se iba en el driver de Intel. */
#ifndef DIVAEX_INTEGRATED_GPU   /* la variante de pruebas diva_extend_igpu no la pide */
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

static LONG WINAPI on_crash(EXCEPTION_POINTERS *e) {
    fprintf(stderr, "[host] excepción 0x%08lX en %p (pc guest 0x%08X, ra 0x%08X)\n",
            e->ExceptionRecord->ExceptionCode, e->ExceptionRecord->ExceptionAddress,
            psp_cpu.pc, psp_cpu.r[PSP_REG_RA]);
    _Exit(4);
}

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

static void auto_press(ULONGLONG elapsed_ms) {
    static int idx;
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
static int g_turbo_on, g_turbo_fixed;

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
    const int focused = psp_window_handle() && GetForegroundWindow() == (HWND)psp_window_handle();
    const int want = g_turbo_fixed || (window && t >= from && t < to) || (focused && (GetAsyncKeyState(VK_TAB) & 0x8000) != 0);
    if (want == g_turbo_on) return;
    g_turbo_on = want;
    psp_display_set_refresh_rate(want ? ORIGINAL_REFRESH_HZ * TURBO_FACTOR : ORIGINAL_REFRESH_HZ);
}

/* DIVAEX_ADX=1: estado de la lista de recursos que espera la escena tras NEW GAME
 * (objeto 0x08D20C60, ver docs/progreso.md): por cada elemento, el estado de su
 * reproductor ADXT (byte handle+1: 0 parado, 1 cabecera, 2 preparando,
 * 3 reproduciendo, 4 fin de decodificación, 5 fin de reproducción, 6 error). */
static volatile LONG g_hk_lock_ok, g_hk_lock_fail, g_hk_stream_exec;
static void guest_str(uint32_t addr, char *out, size_t n);
static void adx_report(void) {
    const uint32_t obj = 0x08D20C60u;
    const uint32_t n = psp_read32(obj + 4), flags = psp_read8(obj + 200), list = psp_read32(obj + 2024);
    fprintf(stderr, "[adx] lista 0x%08X: %u elementos, flags 0x%02X, handles en 0x%08X:", obj, n, flags, list);
    for (uint32_t i = 0; i < n && i < 16 && list; i++) {
        const uint32_t h = psp_read32(list + 4 * i);
        fprintf(stderr, " [%u] h=0x%08X stat=%d", i, h, h ? (int)(int8_t)psp_read8(h + 1) : -1);
    }
    fprintf(stderr, "\n");
    /* Servidor de streams ADX (0x08B7C5FC): bandera de "en uso" y los 40 streams
     * de 104 bytes; el primer byte a 1 significa que el stream está activo. */
    fprintf(stderr, "[adx] servidor: try-lock ok=%ld fallo=%ld, stream_exec=%ld, callback lock 0x%08X / 0x%08X, bandera 0x08D731DC=%u, streams activos:",
            g_hk_lock_ok, g_hk_lock_fail, g_hk_stream_exec, psp_read32(0x08D7DF9Cu), psp_read32(0x08D7DD04u), psp_read32(0x08D731DCu));
    for (uint32_t k = 0; k < 40; k++) {
        const uint32_t st = 0x08D98180u + k * 104u;
        if (psp_read8(st)) fprintf(stderr, " %u(%d)", k, (int)(int8_t)psp_read8(st));
    }
    fprintf(stderr, "\n");
    /* Servidores registrados en el despachador de CRI (0x08B8F72C): 6 x (función, argumento, ?). */
    fprintf(stderr, "[adx] servidores audio (0x08D7DDA4):");
    for (uint32_t k = 0; k < 6; k++)
        fprintf(stderr, " [%u] fn=%08X arg=%08X", k, psp_read32(0x08D7DDA4u + k * 12), psp_read32(0x08D7DDA8u + k * 12));
    fprintf(stderr, "%c", 10);
    fprintf(stderr, "[adx] servidores CRI:");
    for (uint32_t k = 0; k < 6; k++)
        fprintf(stderr, " [%u] fn=%08X arg=%08X x=%08X", k, psp_read32(0x08D7DE24u + k * 12),
                psp_read32(0x08D7DE28u + k * 12), psp_read32(0x08D7DE2Cu + k * 12));
    fprintf(stderr, "\n");
    /* Volcado del reproductor ADXT 0 de la lista (0xC4 bytes). */
    const uint32_t h0 = list ? psp_read32(list) : 0;
    fprintf(stderr, "[adx] adxt 0x%08X:", h0);
    if (h0) for (uint32_t o = 0; o < 0xC4; o += 4) fprintf(stderr, "%s%08X", o % 32 ? " " : "\n[adx]   ", psp_read32(h0 + o));
    fprintf(stderr, "\n");
    /* Lo que apuntan algunos campos del reproductor: volcado corto y texto, si lo hay. */
    if (h0) {
        static const uint32_t offs[] = { 0x20, 0x2C, 0x94, 0xAC };
        for (size_t k = 0; k < sizeof offs / sizeof offs[0]; k++) {
            const uint32_t pp = psp_read32(h0 + offs[k]);
            if (pp < 0x08800000u || pp >= 0x0A000000u) continue;
            char txt[64];
            guest_str(pp, txt, sizeof txt);
            fprintf(stderr, "[adx]   adxt+0x%02X -> 0x%08X:", offs[k], pp);
            for (uint32_t o = 0; o < 48; o += 4) fprintf(stderr, " %08X", psp_read32(pp + o));
            fprintf(stderr, "  \"%.40s\"\n", txt);
        }
    }
    /* Volcado del stream 0 y de su objeto de lectura (stream+8). */
    const uint32_t st0 = 0x08D98180u, ld = psp_read32(st0 + 8);
    fprintf(stderr, "[adx] stream0:");
    for (uint32_t o = 0; o < 104; o += 4) fprintf(stderr, "%s%08X", o % 32 ? " " : "\n[adx]   ", psp_read32(st0 + o));
    fprintf(stderr, "\n[adx] lector 0x%08X:", ld);
    if (ld >= 0x08800000u && ld < 0x0A000000u)
        for (uint32_t o = 0; o < 96; o += 4) fprintf(stderr, "%s%08X", o % 32 ? " " : "\n[adx]   ", psp_read32(ld + o));
    fprintf(stderr, "\n");
}

/* Hooks en el código del juego (allegrexrecomp emit --hook <addr>), ver scripts/regen.ps1. */
static void guest_str(uint32_t addr, char *out, size_t n) {
    size_t i = 0;
    if (addr >= 0x08000000u && addr < 0x0A000000u)
        for (; i + 1 < n; i++) { const char c = (char)psp_read8(addr + (uint32_t)i); if (!c) break; out[i] = c; }
    out[i] = 0;
}

#define SONG_FRAME_HOOK 0x089BC2DCu   /* ver psp_game_hook y scripts/regen.ps1 */

/* Hooks de rastreo: imprime las primeras llamadas a cada dirección con sus argumentos. */
static const uint32_t TRACE_HOOKS[] = {
    0x08B7C3D0, 0x08B7C7BC, 0x08B7C9F0, 0x08B7BD5C, 0x08B7C0A0, 0x08B7C16C, 0x08B7C448, 0x08B7CC24,
    0x0897E000, 0x088E1D6C, 0x088E1604, 0x08B7DA4C, 0x08B7D884, 0x08B81494, 0x08B82464, 0x08B7EEFC, 0x08B7D844, 0x08B7D8B8, 0x088087E4, 0x089C60A0, 0x08A18F78, 0x08A19138, 0x08A75988, 0x08B8759C, 0x08B86E44,
};
static volatile LONG g_trace_hits[sizeof TRACE_HOOKS / sizeof TRACE_HOOKS[0]];

#define INPUT_QUERIES 9
static const uint32_t INPUT_QUERY[INPUT_QUERIES] = {
    0x08963608, 0x0896366C, 0x089636D0, 0x08963754, 0x089637B8, 0x0896383C, 0x089638A0, 0x08963924, 0x08963988,
};
static volatile LONG g_input_query_hits[INPUT_QUERIES][32];

static void input_queries_dump(void) {
    for (int q = 0; q < INPUT_QUERIES; q++)
        for (int id = 0; id < 32; id++)
            if (g_input_query_hits[q][id])
                fprintf(stderr, "[entrada] %08X(id %d): %ld\n", INPUT_QUERY[q], id, g_input_query_hits[q][id]);
}

void psp_game_hook(uint32_t addr) {
    /* Juicio de notas: corre en cada frame de una canción y en ningún menú. El mezclador
     * solo recorta el retraso acumulado por un tirón mientras sabe que hay canción. */
    if (addr == SONG_FRAME_HOOK) { audio_out_song_frame(); return; }
    /* Lector del mando de Alchemy (a0 = mando, a1 = oyente que recibe los eventos):
     * uno cada 2 s, para ver si el oyente cambia (bug de la segunda pantalla de resultados). */
    if (addr == 0x08A9C870u) {
        static int on = -1;   /* solo con DIVAEX_PADLOG=1 */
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
    /* El rastreo de CRI/ADX es para depurar: al jugar, solo los informes de error de CRI. */
    static int debug_hooks = -1;
    if (debug_hooks < 0) debug_hooks = getenv("DIVAEX_HOOKS") != NULL || getenv("DIVAEX_ADX") != NULL;
    if (!debug_hooks && addr != 0x08B93C7Cu && addr != 0x08B93CFCu) return;
    /* DIVAEX_HOOKS_FROM=<ms>: los hooks de rastreo empiezan a contar desde ese momento. */
    static ULONGLONG hooks_from = (ULONGLONG)-1;
    if (hooks_from == (ULONGLONG)-1) hooks_from = getenv("DIVAEX_HOOKS_FROM") ? strtoull(getenv("DIVAEX_HOOKS_FROM"), NULL, 10) : 0;
    /* Consultas al gestor de entrada del juego (0x08CC5D18): qué función y qué id de botón. */
    for (int q = 0; q < INPUT_QUERIES; q++) {
        if (addr != INPUT_QUERY[q]) continue;
        if (GetTickCount64() - g_started_ms >= hooks_from)
            InterlockedIncrement(&g_input_query_hits[q][psp_cpu.r[PSP_REG_A1] & 31]);
        return;
    }
    for (size_t k = 0; k < sizeof TRACE_HOOKS / sizeof TRACE_HOOKS[0]; k++) {
        if (addr != TRACE_HOOKS[k]) continue;
        if (GetTickCount64() - g_started_ms < hooks_from) return;
        /* DIVAEX_HOOK_STACK=<hex>: para ese hook, también las palabras de la pila del juego que
         * parecen direcciones de retorno (código del EBOOT): una pila de llamadas aproximada. */
        static uint32_t stack_hook = (uint32_t)-1;
        if (stack_hook == (uint32_t)-1) stack_hook = getenv("DIVAEX_HOOK_STACK") ? (uint32_t)strtoul(getenv("DIVAEX_HOOK_STACK"), NULL, 16) : 0;
        if (addr == stack_hook && g_trace_hits[k] < 40) {
            fprintf(stderr, "[pila] %08X:", addr);
            const uint32_t sp = psp_cpu.r[PSP_REG_SP];
            int shown = 0;
            for (uint32_t o = 0; o < 0x600 && shown < 14; o += 4) {
                const uint32_t w = psp_read32(sp + o);
                if (w >= 0x08804000u && w < 0x08BE8000u && (w & 3) == 0) { fprintf(stderr, " %08X", w); shown++; }
            }
            fprintf(stderr, "\n");
        }
        if (InterlockedIncrement(&g_trace_hits[k]) <= 40)
            fprintf(stderr, "[hook] %08X a0=%08X a1=%08X a2=%08X a3=%08X ra=%08X t=%llums\n", addr,
                    psp_cpu.r[PSP_REG_A0], psp_cpu.r[PSP_REG_A1], psp_cpu.r[PSP_REG_A2], psp_cpu.r[PSP_REG_A3],
                    psp_cpu.r[PSP_REG_RA], (unsigned long long)(GetTickCount64() - g_started_ms));
        return;
    }
    if (addr == 0x08B7C624u) {   /* servidor ADX, justo tras el try-lock: v0 = resultado */
        if (psp_cpu.r[PSP_REG_V0]) InterlockedIncrement(&g_hk_lock_ok); else InterlockedIncrement(&g_hk_lock_fail);
        return;
    }
    if (addr == 0x08B7B88Cu) { InterlockedIncrement(&g_hk_stream_exec); return; }   /* adxstmf_stat_exec */
    if (addr == 0x08B93C7Cu) {   /* segundo informe de errores de CRI: (mensaje) */
        char msg[160];
        guest_str(psp_cpu.r[PSP_REG_A0], msg, sizeof msg);
        static volatile LONG n; if (InterlockedIncrement(&n) <= 40)
            fprintf(stderr, "[cri2] %s (ra 0x%08X)%c", msg, psp_cpu.r[PSP_REG_RA], 10);
        return;
    }
    if (addr == 0x08B93CFCu) {   /* informe de errores de CRI: (mensaje, argumento) */
        char msg[160], arg[160];
        guest_str(psp_cpu.r[PSP_REG_A0], msg, sizeof msg);
        guest_str(psp_cpu.r[PSP_REG_A1], arg, sizeof arg);
        fprintf(stderr, "[cri] %s | a1=0x%08X \"%s\" (ra 0x%08X)\n", msg, psp_cpu.r[PSP_REG_A1], arg, psp_cpu.r[PSP_REG_RA]);
    }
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

static unsigned __stdcall watchdog(void *arg) {
    (void)arg;
    const int adx_debug = getenv("DIVAEX_ADX") != NULL;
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
            if (adx_debug) adx_report();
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
            input_queries_dump();
            if (cpu_marked) cpu_report(stderr);
            if (getenv("DIVAEX_DUMP")) { psp_threadman_dump(stderr); psp_threadman_dump_times(stderr); psp_hle_dump_counts(stderr, 60); psp_hle_dump_recent(stderr); if (prof_started) psp_prof_dump(stderr, 0); }
            fflush(NULL);
            _Exit(0);
        }
        if (psp_window_closed()) _Exit(0);
    }
}

int main(int argc, char **argv) {
    if (argc < 4) {
        fprintf(stderr, "uso: %s <eboot.elf> <carpeta del disco> <carpeta de datos> [segundos]\n", argv[0]);
        return 2;
    }
    setvbuf(stderr, NULL, _IONBF, 0);
    g_seconds = argc > 4 ? (unsigned)strtoul(argv[4], NULL, 10) : 0;
    g_test_mode = g_seconds != 0 || getenv("DIVAEX_SHOT_MS") != NULL;
    snprintf(g_data_dir, sizeof g_data_dir, "%s", argv[3]);
    if (getenv("DIVAEX_AUTO") && strcmp(getenv("DIVAEX_AUTO"), "0") != 0) auto_parse(getenv("DIVAEX_AUTO"));
    SetUnhandledExceptionFilter(on_crash);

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
    psp_io_set_disc_root(argv[2]);
    psp_recomp_register();
    fprintf(stderr, "[host] módulo 0x%08X..0x%08X  entry 0x%08X  gp 0x%08X  %d constructores  %u funciones\n",
            m.base, m.mem_end, m.entry, m.gp, m.nctors, psp_dispatch_count());

    settings_load(g_data_dir);
    if (psp_window_start("DivaExtendRecomp", 2) != 0) {
        fprintf(stderr, "[host] no se pudo abrir la ventana\n");
        return 1;
    }
    /* Renderizador y opciones gráficas desde settings.ini (ver settings.c). Las variables
     * DIVAEX_RENDERER=gl|software y DIVAEX_SCALE=1..8 lo anulan, para las pruebas.
     * El renderizador se elige antes de psp_ge_set_async(1). */
    const char *renderer = getenv("DIVAEX_RENDERER");
    if (renderer) g_settings.software = !strcmp(renderer, "software");
    if (getenv("DIVAEX_SCALE")) g_settings.scale = atoi(getenv("DIVAEX_SCALE"));
    if (!g_settings.software) {
        psp_render_gl_set_scale(g_settings.scale);
        psp_render_gl_set_present_filter(g_settings.smooth);
        psp_render_gl_set_overlay(g_settings.show_fps);
        /* Medido: con VSync los flips siguen sin bloquear (~0,07 ms) y el ritmo no cambia. */
        psp_render_gl_set_vsync(getenv("DIVAEX_VSYNC") ? strcmp(getenv("DIVAEX_VSYNC"), "0") != 0 : g_settings.vsync);
        if (psp_render_select("gl") == 0) psp_window_set_external(1);
        else fprintf(stderr, "[host] OpenGL no disponible, se usa el renderizador por software\n");
    }
    psp_window_set_mode(g_settings.window_mode);
    fprintf(stderr, "[host] renderizador %s\n", psp_render_current()->name);
    psp_ge_set_async(1);

    g_turbo_fixed = getenv("DIVAEX_TURBO") && strcmp(getenv("DIVAEX_TURBO"), "0") != 0;
    g_mute = getenv("DIVAEX_MUTE") && strcmp(getenv("DIVAEX_MUTE"), "0") != 0;
    audio_out_start();
    psp_audio_set_sink(audio_sink);
    psp_audio_set_lead(AUDIO_LEAD_US);

    g_started_ms = GetTickCount64();
    sampler_start();
    _beginthreadex(NULL, 0, watchdog, NULL, 0, NULL);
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
