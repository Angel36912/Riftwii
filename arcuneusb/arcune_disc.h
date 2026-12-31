/* libarcuneusb - DISC_INTERFACE para libfat.
 *
 * Monta el HDD USB como volumen FAT con la libreria estandar libfat/newlib:
 *
 *     #include <fat.h>
 *     #include "arcune_disc.h"
 *
 *     fatMountSimple("usb", &__io_arcune_usb);     // su 'startup' llama a arcune_usb_init()
 *     FILE *f = fopen("usb:/GAMES/.../game.ciso", "rb");
 *     ...
 *     fatUnmount("usb");
 *
 * Lectura via opcode 0x22, escritura via 0x20 (lo maneja la capa de abajo).
 */
#ifndef ARCUNE_DISC_H
#define ARCUNE_DISC_H
#include <ogc/disc_io.h>
#ifdef __cplusplus
extern "C" {
#endif

extern const DISC_INTERFACE __io_arcune_usb;

#ifdef __cplusplus
}
#endif
#endif /* ARCUNE_DISC_H */
