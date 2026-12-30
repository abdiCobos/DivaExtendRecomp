/* Arma un idioma incluido en el equipo del jugador: lo usan divaex (Linux) y la app de Android. En Windows lo hace
 * launcher.c, con rutas wchar_t y el texto de GDI. */
#ifndef DIVAEX_LANG_BUILD_H
#define DIVAEX_LANG_BUILD_H

#include <stddef.h>
#include <stdint.h>

/* Deja en `root`/game/lang/<code>/ el EBOOT japonés con las frases traducidas, el parche de Diva2ExData.cpk (la fuente
 * con las letras nuevas y las imágenes con su texto) y lang.ini, que acaba con la línea `id`. Las tablas y la fuente
 * salen de `res` + «lang/…» y «fonts/…»: una carpeta con su «/» final o, en Android, "" (van dentro de la APK). Lo que
 * falle deja lo que hubiera y no toca lang.ini. Devuelve 1 si quedaron las frases. */
int build_lang(const char *res, const char *root, const char *code, const char *id);

/* Lo que comparte con divaex.c. */
void say(const char *fmt, ...) __attribute__((format(printf, 1, 2)));   /* traducido (settings_text) y con su salto de línea */
void join(char *out, const char *a, const char *b);   /* a/b en out[PATH_MAX], que no puede ser a ni b */
void mkdirs(const char *path);
uint8_t *read_all(const char *p, size_t *n);          /* el archivo entero, terminado en cero; n (su tamaño) puede ser NULL */
int write_all(const char *p, const void *d, size_t n);

#endif
