/* Opciones del port, leídas de <carpeta de datos>/settings.ini.
 * El launcher escribe este archivo; las variables DIVAEX_* lo anulan (pruebas). */
#ifndef DIVAEX_SETTINGS_H
#define DIVAEX_SETTINGS_H

#define DIVAEX_BUTTONS 12   /* = PSP_BIND_COUNT */

enum { DIVAEX_GL, DIVAEX_VULKAN, DIVAEX_D3D11, DIVAEX_SOFTWARE, DIVAEX_RENDERERS };

typedef struct {
    int renderer;      /* DIVAEX_GL (3.3, el normal), _VULKAN y _D3D11 (en pruebas; D3D11 solo en Windows) o _SOFTWARE (CPU) */
    int scale;         /* resolución interna: 1..8 veces la de la PSP */
    int window_mode;   /* 0 = ventana, 1 = sin bordes, 2 = pantalla completa */
    int smooth;        /* suavizado al escalar la imagen */
    int show_fps;      /* contador de FPS */
    int volume;        /* 0..100 */
    int vsync;         /* presentar al ritmo del monitor (sin cortes en pantalla completa) */
    int fps60;         /* 0 = 30 FPS, 1 = 60 (experimental), 2 = 60 y en las canciones los Hz del monitor */
    int tex_filter;    /* texturas: 0 como el juego, 1 suaves (lineal), 2 píxel nítido (no en software) */
    int aniso;         /* filtrado anisotrópico: 0 no, o 2, 4, 8, 16 (no en software) */
    int wide;          /* pantalla ancha (experimental): la imagen sigue la forma de la ventana (no en software) */
    int touch_opacity; /* botones táctiles de Android que no se tocan: 10..100 % */
    char lang[32];     /* idioma: "" = japonés original; si no, una carpeta de game\lang (lo usa el launcher) */
    /* Controles, en el orden de PSP_BIND_* (arriba, derecha, abajo, izquierda, cruz, círculo, cuadrado,
     * triángulo, L, R, START, SELECT): tecla virtual de Windows y botones del mando (bits con la
     * numeración de SDL3; 21 = gatillo izquierdo, 22 = derecho). 0 = ninguno. */
    int keys[DIVAEX_BUTTONS];
    unsigned pads[DIVAEX_BUTTONS];
    int background;    /* fondo del launcher: 0 portada (PIC1), -1 una pantalla de carga al azar, 1..32 esa pantalla */
} divaex_settings;

/* Los controles de siempre (teclado Z X A S, cruceta, L1/L2, R1/R2...). */
void settings_reset_controls(void);

extern divaex_settings g_settings;

/* Si no es NULL, traduce los avisos de stderr (lo pone divaex). El juego los deja en español en su registro. */
extern const char *(*settings_text)(const char *es);
/* El renderizador con ese nombre (gl, vulkan, d3d11, software); con otro, DIVAEX_GL. */
int settings_renderer(const char *name);
/* Lee el archivo (y lo crea con los valores por defecto si no existe). */
void settings_load(const char *data_dir);
/* Escribe g_settings en el archivo, con los comentarios. Lo usa el launcher. */
void settings_save(const char *data_dir);

#endif
