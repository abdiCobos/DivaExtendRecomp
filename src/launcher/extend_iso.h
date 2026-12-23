/* Lo que comparten el launcher de Windows y la orden divaex de Linux al leer la ISO del usuario: las ISO
 * que se admiten, la comprobación del código de una ISO traducida y los registros de directorio ISO9660.
 * La ISO puede venir de fans, así que cada registro se valida aquí, una sola vez para los dos. C puro. */
#ifndef DIVAEX_EXTEND_ISO_H
#define DIVAEX_EXTEND_ISO_H

#include <stdint.h>

/* SHA1 de las ISO japonesas NPJH50465 v1.01 que se admiten: la de PSN y la copia del UMD
 * («…JPN_PSP-BAHAMUT.iso»), sobre la que se hacen los parches de fans. */
#define EXPECTED_SHA1 "1549099B9C2254088B87853B8554AFA840949D9F"
#define BAHAMUT_SHA1  "02DE8C0E2F637FDF155A8BD2AC657013AC49D486"
/* 1 si `hex` (mayúsculas o minúsculas) es una de las dos. */
int extend_known_sha1(const char *hex);

/* Una ISO traducida o modificada se prepara con ella si es este juego y su código es el japonés. Los
 * parches de fans (inglés v2.0 rev3, español 3.01) solo cambian 5 instrucciones: 4 direcciones de texto
 * y la de la canción 37 (SONG37_HOOK). Para comparar se ponen a cero con extend_code_mask y el SHA256
 * del resultado debe ser CODE_SHA256. */
#define CODE_SIZE   4078480u   /* .text desde 0x08804000; en el .elf reubicado empieza en 0x100 */
#define CODE_SHA256 "E8F033568DBEEE65CE4A181A6DF44A2017C199F94865E2BE72A381A90C546392"
void extend_code_mask(uint8_t *code);   /* code: CODE_SIZE bytes desde 0x08804000 */
/* La variante «60fps» del inglés v2.0 rev3 cambia además 0x08ADC91C (lw a0, 0x1F8(s0) -> li a0, 1): el
 * port tiene su propio modo de 60 FPS, así que se devuelve la japonesa. 1 si la cambió. */
int extend_undo_60fps(uint8_t *code);

/* Un registro del directorio ISO9660 de `size` bytes en d[pos].
 *   1: una entrada válida en *r; 0: «.», «..» o relleno, se salta; -1: registro roto o nombre que
 *   saldría de su carpeta (vacío, «.», «..», con «/», «\» o «:»): la ISO no se usa.
 * *next: dónde empieza el siguiente. */
typedef struct {
    uint32_t lba, size;
    int dir;
    char name[256];   /* sin el «;1» */
} iso_rec;
int iso_record(const uint8_t *d, uint32_t size, uint32_t pos, uint32_t *next, iso_rec *r);

#endif
