/* Boot defaults for cut functions: just enough for a headless run under the
 * fixed clock. gen_boot.py binds an import to gdlboot_<name> when no
 * lane in src/platform/xdk/ defines <name> (or gdl_<name> for Win32 names),
 * so each of these steps aside as soon as its lane lands. Signatures follow
 * the decorated names in docs/platform-api.md. */
#include "boot.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- files ---- */

/* The xapi lane maps Xbox paths (D:\ is GDL_DISC_DIR or GDL_DISC_IMAGE,
 * the rest GDL_USER_DIR) and owns CreateFileA and friends. */
FILE *gdl_fopen(const char *xbox_path, const char *mode);

/* stdio. The game's code reads FILE fields (sceRead tests _flag for EOF),
 * so it gets a FILE laid out like the Xbox C runtime's, with the host
 * stream behind it. _cnt stays 0, so getc-style macros call _filbuf. */
typedef struct XboxFile {
    char *ptr;
    int cnt;
    char *base;
    int flag;      /* 0x10 EOF, 0x20 error */
    int file, charbuf, bufsiz;
    char *tmpfname;
    FILE *host;
} XboxFile;

#define XF_EOF 0x10
#define XF_ERR 0x20

static void xf_sync(XboxFile *f)
{
    f->flag = (feof(f->host) ? XF_EOF : 0) | (ferror(f->host) ? XF_ERR : 0);
}

XboxFile *__cdecl gdlboot_fopen(const char *name, const char *mode)
{
    FILE *h = gdl_fopen(name, mode);
    XboxFile *f;
    gdl_boot_log("fopen %s (%s): %s", name, mode, h ? "ok" : "missing");
    if (!h)
        return NULL;
    f = calloc(1, sizeof *f);
    f->host = h;
    return f;
}

int __cdecl gdlboot_fclose(XboxFile *f)
{
    int r = fclose(f->host);
    free(f);
    return r;
}

size_t __cdecl gdlboot_fread(void *buf, size_t size, size_t n, XboxFile *f)
{
    size_t r = fread(buf, size, n, f->host);
    xf_sync(f);
    return r;
}

size_t __cdecl gdlboot_fwrite(const void *buf, size_t size, size_t n, XboxFile *f)
{
    size_t r = fwrite(buf, size, n, f->host);
    xf_sync(f);
    return r;
}

int __cdecl gdlboot_fseek(XboxFile *f, long off, int whence)
{
    int r = fseek(f->host, off, whence);
    xf_sync(f);
    return r;
}

long __cdecl gdlboot_ftell(XboxFile *f)
{
    return ftell(f->host);
}

int __cdecl gdlboot_fflush(XboxFile *f)
{
    return f ? fflush(f->host) : 0;
}

char *__cdecl gdlboot_fgets(char *buf, int n, XboxFile *f)
{
    char *r = fgets(buf, n, f->host);
    xf_sync(f);
    return r;
}

int __cdecl gdlboot_fgetc(XboxFile *f)
{
    int c = fgetc(f->host);
    xf_sync(f);
    return c;
}

int __cdecl gdlboot__filbuf(XboxFile *f)
{
    return gdlboot_fgetc(f);
}

int __cdecl gdlboot_feof(XboxFile *f)
{
    return feof(f->host);
}

int __cdecl gdlboot_fprintf(XboxFile *f, const char *fmt, ...)
{
    int r;
    va_list ap;
    va_start(ap, fmt);
    r = vfprintf(f->host, fmt, ap);
    va_end(ap);
    xf_sync(f);
    return r;
}

int __cdecl gdlboot_fputs(const char *s, XboxFile *f)
{
    return fputs(s, f->host);
}

int __cdecl gdlboot_fputc(int c, XboxFile *f)
{
    return fputc(c, f->host);
}

void __cdecl gdlboot_rewind(XboxFile *f)
{
    rewind(f->host);
    xf_sync(f);
}

/* ---- clock ---- */

/* The Xbox C runtime's time_t is 32 bits. */
long __cdecl gdlboot_time(long *t)
{
    /* A fixed start date, then game time. */
    long now = (long)(1004572800 + gdl_boot_us() / 1000000u);
    if (t)
        *t = now;
    return now;
}

BOOL WINAPI gdlboot_QueryPerformanceCounter(LARGE_INTEGER *c)
{
    c->QuadPart = (LONGLONG)gdl_boot_us();
    return TRUE;
}

BOOL WINAPI gdlboot_QueryPerformanceFrequency(LARGE_INTEGER *f)
{
    f->QuadPart = 1000000;
    return TRUE;
}

DWORD WINAPI gdlboot_GetTickCount(void)
{
    return (DWORD)(gdl_boot_us() / 1000u);
}

void WINAPI gdlboot_KeQuerySystemTime(LARGE_INTEGER *t)
{
    /* 100 ns units since 1601. */
    t->QuadPart = 126490464000000000LL + (LONGLONG)gdl_boot_us() * 10;
}

void WINAPI gdlboot_Sleep(DWORD ms)
{
    (void)ms;  /* time only moves by frames */
}

UINT WINAPI gdlboot_timeSetEvent(UINT delay, UINT resolution, void *proc, DWORD_PTR user, UINT flags)
{
    (void)resolution;
    gdl_boot_log("timeSetEvent %u ms%s", delay, flags & 1 ? " periodic" : "");
    return gdl_boot_add_timer(delay, (GdlTimeProc)proc, (uint32_t)user, flags);
}

/* ---- video and audio flags ---- */

DWORD WINAPI gdlboot_XGetVideoStandard(void)
{
    return 1;  /* NTSC-M */
}

DWORD WINAPI gdlboot_XGetVideoFlags(void)
{
    return 0;
}

DWORD WINAPI gdlboot_XGetAudioFlags(void)
{
    return 0;  /* stereo */
}

/* ---- Direct3D: a device that accepts everything ---- */

/* Headless: objects the game gets back are zeroed blocks it can read and
 * write; nothing draws. The gfx lane replaces all of this. */
static void *dummy_object(size_t size)
{
    return calloc(1, size < 64 ? 64 : size);
}

LONG WINAPI gdlboot_Direct3D_CreateDevice(UINT adapter, DWORD type, void *window, DWORD flags,
                                          void *params, void **device)
{
    (void)adapter; (void)type; (void)window; (void)flags; (void)params;
    *device = dummy_object(4096);
    gdl_boot_log("Direct3D_CreateDevice (headless)");
    return 0;
}

DWORD WINAPI gdlboot_D3DDevice_Swap(DWORD flags)
{
    (void)flags;
    gdl_boot_frame();
    return gdl_boot_frames();
}

LONG WINAPI gdlboot_D3DDevice_GetBackBuffer(INT index, DWORD type, void **surface)
{
    (void)index; (void)type;
    *surface = dummy_object(256);
    return 0;
}

LONG WINAPI gdlboot_D3DDevice_GetDepthStencilSurface(void **surface)
{
    *surface = dummy_object(256);
    return 0;
}

/* ---- DirectSound: objects that do nothing ---- */

LONG WINAPI gdlboot_DirectSoundCreate(void *guid, void **ds, void *outer)
{
    (void)guid; (void)outer;
    *ds = dummy_object(256);
    return 0;
}

LONG WINAPI gdlboot_IDirectSound_CreateSoundBuffer(void *ds, const void *desc, void **buf, void *outer)
{
    (void)ds; (void)desc; (void)outer;
    *buf = dummy_object(256);
    return 0;
}

/* Xbox D3D has one global device; the IDirect3D8 pointer is a token. */
void *WINAPI gdlboot_Direct3DCreate8(UINT sdk)
{
    (void)sdk;
    return (void *)1;
}

/* ---- pads: none attached (headless) ---- */

void WINAPI gdlboot_XInitDevices(DWORD count, const void *types)
{
    (void)count; (void)types;
}

DWORD WINAPI gdlboot_XGetDevices(const void *type)
{
    (void)type;
    return 0;
}

BOOL WINAPI gdlboot_XGetDeviceChanges(const void *type, DWORD *insertions, DWORD *removals)
{
    (void)type;
    *insertions = 0;
    *removals = 0;
    return FALSE;
}

/* ---- resources the game fills: memory only ---- */

/* An Xbox D3DResource starts Common, Data, Lock; textures add Format and
 * Size. The game may read those, so the block keeps that layout zeroed
 * and carries its pixels or vertices after it. */
typedef struct GlueResource {
    DWORD common, data, lock, format, size;
    DWORD width, height, pitch;
    BYTE *bits;
} GlueResource;

static GlueResource *glue_resource(DWORD width, DWORD height, DWORD bytes_per_pixel)
{
    GlueResource *r = calloc(1, sizeof *r);
    r->width = width ? width : 1;
    r->height = height ? height : 1;
    r->pitch = r->width * bytes_per_pixel;
    r->bits = calloc(1, (size_t)r->pitch * r->height);
    r->data = (DWORD)(uintptr_t)r->bits;
    return r;
}

LONG WINAPI gdlboot_D3DDevice_CreatePalette(DWORD size, void **palette)
{
    *palette = glue_resource(256u >> (size & 3), 1, 4);
    return 0;
}

LONG WINAPI gdlboot_D3DPalette_Lock(GlueResource *palette, DWORD **colors, DWORD flags)
{
    (void)flags;
    *colors = (DWORD *)palette->bits;
    return 0;
}

LONG WINAPI gdlboot_D3DDevice_CreateVertexBuffer(UINT length, DWORD usage, DWORD fvf, DWORD pool,
                                                void **vb)
{
    (void)usage; (void)fvf; (void)pool;
    *vb = glue_resource(length, 1, 1);
    return 0;
}

LONG WINAPI gdlboot_D3DVertexBuffer_Lock(GlueResource *vb, UINT offset, UINT size, BYTE **data,
                                        DWORD flags)
{
    (void)size; (void)flags;
    *data = vb->bits + offset;
    return 0;
}

LONG WINAPI gdlboot_D3DDevice_CreateTexture(UINT width, UINT height, UINT levels, DWORD usage,
                                           DWORD format, DWORD pool, void **texture)
{
    (void)levels; (void)usage; (void)format; (void)pool;
    *texture = glue_resource(width, height, 4);
    return 0;
}

LONG WINAPI gdlboot_D3DXCreateTexture(void *device, UINT width, UINT height, UINT levels,
                                      DWORD usage, DWORD format, DWORD pool, void **texture)
{
    (void)device;
    return gdlboot_D3DDevice_CreateTexture(width, height, levels, usage, format, pool, texture);
}

typedef struct { INT pitch; void *bits; } GlueLockedRect;

LONG WINAPI gdlboot_D3DTexture_LockRect(GlueResource *texture, UINT level, GlueLockedRect *locked,
                                       const RECT *rect, DWORD flags)
{
    (void)level; (void)rect; (void)flags;
    locked->pitch = (INT)texture->pitch;
    locked->bits = texture->bits;
    return 0;
}

LONG WINAPI gdlboot_D3DTexture_GetSurfaceLevel(GlueResource *texture, UINT level, void **surface)
{
    (void)level;
    *surface = texture;
    return 0;
}

/* ---- movies: skipped until a decoder is chosen (docs/architecture.md) ---- */

LONG WINAPI gdlboot_WmvCreateDecoder(const char *file, void *callback, DWORD flags, void *context,
                                     void **decoder)
{
    (void)callback; (void)flags; (void)context;
    *decoder = NULL;
    gdl_boot_log("movie %s skipped", file ? file : "?");
    return (LONG)0x80004005;  /* E_FAIL: the player gives up on the file */
}
