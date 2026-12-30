/* Las pantallas del sistema de la PSP que el juego abre y aquí no existen: la lista de ranuras de las
 * ediciones (guardar, cargar y borrar) y el teclado. */
#ifndef DIVAEX_DIALOGOS_H
#define DIVAEX_DIALOGOS_H

/* `lang`: 0 español, 1 portugués, 2 japonés, 3 inglés. `eboot`: el que se va a jugar, que dice qué traducción es. */
void dialogos_start(int lang, const char *eboot);

#endif
