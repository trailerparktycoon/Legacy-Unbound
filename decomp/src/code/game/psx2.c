/* code\game\psx2.c: PS2 start-up (IRX module loading), kept on Xbox,
 * where the sce* calls are folded fakelib stubs. Whole retail file
 * (0x74510-0x747CE) and its .bss. load_irx_args is a static with register
 * arguments (dir in edx, fname in ebx). */
#include <stdio.h>
#include <string.h>
#include "shared/fakelib.h"

void AudioEndGame(void);
#define printf ((void (*)())AudioEndGame)

void FatalErrorf(char *fmt, ...);
void IOPstart(void);

extern int mtap_lib;
extern int *lbl_0012C2F4;           /* a pointer the start-up writes 0x83 through */

extern char lbl_001250B0[];         /* "cdrom" */
extern char lbl_001250B8[];         /* "%s%s;1" */
extern char lbl_001250C0[];         /* "%s%s" */
extern char lbl_001250C8[];         /* "IOPRP21.IMG" */
extern char lbl_001250D4[];         /* "Can't load module: %s (%d) (%s)\n" */
extern char lbl_001250F8[];         /* "IOPRP21.IMG" */
extern char lbl_00125104[];         /* "%s(%d)(%s)\n" */
extern char lbl_00125110[];         /* "IOPRP21.IMG" */
extern char lbl_0012511C[];         /* "cdrom0:\\" */
extern char lbl_00125128[];         /* "REBOOT IOP (%s%s)" */
extern char lbl_0012513C[];         /* "cdrom0:\\IOPRP21.IMG" */
extern char lbl_00125154[];         /* "IOPRP21.IMG" */
extern char lbl_00125160[];         /* "cdrom0:\\" */
extern char lbl_0012516C[];         /* "sceSifRebootIop %s%s Failed: %d" */
extern char lbl_0012518C[];         /* "mem2MB.irx" */
extern char lbl_00125198[];         /* "cdrom0:\\IRX\" */
extern char lbl_001251A8[];         /* "cdrom0:\\IOPRP21.IMG" */
extern char lbl_001251C0[];         /* "cdrom0:\\IRX\" */
extern char lbl_001251D0[];         /* "LOAD IRX (%s)" */
extern char lbl_001251E0[];         /* "sio2man.irx" */
extern char lbl_001251EC[];         /* "cdrom0:\\IRX\" */
extern char lbl_001251FC[];         /* "mtapman.irx" */
extern char lbl_00125208[];         /* "cdrom0:\\IRX\" */
extern char lbl_00125218[];         /* "mcman.irx" */
extern char lbl_00125224[];         /* "cdrom0:\\IRX\" */
extern char lbl_00125234[];         /* "mcserv.irx" */
extern char lbl_00125240[];         /* "cdrom0:\\IRX\" */
extern char lbl_00125250[];         /* "padman.irx" */
extern char lbl_0012525C[];         /* "cdrom0:\\IRX\" */
extern char lbl_0012526C[];         /* "libsd.irx" */
extern char lbl_00125278[];         /* "cdrom0:\\IRX\" */
extern char lbl_00125288[];         /* "dcs.irx" */
extern char lbl_00125290[];         /* "cdrom0:\\IRX\" */

static int dbg_test_2mb = 0;

void fed_upper(char *s)
{
    while (*s) {
        if (*s >= 'a' && *s <= 'z')
            *s -= 'a' - 'A';
        s++;
    }
}

static int load_irx_args(char *dir, char *fname, int fatal, int argc, char *argv)
{
    char tmp[0x80];
    int ret;
    int i;

    ret = memcmp(dir, lbl_001250B0, 5);
    if (ret == 0) {
        fed_upper(fname);
        sprintf(tmp, lbl_001250B8, dir, fname);
    } else {
        sprintf(tmp, lbl_001250C0, dir, fname);
    }
    for (i = 0; i < 100; i++) {
        ret = sceSifLoadModule(tmp, argc, argv);
        if (ret >= 0)
            break;
    }
    if (ret < 0) {
        printf(lbl_001250D4, tmp, ret, lbl_001250C8);
        if (fatal)
            FatalErrorf(lbl_00125104, tmp, ret, lbl_001250F8);
    }
    return ret >= 0;
}

void init_psx2(char *elf)
{
    char tbuf[0x40];
    int ret;

    sceSifInitRpc(0);
    sceCdInit(0);
    sceCdMmode(1);
    sprintf(tbuf, lbl_00125128, lbl_0012511C, lbl_00125110);
    while ((ret = sceSifRebootIop(lbl_0012513C)) == 0)
        ;
    if (ret < 0)
        FatalErrorf(lbl_0012516C, lbl_00125160, lbl_00125154, ret);
    while (!sceSifSyncIop())
        ;
    sceSifInitRpc(0);
    sceCdInit(0);
    sceCdMmode(1);
    sceFsReset();
    sceSifLoadFileReset();
    if (dbg_test_2mb) {
        load_irx_args(lbl_00125198, lbl_0012518C, 1, 0, 0);
        while (!sceSifRebootIop(lbl_001251A8))
            ;
        while (!sceSifSyncIop())
            ;
        sceSifInitRpc(0);
        sceCdInit(0);
        sceCdMmode(1);
        sceFsReset();
    }
    sceSifLoadFileReset();
    sprintf(tbuf, lbl_001251D0, lbl_001251C0);
    load_irx_args(lbl_001251EC, lbl_001251E0, 1, 0, 0);
    if (!load_irx_args(lbl_00125208, lbl_001251FC, 0, 0, 0))
        mtap_lib = -1;
    load_irx_args(lbl_00125224, lbl_00125218, 1, 0, 0);
    load_irx_args(lbl_00125240, lbl_00125234, 1, 0, 0);
    load_irx_args(lbl_0012525C, lbl_00125250, 1, 0, 0);
    load_irx_args(lbl_00125278, lbl_0012526C, 1, 0, 0);
    IOPstart();
    load_irx_args(lbl_00125290, lbl_00125288, 1, 0, 0);
    *lbl_0012C2F4 = 0x83;
}
