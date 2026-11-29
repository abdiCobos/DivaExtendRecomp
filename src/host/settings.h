/* Opciones del port, leídas de <carpeta de datos>/settings.ini.
 * El launcher escribe este archivo; las variables DIVAEX_* lo anulan (pruebas). */
#ifndef DIVAEX_SETTINGS_H
#define DIVAEX_SETTINGS_H

typedef struct {
    int software;      /* renderizador: 0 = OpenGL 3.3, 1 = software (CPU) */
    int scale;         /* resolución interna: 1..8 veces la de la PSP */
    int window_mode;   /* 0 = ventana, 1 = sin bordes, 2 = pantalla completa */
    int smooth;        /* suavizado al escalar la imagen */
    int show_fps;      /* contador de FPS */
    int volume;        /* 0..100 */
    int vsync;         /* presentar al ritmo del monitor (sin cortes en pantalla completa) */
    int fps60;         /* 60 FPS en vez de 30 (experimental; casi duplica el trabajo de la GPU) */
    char lang[32];     /* idioma: "" = japonés original; si no, una carpeta de game\lang (lo usa el launcher) */
} divaex_settings;

extern divaex_settings g_settings;

/* Lee el archivo (y lo crea con los valores por defecto si no existe). */
void settings_load(const char *data_dir);
/* Escribe g_settings en el archivo, con los comentarios. Lo usa el launcher. */
void settings_save(const char *data_dir);

#endif
