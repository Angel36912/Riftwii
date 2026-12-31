/* libarcuneusb - block device USB mass-storage para vWii/HAI con fw parcheado ARCUNE.
 *
 * Expone el HDD USB como dispositivo de bloques de 512 bytes. Internamente:
 *   - LECTURA  por el opcode msc 0x22 (up-front, DATA-IN pre-armado) -> fiable, multi-bloque.
 *   - ESCRITURA por el opcode msc 0x20 (serializado, DATA-OUT) -> el device espera al host.
 * Esa division es la "regla de oro" y la maneja la lib: el usuario solo ve read/write.
 *
 * Requiere un fw.img parcheado (A+B+F+G, r590). Ver ../patches/PATCHES.md.
 * No es thread-safe (usa buffers estaticos); pensado para un loader de un solo hilo de I/O.
 */
#ifndef ARCUNE_USB_H
#define ARCUNE_USB_H
#include <gctypes.h>
#ifdef __cplusplus
extern "C" {
#endif

/* Abre /dev/usb/msc, engancha el device y fija endpoints. Devuelve 1 si ok, 0 si falla.
 * Idempotente: llamarla de nuevo tras exito devuelve 1 sin re-inicializar. */
int arcune_usb_init(void);

/* 1 si ya inicializado. */
int arcune_usb_inited(void);

/* Diagnostico: ultimo paso alcanzado por init.
 * 0=IOS_Open fallo  1=alloc MEM2 fallo  2=DEVICE_CHANGE timeout  3=sin device (dc=0)  5=ok */
int arcune_usb_diag(void);

/* Lee 'count' sectores de 512 bytes desde 'lba' a 'buf'. 1 ok, 0 fallo. */
int arcune_usb_read(u32 lba, u32 count, void *buf);

/* Escribe 'count' sectores de 512 bytes desde 'buf' a 'lba'. 1 ok, 0 fallo. */
int arcune_usb_write(u32 lba, u32 count, const void *buf);

#ifdef __cplusplus
}
#endif
#endif /* ARCUNE_USB_H */
