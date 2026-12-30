/* Ver dialogos.h. El juego espera en estas pantallas (corren en su hilo), así que las pone el sistema: un
 * cuadro de Windows, uno de Android (DivaActivity.preguntar) o, en Linux, los de SDL y zenity. */
#include "dialogos.h"

#include <psprecomp/hle.h>
#include <psprecomp/port.h>
#include <psprecomp/window.h>

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#if !defined(_WIN32) && !defined(DIALOGOS_TEST)
#include <SDL3/SDL.h>
#endif
#ifdef __ANDROID__
#include <jni.h>
#include <stdlib.h>
#endif

/* Los tres primeros van por PSP_SAVE_CHOOSE_LOAD, _SAVE y _DELETE. */
enum { T_LOAD, T_SAVE, T_DELETE, T_NEW, T_REPLACE, T_SURE, T_NO, T_YES, T_OK, T_CANCEL, T_TYPE, T_TOOL, T_COUNT };
static const char *const TX[4][T_COUNT] = {
    { "Cargar una edición", "Guardar la edición", "Borrar una edición", "(Edición nueva)", "¿Reemplazar esta edición?",
      "¿Borrar esta edición? No se puede deshacer.", "No", "Sí", "Aceptar", "Cancelar", "Escribe el texto:",
      "Para escribir aquí hace falta zenity o kdialog. Instala uno de los dos." },
    { "Carregar uma edição", "Salvar a edição", "Apagar uma edição", "(Nova edição)", "Substituir esta edição?",
      "Apagar esta edição? Não dá para desfazer.", "Não", "Sim", "OK", "Cancelar", "Digite o texto:",
      "Para digitar aqui é preciso o zenity ou o kdialog. Instale um dos dois." },
    { "エディットをロード", "エディットをセーブ", "エディットを削除", "（新規データ）", "このエディットに上書きしますか？",
      "このエディットを削除しますか？元に戻せません。", "いいえ", "はい", "OK", "キャンセル", "文字を入力してください",
      "文字の入力にはzenityかkdialogが必要です。どちらかをインストールしてください。" },
    { "Load an edit", "Save the edit", "Delete an edit", "(New edit)", "Replace this edit?",
      "Delete this edit? This can't be undone.", "No", "Yes", "OK", "Cancel", "Type the text:",
      "Typing here needs zenity or kdialog. Install one of them." },
};
static int g_lang, g_letters;   /* g_letters: el juego en uso es una de nuestras traducciones */
#define T(id) TX[g_lang][id]

/* Pide una de esas filas y devuelve su número o, sin filas, deja cambiar `text` y devuelve 0. */
enum { ASK_BACK = -1, ASK_NOTHING = -2 };   /* el jugador se arrepintió; aquí no hay con qué preguntar */
static int ask(const char *label, const char *const *row, int n, char *text, size_t cap, int limit);
static ULONGLONG now_ms(void);

/* ---- el cuadro de cada sistema ------------------------------------------------------------- */

#ifdef DIALOGOS_TEST
/* la prueba pone los suyos */
#elif defined(_WIN32)

typedef struct { const char *label; const char *const *row; int n; char *text; size_t cap; int limit, result; HWND box; uint32_t held; } ask_box;
#define LIST_ROWS 12   /* a la vista; el resto, con la barra */

static HWND child(HWND h, const wchar_t *cls, const char *utf8, DWORD style, int id, int x, int y, int w, int hh) {
    wchar_t t[1200];
    if (!MultiByteToWideChar(CP_UTF8, 0, utf8, -1, t, 1200)) t[0] = 0;
    RECT r = { x, y, x + w, y + hh };
    MapDialogRect(h, &r);
    HWND c = CreateWindowExW(id == 1000 ? WS_EX_CLIENTEDGE : 0, cls, t, WS_CHILD | WS_VISIBLE | style, r.left, r.top,
                             r.right - r.left, r.bottom - r.top, h, (HMENU)(INT_PTR)id, NULL, NULL);
    SendMessageW(c, WM_SETFONT, (WPARAM)SendMessageW(h, WM_GETFONT, 0, 0), 0);
    return c;
}

static int box_height(int n) { return n ? (n < LIST_ROWS ? n : LIST_ROWS) * 8 + 4 : 13; }

static INT_PTR CALLBACK ask_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    ask_box *a = (ask_box *)GetWindowLongPtrW(h, DWLP_USER);
    wchar_t t[1200];
    switch (m) {
    case WM_INITDIALOG: {
        a = (ask_box *)l;
        SetWindowLongPtrW(h, DWLP_USER, l);
        const int hh = box_height(a->n);
        child(h, L"STATIC", a->label, SS_NOPREFIX, 0, 8, 8, 284, 18);
        if (a->n) {
            a->box = child(h, L"LISTBOX", "", WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, 1000, 8, 30, 284, hh);
            for (int i = 0; i < a->n; i++)
                if (MultiByteToWideChar(CP_UTF8, 0, a->row[i], -1, t, 1200)) SendMessageW(a->box, LB_ADDSTRING, 0, (LPARAM)t);
            SendMessageW(a->box, LB_SETCURSEL, 0, 0);
        } else {
            a->box = child(h, L"EDIT", a->text, WS_TABSTOP | ES_AUTOHSCROLL, 1000, 8, 30, 284, hh);
            SendMessageW(a->box, EM_SETLIMITTEXT, (WPARAM)a->limit, 0);
            SendMessageW(a->box, EM_SETSEL, 0, -1);
        }
        child(h, L"BUTTON", T(T_OK), WS_TABSTOP | BS_DEFPUSHBUTTON, IDOK, 178, 38 + hh, 54, 14);
        child(h, L"BUTTON", T(T_CANCEL), WS_TABSTOP, IDCANCEL, 238, 38 + hh, 54, 14);
        SetTimer(h, 1, 30, NULL);
        SetForegroundWindow(h);
        SetFocus(a->box);
        return FALSE;
    }
    case WM_TIMER: {   /* el mando, con los botones del juego: aquí el teclado no pasa por ellos */
        const uint32_t now = psp_window_buttons(), hit = now & ~a->held;
        a->held = now;
        if (hit & 0x0010) SendMessageW(a->box, WM_KEYDOWN, VK_UP, 0);
        if (hit & 0x0040) SendMessageW(a->box, WM_KEYDOWN, VK_DOWN, 0);
        if (hit & 0x2000) PostMessageW(h, WM_COMMAND, IDOK, 0);       /* ○ */
        if (hit & 0x4000) PostMessageW(h, WM_COMMAND, IDCANCEL, 0);   /* ✕ */
        return TRUE;
    }
    case WM_COMMAND:
        if (LOWORD(w) == IDOK || HIWORD(w) == LBN_DBLCLK) {
            if (a->n) a->result = (int)SendMessageW(a->box, LB_GETCURSEL, 0, 0);
            else {
                GetWindowTextW(a->box, t, 1200);
                a->result = WideCharToMultiByte(CP_UTF8, 0, t, -1, a->text, (int)a->cap, NULL, NULL) ? 0 : ASK_BACK;
            }
            EndDialog(h, 1);
        } else if (LOWORD(w) == IDCANCEL) {
            EndDialog(h, 1);
        }
        return TRUE;
    }
    return FALSE;
}

static int ask(const char *label, const char *const *row, int n, char *text, size_t cap, int limit) {
    struct { DLGTEMPLATE t; WORD menu, cls; WCHAR title[17]; WORD points; WCHAR font[9]; } box = {
        { DS_SETFONT | DS_CENTER | WS_POPUP | WS_CAPTION | WS_SYSMENU, 0, 0, 0, 0, 300, (short)(60 + box_height(n)) },
        0, 0, L"DivaExtendRecomp", 9, L"Segoe UI" };
    ask_box a = { label, row, n, text, cap, limit, ASK_BACK, NULL, ~0u };
    return DialogBoxIndirectParamW(GetModuleHandleW(NULL), &box.t, psp_window_handle(), ask_proc, (LPARAM)&a) == 1 ? a.result : ASK_NOTHING;
}

#elif defined(__ANDROID__)

static int ask(const char *label, const char *const *row, int n, char *text, size_t cap, int limit) {
    JNIEnv *e = SDL_GetAndroidJNIEnv();
    if (!e || (*e)->PushLocalFrame(e, 16) != 0) return ASK_NOTHING;
    int result = ASK_NOTHING;
    jobject app = SDL_GetAndroidActivity();
    jclass str = (*e)->FindClass(e, "java/lang/String");
    jmethodID m = (*e)->GetMethodID(e, (*e)->GetObjectClass(e, app), "preguntar",
                                    "(Ljava/lang/String;[Ljava/lang/String;Ljava/lang/String;I)Ljava/lang/String;");
    jobjectArray rows = m && n ? (*e)->NewObjectArray(e, n, str, NULL) : NULL;
    for (int i = 0; rows && i < n; i++) {
        jstring s = (*e)->NewStringUTF(e, row[i]);
        (*e)->SetObjectArrayElement(e, rows, i, s);
        (*e)->DeleteLocalRef(e, s);
    }
    if (m) {
        jstring r = (*e)->CallObjectMethod(e, app, m, (*e)->NewStringUTF(e, label), rows, n ? NULL : (*e)->NewStringUTF(e, text), (jint)limit);
        const char *c = r && !(*e)->ExceptionCheck(e) ? (*e)->GetStringUTFChars(e, r, NULL) : NULL;
        result = !c ? ASK_BACK : n ? atoi(c) : 0;
        if (c && !n) snprintf(text, cap, "%s", c);
        if (c) (*e)->ReleaseStringUTFChars(e, r, c);
    }
    (*e)->ExceptionClear(e);
    (*e)->PopLocalFrame(e, NULL);
    return result;
}

#else   /* Linux */

/* SDL no tiene cuadros para escribir: el de zenity (GNOME, SteamOS) o el de kdialog (KDE). */
static int ask_text(const char *label, char *text, size_t cap) {
    const char *const tool[2][8] = {
        { "zenity", "--entry", "--title=DivaExtendRecomp", "--text", label, "--entry-text", text, NULL },
        { "kdialog", "--title", "DivaExtendRecomp", "--inputbox", label, text, NULL },
    };
    for (int i = 0; i < 2; i++) {
        SDL_Process *p = SDL_CreateProcess(tool[i], true);
        if (!p) continue;   /* no está instalado */
        int code = 1;
        char *out = SDL_ReadProcess(p, NULL, &code);
        SDL_DestroyProcess(p);
        if (out && !code) snprintf(text, cap, "%.*s", (int)strcspn(out, "\r\n"), out);
        SDL_free(out);
        return code ? ASK_BACK : 0;
    }
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "DivaExtendRecomp", T(T_TOOL), NULL);
    return ASK_NOTHING;
}

/* SDL solo pone texto y botones: con más de dos filas van numeradas en el texto, de PAGE en PAGE. */
#define PAGE 6
static int ask(const char *label, const char *const *row, int n, char *text, size_t cap, int limit) {
    (void)limit;
    if (!n) return ask_text(label, text, cap);
    for (int from = 0;;) {
        char body[400 + PAGE * 320], number[PAGE][8];
        SDL_MessageBoxButtonData b[PAGE + 2];
        int len = snprintf(body, sizeof body, "%s%s", label, n > 2 ? "\n" : ""), nb = 0, hit = ASK_BACK;
        for (int i = from; i < n && i < from + PAGE; i++, nb++) {
            if (n > 2) len += snprintf(body + len, sizeof body - (size_t)len, "\n%d.  %s", i + 1, row[i]);
            snprintf(number[nb], sizeof number[nb], "%d", i + 1);
            /* Intro, el primero: sin ninguno, el cuadro X11 de SDL 3.4 se cae al pulsar Tab o una flecha. */
            b[nb] = (SDL_MessageBoxButtonData){ nb ? 0 : SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, i, n > 2 ? number[nb] : row[i] };
        }
        if (n > PAGE) b[nb++] = (SDL_MessageBoxButtonData){ 0, n, "..." };
        b[nb++] = (SDL_MessageBoxButtonData){ SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, ASK_BACK, T(T_CANCEL) };
        const SDL_MessageBoxData d = { SDL_MESSAGEBOX_INFORMATION | SDL_MESSAGEBOX_BUTTONS_LEFT_TO_RIGHT, NULL, "DivaExtendRecomp", body, nb, b, NULL };
        if (!SDL_ShowMessageBox(&d, &hit)) return ASK_NOTHING;
        if (hit != n) return hit;
        from = from + PAGE < n ? from + PAGE : 0;
    }
}

#endif

#ifndef DIALOGOS_TEST
static ULONGLONG now_ms(void) { return GetTickCount64(); }
#endif

/* ---- las letras ---------------------------------------------------------------------------- */

/* La fuente del juego no tiene estas letras: las traducciones las escriben con los kana de medio ancho, desde
 * ｦ y en el orden de lang/letras.txt. En japonés esos kana son kana, y las traducciones de fans los usan a su manera. */
static const uint16_t LETTER[] = u"áéíóúÁÉÍÓÚñÑüÜ¿¡àâêôãõçÀÂÊÔÃÕÇ";
#define FIRST_KANA 0xFF66

/* Lo escrito en el PC, para el juego: hasta `limit` letras, sin las que no caben en 16 bits (emojis). */
static void to_game(const char *utf8, uint16_t *out, int limit) {
    const uint8_t *s = (const uint8_t *)utf8;
    int n = 0;
    while (*s && n < limit) {
        const int more = *s >= 0xF0 ? 3 : *s >= 0xE0 ? 2 : *s >= 0xC0 ? 1 : 0;
        uint32_t c = more ? *s & (0x3Fu >> more) : *s;
        s++;
        for (int i = 0; i < more && (*s & 0xC0) == 0x80; i++) c = c << 6 | (*s++ & 0x3Fu);
        for (int i = 0; g_letters && LETTER[i]; i++)
            if (c == LETTER[i]) { c = FIRST_KANA + (uint32_t)i; break; }
        if (c >= 0x20 && c < 0x10000 && (c < 0xD800 || c > 0xDFFF)) out[n++] = (uint16_t)c;
    }
    out[n] = 0;
}

static void from_game(const uint16_t *s, char *out, size_t cap) {
    const uint32_t letters = g_letters ? sizeof LETTER / sizeof LETTER[0] - 1 : 0;
    size_t n = 0;
    for (; *s && n + 4 < cap; s++) {
        const uint32_t c = *s >= FIRST_KANA && *s < FIRST_KANA + letters ? LETTER[*s - FIRST_KANA] : *s;
        if (c < 0x80) out[n++] = (char)c;
        else if (c < 0x800) { out[n++] = (char)(0xC0 | c >> 6); out[n++] = (char)(0x80 | (c & 0x3F)); }
        else { out[n++] = (char)(0xE0 | c >> 12); out[n++] = (char)(0x80 | (c >> 6 & 0x3F)); out[n++] = (char)(0x80 | (c & 0x3F)); }
    }
    out[n] = 0;
}

/* ---- las ranuras de las ediciones ---------------------------------------------------------- */

/* El detalle que guarda el juego son la fecha, «Canción:…» y «Edición:…», una por línea y en su idioma
 * (con «：» en japonés): la fila lleva solo la canción, el nombre y la fecha. */
static void slot_row(const psp_save_slot *s, char *out, size_t cap) {
    char d[sizeof s->detail], *line[3] = { d, "", "" };
    int n = 1;
    snprintf(d, sizeof d, "%s", s->detail);
    for (char *p = d; (p = strpbrk(p, "\r\n")); ) {
        while (*p == '\r' || *p == '\n') *p++ = 0;
        if (n < 3) line[n++] = p;
    }
    for (int i = 1; i < n; i++) {
        char *c = strchr(line[i], ':'), *j = strstr(line[i], "：");
        if (j && (!c || j < c)) line[i] = j + strlen("：");
        else if (c) line[i] = c + 1;
        while (*line[i] == ' ') line[i]++;
    }
    char t[500];
    uint16_t w[sizeof t];
    snprintf(t, sizeof t, "%.200s%s%.200s%s%.40s", line[1], line[1][0] ? "  ·  " : "", line[2], line[2][0] ? "  ·  " : "", line[0]);
    to_game(t, w, (int)sizeof t - 1);   /* ida y vuelta: los kana pasan a sus letras */
    from_game(w, out, cap);
}

#define MOST_ROWS 100   /* el juego tiene 90 ranuras de edición */

static int choose(int purpose, const psp_save_slot *s, int count) {
    static char text[MOST_ROWS][300];
    const char *row[MOST_ROWS];
    int slot[MOST_ROWS], n = 0;
    /* Solo las ediciones: la partida (MAIN) se queda en su ranura, sin lista, y no se puede borrar aquí. */
    for (int i = 0; purpose == PSP_SAVE_CHOOSE_SAVE && !n && i < count; i++)
        if (!s[i].used && !strncmp(s[i].name, "EDIT", 4)) { slot[n] = i; row[n++] = T(T_NEW); }
    for (int i = 0; i < count && n < MOST_ROWS; i++)
        if (s[i].used && !strncmp(s[i].name, "EDIT", 4)) {
            slot_row(&s[i], text[n], sizeof text[n]);
            slot[n] = i; row[n] = text[n]; n++;
        }
    if (!n) return PSP_SAVE_CHOOSE_DEFAULT;
    for (;;) {
        const int k = ask(T(purpose), row, n, NULL, 0, 0);
        if (k == ASK_NOTHING)   /* sin preguntar no se pisa ni se borra nada */
            return purpose == PSP_SAVE_CHOOSE_LOAD ? PSP_SAVE_CHOOSE_DEFAULT : purpose == PSP_SAVE_CHOOSE_SAVE && !s[slot[0]].used ? slot[0] : -1;
        if (k < 0 || k >= n) return -1;
        if (purpose == PSP_SAVE_CHOOSE_LOAD || !s[slot[k]].used) return slot[k];
        char label[400];
        snprintf(label, sizeof label, "%s\n%s", T(purpose == PSP_SAVE_CHOOSE_SAVE ? T_REPLACE : T_SURE), row[k]);
        /* Un «Sí» con el cuadro recién abierto es el segundo toque de quien eligió la fila con dos: no cuenta. */
        const ULONGLONG t = now_ms();
        if (ask(label, (const char *const[]){ T(T_NO), T(T_YES) }, 2, NULL, 0, 0) == 1 && now_ms() - t >= 500) return slot[k];
    }
}

/* Lo pulsado en el cuadro no es para el juego: no ve ningún botón hasta que lleva un momento sin tocarse nada. */
static uint32_t until_released(uint32_t buttons) {
    static int quiet;
    quiet = buttons ? 0 : quiet + 1;
    if (quiet > 10) { quiet = 0; psp_ctrl_set_filter(NULL); }
    return 0;
}

static int choose_slot(int purpose, const psp_save_slot *s, int count, const char *new_title, const char *new_detail) {
    (void)new_title; (void)new_detail;
    const int r = choose(purpose, s, count);
    if (r != PSP_SAVE_CHOOSE_DEFAULT) psp_ctrl_set_filter(until_released);
    return r;
}

static int keyboard(const uint16_t *description, const uint16_t *initial, int limit, uint16_t *out) {
    char label[400], text[1024];
    from_game(description, label, sizeof label);
    from_game(initial, text, sizeof text);
    const int r = ask(label[0] ? label : T(T_TYPE), NULL, 0, text, sizeof text, limit);
    psp_ctrl_set_filter(until_released);
    if (r == 0) to_game(text, out, limit);
    return r == 0;
}

void dialogos_start(int lang, const char *eboot) {
    g_lang = lang;
    char p[1100];
    snprintf(p, sizeof p, "%s", eboot);
    for (char *c = p; *c; c++) if (*c == '\\') *c = '/';
    g_letters = strstr(p, "/lang/es-MX/") || strstr(p, "/lang/en/") || strstr(p, "/lang/pt-BR/");
    psp_savedata_set_chooser(choose_slot);
    psp_utility_set_osk_handler(keyboard);
}
