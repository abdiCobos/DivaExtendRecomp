/* Las ranuras y el teclado de dialogos.c, con un jugador de mentira: guardar nunca pisa una edición sin que
 * lo confirme, la partida no entra en la lista, y las letras van y vuelven como en lang/letras.txt.
 * Uso: test_dialogos <lang/letras.txt> */
#undef NDEBUG   /* las pruebas se compilan en Release */
#define DIALOGOS_TEST
#include "dialogos.c"
#include <assert.h>

static uint32_t (*g_filter)(uint32_t);
void psp_ctrl_set_filter(uint32_t (*f)(uint32_t)) { g_filter = f; }
void psp_savedata_set_chooser(psp_savedata_chooser_fn f) { (void)f; }
void psp_utility_set_osk_handler(psp_osk_fn f) { (void)f; }

static int g_answer[4], g_asked, g_rows;   /* lo que contesta el jugador, cuántas veces se le preguntó y las filas de la primera */
static char g_row[3][300];
static const char *g_typed;
static ULONGLONG g_ms, g_takes = 1000;   /* lo que tarda el jugador en contestar */
static ULONGLONG now_ms(void) { return g_ms; }
static int ask(const char *label, const char *const *row, int n, char *text, size_t cap, int limit) {
    assert(label[0] && (n || limit > 0));
    if (!g_asked) for (int i = g_rows = n; i-- > 0;) if (i < 3) snprintf(g_row[i], sizeof g_row[i], "%s", row[i]);
    if (!n && g_typed) snprintf(text, cap, "%s", g_typed);
    g_ms += g_takes;
    return g_answer[g_asked++];
}
static int play(int purpose, const psp_save_slot *s, int n, int first, int second) {
    g_asked = 0; g_answer[0] = first; g_answer[1] = second; g_answer[2] = g_answer[3] = ASK_BACK;
    return choose_slot(purpose, s, n, "", "");
}

int main(int argc, char **argv) {
    assert(argc == 2);
    enum { LOAD = PSP_SAVE_CHOOSE_LOAD, SAVE = PSP_SAVE_CHOOSE_SAVE, DEL = PSP_SAVE_CHOOSE_DELETE, DEFAULT = PSP_SAVE_CHOOSE_DEFAULT };
    static psp_save_slot s[4];
    for (int i = 0; i < 4; i++) snprintf(s[i].name, sizeof s[i].name, "EDIT%02d", i);
    s[1].used = s[2].used = 1;
    dialogos_start(0, "C:\\Juegos\\game\\lang\\es-MX\\eboot.reloc.elf");
    strcpy(s[1].detail, "2026/12/29 13:51:24\r\nCanciｩn:Ievan Polkka\r\nEdiciｩn: Canciｩn 1:2");
    strcpy(s[2].detail, "2026/12/29 13:51:24\r\n楽曲名：メルト\r\nエディット名：");

    /* guardar: la primera fila es una ranura libre, y sobre una usada solo si dice que sí */
    assert(play(SAVE, s, 4, 0, ASK_BACK) == 0 && g_asked == 1 && g_rows == 3);
    assert(!strcmp(g_row[1], "Ievan Polkka  ·  Canción 1:2  ·  2026/12/29 13:51:24"));
    assert(!strcmp(g_row[2], "メルト  ·  2026/12/29 13:51:24"));
    assert(play(SAVE, s, 4, 1, 1) == 1 && g_asked == 2);
    assert(play(SAVE, s, 4, 2, 0) == -1 && g_asked == 3);   /* «No»: vuelve a la lista */
    g_takes = 200;   /* un doble toque: el segundo cae en el «Sí», y no cuenta */
    assert(play(SAVE, s, 4, 1, 1) == -1 && g_asked == 3 && play(DEL, s, 4, 0, 1) == -1 && g_asked == 3);
    g_takes = 1000;
    assert(play(SAVE, s, 4, ASK_BACK, 0) == -1);
    assert(play(SAVE, s, 4, ASK_NOTHING, 0) == 0);          /* sin cuadro: la libre */
    assert(play(SAVE, s + 1, 2, ASK_NOTHING, 0) == -1);     /* sin cuadro ni ranura libre: no guarda */
    assert(play(LOAD, s, 4, 1, 0) == 2 && g_rows == 2 && g_asked == 1);
    assert(play(DEL, s, 4, 0, 1) == 1 && play(DEL, s, 4, 0, 0) == -1 && play(DEL, s, 4, ASK_NOTHING, 0) == -1);
    /* lo pulsado en el cuadro no llega al juego hasta soltarlo */
    assert(g_filter && g_filter(0x2000) == 0 && g_filter);
    for (int i = 0; i < 20 && g_filter; i++) assert(g_filter(0) == 0);
    assert(!g_filter);
    /* la partida: sin lista, como siempre; y no se ofrece borrarla */
    strcpy(s[3].name, "MAIN00");
    s[3].used = 1;
    assert(play(SAVE, s + 3, 1, 0, 0) == DEFAULT && play(LOAD, s + 3, 1, 0, 0) == DEFAULT && play(DEL, s + 3, 1, 0, 0) == DEFAULT && !g_asked);
    assert(!g_filter);

    /* el teclado: letras al kana que les toca, sin emojis, hasta el límite, y de vuelta */
    uint16_t out[64];
    char back[64];
    g_answer[0] = 0; g_asked = 0; g_typed = "ó😀\xED\xA0\xBD\xED\xB8\x80ñA楽b";   /* el emoji, también partido en dos, como en Java */
    assert(keyboard(u"", u"x", 4, out) == 1);
    assert(out[0] == 0xFF69 && out[1] == 0xFF70 && out[2] == 'A' && out[3] == 0x697D && !out[4]);
    from_game(out, back, sizeof back);
    assert(!strcmp(back, "óñA楽"));
    g_answer[0] = ASK_BACK; g_asked = 0;
    assert(keyboard(u"", u"x", 4, out) == 0);
    /* en japonés los kana son kana, y en una traducción de fans no son estas letras */
    for (int i = 0; i < 2; i++) {
        dialogos_start(2, i ? "/sdcard/DivaExtendRecomp/game/jp/eboot.elf" : "game/lang/Project_Diva_Extend__Spanish_v3/eboot.reloc.elf");
        from_game((const uint16_t[]){ 0xFF69, 0 }, back, sizeof back);
        to_game("ó", out, 8);
        assert(!strcmp(back, "ｩ") && out[0] == 0xF3);
    }

    /* la tabla de letras es la de lang/letras.txt */
    FILE *f = fopen(argv[1], "rb");
    assert(f);
    char line[256];
    int n = 0;
    dialogos_start(3, "/home/yo/game/lang/en/eboot.reloc.elf");
    while (fgets(line, sizeof line, f)) {
        unsigned byte;
        if (sscanf(line, "%2X ", &byte) != 1 || line[0] == '#') continue;
        line[strcspn(line, "\r\n")] = 0;
        to_game(line + 3, out, 8);
        assert(out[0] == 0xFF61 + (byte - 0xA1) && !out[1]);
        n++;
    }
    fclose(f);
    assert(n == (int)(sizeof LETTER / sizeof LETTER[0]) - 1);
    puts("dialogos: bien");
    return 0;
}
