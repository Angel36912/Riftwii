/* libarcuneusb - DISC_INTERFACE para libfat sobre el block device USB (arcune_usb). */
#include <ogc/disc_io.h>
#include "arcune_usb.h"
#include "arcune_disc.h"

static bool d_startup(void)      { return arcune_usb_init()   ? true : false; }
static bool d_isInserted(void)   { return arcune_usb_inited() ? true : false; }
static bool d_clearStatus(void)  { return true; }
static bool d_shutdown(void)     { return true; }

static bool d_readSectors(sec_t sector, sec_t numSectors, void *buffer) {
    return arcune_usb_read((u32)sector, (u32)numSectors, buffer) ? true : false;
}
static bool d_writeSectors(sec_t sector, sec_t numSectors, const void *buffer) {
    return arcune_usb_write((u32)sector, (u32)numSectors, buffer) ? true : false;
}

const DISC_INTERFACE __io_arcune_usb = {
    (('A'<<24) | ('R'<<16) | ('C'<<8) | 'U'),               /* ioType: 'ARCU' */
    FEATURE_MEDIUM_CANREAD | FEATURE_MEDIUM_CANWRITE,
    d_startup,
    d_isInserted,
    d_readSectors,
    d_writeSectors,
    d_clearStatus,
    d_shutdown,
};
