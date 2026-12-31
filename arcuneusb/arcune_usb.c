/* libarcuneusb - implementacion del block device USB (msc) para vWii/HAI, fw parcheado ARCUNE.
 * Ver arcune_usb.h. Mecanismo validado en hardware (lectura de MBR/FAT/CISO, write 16KB).
 * Buffers en MEM2 via iosCreateHeap/iosAlloc (IOS/msc solo hace DMA a MEM2, NO a MEM1). */
#include <gccore.h>
#include <ogc/ipc.h>
#include <ogc/cache.h>
#include <string.h>
#include <unistd.h>
#include "arcune_usb.h"

#define MSC_PATH   "/dev/usb/msc"
#define SECSZ      512u
#define MAXSEC     32          /* trozo por BOT (16 KB, tamano probado fiable en hw;
                                * 64 sec/32KB en un BOT falla y envenena el estado msc).
                                * Transfers mayores (p.ej. la pagina de 64 sec de libfat)
                                * se parten en varios BOT de <=32. */

/* opcodes msc */
#define MSC_GET_VERSION     0
#define MSC_DEVICE_CHANGE   1
#define MSC_GET_DEVICE_INFO 3
#define MSC_ATTACH          4
#define MSC_ATTACH_FINISH   6
#define MSC_BOT_READ        0x22   /* up-front: DATA-IN pre-armado (lectura fiable) */
#define MSC_BOT_WRITE       0x20   /* serializado: DATA-OUT (el device espera) */

static s32  s_fd = -1;
static s32  s_hid = -1;
static int  s_inited = 0;
static int  s_step = 0;            /* diagnostico del ultimo paso de init */
static u8  *s_req = 0, *s_dc = 0, *s_inf = 0, *s_h = 0, *s_bounce = 0;

static ATTRIBUTE_ALIGN(32) ioctlv s_iov[2];
static volatile s32 s_res;
static volatile int s_done;
static s32 ios_cb(s32 result, void *usr) { (void)usr; s_res = result; s_done = 1; return 0; }

static int wait_done(int ms) {
    int steps = ms * 4;                 /* pasos de ~250 us */
    while (!s_done && steps-- > 0) usleep(250);
    return s_done;
}

int arcune_usb_inited(void) { return s_inited; }
int arcune_usb_diag(void)   { return s_step; }   /* 0=open fallo 1=alloc fallo 2=devchange TO 3=sin device 5=ok */

int arcune_usb_init(void) {
    if (s_inited) return 1;
    s_step = 0;
    s_fd = IOS_Open(MSC_PATH, 0);
    if (s_fd < 0) return 0;
    s_step = 1;

    if (s_hid < 0) s_hid = iosCreateHeap(0x9000);     /* heap MEM2 para todos los buffers */
    if (s_hid < 0) return 0;
    s_req    = (u8 *)iosAlloc(s_hid, 0x60);
    s_dc     = (u8 *)iosAlloc(s_hid, 0xc0);
    s_inf    = (u8 *)iosAlloc(s_hid, 0x60);
    s_h      = (u8 *)iosAlloc(s_hid, 0x20);
    s_bounce = (u8 *)iosAlloc(s_hid, MAXSEC * SECSZ);
    if (!s_req || !s_dc || !s_inf || !s_h || !s_bounce) return 0;
    s_step = 2;

    /* GET_VERSION (sondeo) */
    { u8 *v = (u8 *)iosAlloc(s_hid, 0x20);
      if (v) { memset(v, 0, 0x20); DCFlushRange(v, 0x20);
               IOS_Ioctl(s_fd, MSC_GET_VERSION, NULL, 0, v, 0x20); iosFree(s_hid, v); } }

    /* GET_DEVICE_CHANGE (async): lista de devices; el primero (8 bytes) es el handle */
    memset(s_dc, 0, 0xc0); DCFlushRange(s_dc, 0xc0);
    s_done = 0; s_res = -1;
    IOS_IoctlAsync(s_fd, MSC_DEVICE_CHANGE, NULL, 0, s_dc, 0xc0, ios_cb, NULL);
    if (!wait_done(2000)) return 0;       /* s_step queda en 2: devchange no completo */
    DCInvalidateRange(s_dc, 0xc0);
    s_step = 3;
    if (s_dc[0] == 0 && s_dc[1] == 0 && s_dc[2] == 0 && s_dc[3] == 0) return 0; /* sin device */

    /* ATTACH con el handle crudo (primeros 8 bytes) */
    memset(s_h, 0, 0x20); memcpy(s_h, s_dc, 8); DCFlushRange(s_h, 0x20);
    IOS_Ioctl(s_fd, MSC_ATTACH, s_h, 0x20, NULL, 0);
    IOS_Ioctl(s_fd, MSC_ATTACH_FINISH, NULL, 0, NULL, 0);

    /* GET_DEVICE_INFO con alt-setting 0 (handle[4]=0): fija endpoints bulk IN/OUT */
    memset(s_h, 0, 0x20); memcpy(s_h, s_dc, 8); s_h[4] = 0; DCFlushRange(s_h, 0x20);
    memset(s_inf, 0, 0x60); DCFlushRange(s_inf, 0x60);
    IOS_Ioctl(s_fd, MSC_GET_DEVICE_INFO, s_h, 0x20, s_inf, 0x60);

    s_inited = 1;
    s_step = 5;
    return 1;
}

/* un BOT de 'nsec' sectores sobre 'data' (MEM2). write=1 escribe (0x20), 0 lee (0x22). */
static int bot(u32 lba, int nsec, u8 *data, int write) {
    u32 dl = (u32)nsec * SECSZ;
    u8 *c = s_req + 0x20;

    memset(s_req, 0, 0x60);
    memcpy(s_req, s_dc, 4);
    s_req[4] = write ? 2 : 1;
    c[0]=0x55; c[1]=0x53; c[2]=0x42; c[3]=0x43;             /* "USBC" */
    c[4]=0x41; c[5]=0x52; c[6]=0x43; c[7]=0x55;             /* tag */
    c[8]=dl&0xff; c[9]=(dl>>8)&0xff; c[10]=(dl>>16)&0xff; c[11]=(dl>>24)&0xff;
    c[12]= write ? 0x00 : 0x80;
    c[13]=0; c[14]=10;
    c[15]= write ? 0x2A : 0x28;
    c[16]=0; c[17]=lba>>24; c[18]=lba>>16; c[19]=lba>>8; c[20]=lba;
    c[21]=0; c[22]=(nsec>>8)&0xff; c[23]=nsec&0xff; c[24]=0;
    DCFlushRange(s_req, 0x60);

    if (write) DCFlushRange(data, dl);
    else { memset(data, 0, dl); DCFlushRange(data, dl); }

    s_iov[0].data = s_req;  s_iov[0].len = 0x60;
    s_iov[1].data = data;   s_iov[1].len = dl;
    DCFlushRange((void *)s_iov, sizeof s_iov);

    s_done = 0; s_res = -1;
    {
        int opc = write ? MSC_BOT_WRITE : MSC_BOT_READ;
        int ci  = write ? 2 : 1;
        int co  = write ? 0 : 1;
        s32 q = IOS_IoctlvAsync(s_fd, opc, ci, co, s_iov, ios_cb, NULL);
        if (q < 0) return 0;
    }
    if (!wait_done(5000)) return 0;

    if (!write) DCInvalidateRange(data, dl);
    DCInvalidateRange(s_req, 0x60);
    {
        u8  st    = s_req[0x40 + 12];
        u32 resid = s_req[0x48] | (s_req[0x49]<<8) | (s_req[0x4a]<<16) | ((u32)s_req[0x4b]<<24);
        return (s_res >= 0 && st == 0 && resid == 0);
    }
}

int arcune_usb_read(u32 lba, u32 count, void *buf) {
    u8 *out = (u8 *)buf;
    if (!s_inited || !buf) return 0;
    while (count) {
        int n = (count > (u32)MAXSEC) ? MAXSEC : (int)count;
        if (!bot(lba, n, s_bounce, 0)) return 0;
        memcpy(out, s_bounce, (u32)n * SECSZ);
        lba += n; out += (u32)n * SECSZ; count -= n;
    }
    return 1;
}

int arcune_usb_write(u32 lba, u32 count, const void *buf) {
    const u8 *in = (const u8 *)buf;
    if (!s_inited || !buf) return 0;
    while (count) {
        int n = (count > (u32)MAXSEC) ? MAXSEC : (int)count;
        memcpy(s_bounce, in, (u32)n * SECSZ);
        if (!bot(lba, n, s_bounce, 1)) return 0;
        lba += n; in += (u32)n * SECSZ; count -= n;
    }
    return 1;
}
