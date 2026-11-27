// code\mb\pb_texture.cpp, continued: sFindAndRemoveVideoSpace to
// pbRemoveAllTextures, the whole rest of the object. Not a unit itself: the
// file statics take register arguments, so the units pb_texture.2.cpp to
// pb_texture.4.cpp each include this file, cc.py drops the functions outside
// their ranges and statics.txt exports the statics. Not matching yet:
// sFreeAllVideoSpace (its static data must be static, and pb_texture.4 owns
// the .bss), sXlatPalette, sXlatTexture, sSetTexture, pbLoadTex,
// pbLoadPalettes. sInsertVideoSpace and
// sGetCurrentTextureDim are inlined; sLockPaletteTLUT, sFormatTLUTTables and
// pbTextureFormatTextureCache are not in the image.
extern "C" {
#include "shared/gdl_static.h"
#include "mb/pb_modules.h"
}
#include "mb/pb_texture.h"

extern "C" void *memset(void *dst, int c, unsigned int n);
extern "C" void *memcpy(void *dst, const void *src, unsigned int n);
#pragma intrinsic(memset, memcpy)
extern "C" void *calloc(unsigned int num, unsigned int size);
extern "C" void *malloc(unsigned int size);
extern "C" void free(void *p);

extern "C" ROMTEX *MBGetRomTexture(unsigned int texidx);
extern "C" void FatalErrorf(const char *fmt, ...);
extern "C" void *GetMemBase(void);
/* folded fakelib stubs: sceGsSetDefLoadImage and sceGsExecLoadImage
 * (return 0) and FlushCache (empty) */
extern "C" int sceGsSetDefDrawEnv(...);
extern "C" void AudioEndGame(...);

/* D3D (XDK) entry points behind the inline C++ wrappers */
struct D3DPalette;
struct D3DTexture;
typedef struct _D3DLOCKED_RECT {
    int Pitch;
    void *pBits;
} D3DLOCKED_RECT;
extern "C" gdl_long32 __stdcall D3DDevice_CreatePalette(int Size, D3DPalette **ppPalette);
extern "C" void __stdcall D3DPalette_Lock(D3DPalette *pThis, unsigned int **ppColors, gdl_ulong32 Flags);
extern "C" void __stdcall D3DDevice_SetPalette(gdl_ulong32 Stage, D3DPalette *pPalette);
extern "C" void __stdcall D3DDevice_SetTexture(gdl_ulong32 Stage, void *pTexture);
extern "C" gdl_ulong32 __stdcall D3DResource_Release(void *pThis);
extern "C" void __stdcall D3DTexture_LockRect(D3DTexture *pThis, unsigned int Level,
                                              D3DLOCKED_RECT *pLockedRect, void *pRect,
                                              gdl_ulong32 Flags);
extern "C" gdl_long32 __stdcall D3DXCreateTexture(void *pDevice, unsigned int Width,
                                                  unsigned int Height, unsigned int MipLevels,
                                                  gdl_ulong32 Usage, int Format, int Pool,
                                                  D3DTexture **ppTexture);
extern "C" void __stdcall XGSwizzleRect(const void *pSource, int Pitch, void *pRect,
                                        void *pDest, unsigned int Width, unsigned int Height,
                                        void *pPoint, unsigned int BytesPerPixel);

struct PBGLOBAL_TEXTURE {
    char gs_load_image[0x60];          // 0x000 struct sceGsLoadImage
    char gs_load_clut[0x60];           // 0x060 struct sceGsLoadImage
    char gs_load_mipmaps[6][0x60];     // 0x0C0 struct sceGsLoadImage[6]
    char gs_tex_env[0x58];             // 0x300 struct PBTEXENV_PACKET
    ROMTEX *last_tex;                  // 0x358
    int mip_k;                         // 0x35C
    int mip_l;                         // 0x360
    int mip_minfilter;                 // 0x364
    int mip_magfilter;                 // 0x368
};
#ifndef PB_TEXTURE_BSS
extern "C" PBGLOBAL_TEXTURE pb_global_texture;
#endif

struct sceGsLoadImage { unsigned int data[0x18]; };

/* The file's globals and statics keep their lbl_ names (PDB names here). */
extern "C" int lbl_0012F974, lbl_0012F978;
#define sCurrentWidth lbl_0012F974
#define sCurrentHeight lbl_0012F978
extern "C" int lbl_0012F9B0[5], lbl_0012F9C4[5], lbl_0012F9D8[5], lbl_0012F9EC[5];
#define texfmt_direct lbl_0012F9B0     /* pbLoadTex's static texfmt (by psm) */
#define clutsz lbl_0012F9C4
#define clutfmt lbl_0012F9D8
#define texfmt_clut lbl_0012F9EC       /* pbLoadTex's static texfmt (by clut) */
extern "C" char lbl_0012F994[];        /* "Lightmaps > %dK, %d/%d: %s" */
#ifdef PB_TEXTURE_BSS
/* The object's .bss, in address order: the unit that defines
 * PB_TEXTURE_BSS owns it, and statics.txt exports its statics. */
extern "C" {
unsigned int lightmap_page_start = 0;
unsigned int tex_page_start[2] = {0};
unsigned int lbl_00150B9C = 0;
unsigned int tex_page_end[2] = {0};
unsigned __int64 lightmap_tex0_reg = 0;
int lbl_00150BB0 = 0;
__declspec(align(8)) PBGLOBAL_TEXTURE pb_global_texture = {0};
unsigned __int64 tex_page_addr = 0;
int lbl_00150F30 = 0;
unsigned int lightmap_page_addr = 0;
unsigned int lbl_00150F38 = 0;
GDL_STATIC sVideoSpaceNode_s *lbl_00150F3C[2] = {0};
unsigned int lbl_00150F44 = 0;
unsigned int lbl_00150F48 = 0;
GDL_STATIC sVideoSpaceNode_s *lbl_00150F4C[2] = {0};
unsigned int lbl_00150F54 = 0;
unsigned int vram_tex_start = 0;
unsigned int palette_page_end = 0;
char lbl_00150F60 = 0;
unsigned int vram_page_size = 0;
GDL_STATIC int lbl_00150F68[3][3] = {0};
unsigned int lightmap_page_end = 0;
GDL_STATIC char lbl_00150F90 = 0;
GDL_STATIC sVideoSpaceNode_s *lbl_00150F94 = 0;
unsigned int pb_default_tex_idx = 0;
GDL_STATIC int lbl_00150F9C = 0, lbl_00150FA0 = 0, lbl_00150FA4 = 0;
float k2PI_00150FA8 = 0;
GDL_STATIC unsigned int *lbl_00150FAC = 0;
}
#else
extern "C" int lbl_00150BB0;
extern "C" unsigned int lbl_00150B9C;
extern "C" int lbl_00150F30;
extern "C" unsigned int lbl_00150F38, lbl_00150F44, lbl_00150F48, lbl_00150F54;
extern "C" sVideoSpaceNode_s *lbl_00150F3C[2], *lbl_00150F4C[2];
extern "C" char lbl_00150F60;
extern "C" int lbl_00150F68[3][3];
extern "C" char lbl_00150F90;
extern "C" sVideoSpaceNode_s *lbl_00150F94;
extern "C" int lbl_00150F9C, lbl_00150FA0, lbl_00150FA4;
extern "C" unsigned int *lbl_00150FAC;
#endif
#define pbTexNumPalettes lbl_00150BB0
#define palette_page_start lbl_00150B9C
#define pbTexNumTextures lbl_00150F30
#define palette_alpha8_addr lbl_00150F38
#define palette_alpha4_addr lbl_00150F44
#define palette_color8_addr lbl_00150F48
#define palette_color4_addr lbl_00150F54
#define CurTextureVideoSpace lbl_00150F3C
#define CurPaletteVideoSpace lbl_00150F4C
#define Use32BitTex lbl_00150F60
#define sTextureCacheEntries lbl_00150F68
#define sUse32BitTex lbl_00150F90
#define sVideoSpaceBase lbl_00150F94
#define sNum16EntryPalettes lbl_00150F9C
#define sNum256EntryPalettes lbl_00150FA0
#define loading_lightmaps lbl_00150FA4
#define XlatedTexture lbl_00150FAC
extern "C" char g_3dhal[];             /* g3ddx8hal (shell3d/g3d.h) */
#define g_pd3dDevice (*(void **)(g_3dhal + 0x2bc)) /* g_3dhal.m_pd3dDevice */
extern "C" int lbl_00BA6E20[], lbl_00BA6E80;
extern "C" int tex_load_page;

extern "C" int pbLoadTex(unsigned int texidx);
void pbDeleteModelTextures(int model);
void sXlatModelTextures(int model);

GDL_STATIC sVideoSpaceNode_s *sFindAndRemoveVideoSpace(sVideoSpaceNode_s *Node)
{
    sVideoSpaceNode_s **prev = &sVideoSpaceBase;
    sVideoSpaceNode_s *n;

    for (n = sVideoSpaceBase; n; n = *prev) {
        if (n->TexIndex == Node->TexIndex && n->DataType == Node->DataType) {
            *prev = n->Next;
            return n;
        }
        prev = &n->Next;
    }
    return 0;
}

static void sInsertVideoSpace(sVideoSpaceNode_s *Node)
{
    Node->Next = sVideoSpaceBase;
    sVideoSpaceBase = Node;
}

GDL_STATIC sVideoSpaceNode_s *sFindPaletteVideoSpace(unsigned int TexIndex)
{
    sVideoSpaceNode_s *n;

    for (n = sVideoSpaceBase; n; n = n->Next) {
        if (n->DataType == sDataTypePalette && TexIndex == n->TexIndex)
            return n;
    }
    return 0;
}

static void sGetCurrentTextureDim(int *Width, int *Height)
{
    *Width = sCurrentWidth;
    *Height = sCurrentHeight;
}

extern "C" void pbResetTexture(void)
{
    PBGLOBAL *g = pbg;

    if (g->texture_p == 0)
        g->texture_p = &pb_global_texture;
    g->texture_p->last_tex = (ROMTEX *)-1;
}

extern "C" void pbInitTexture(void)
{
    PBGLOBAL *g = pbg;

    g->texture_p = &pb_global_texture;
    pb_global_texture.last_tex = (ROMTEX *)-1;
    g->texture_p->mip_k = 0;
    g->texture_p->mip_l = 0;
    g->texture_p->mip_minfilter = 5;
    g->texture_p->mip_magfilter = 1;
}

extern "C" void pbGetCurrentTextureDim(int *Width, int *Height)
{
    sGetCurrentTextureDim(Width, Height);
}

extern "C" void pbSetupTexture(int model)
{
    PBMODELINFO *info = &pbg->model_p->info[model];
    MODELHEADER *header = info->header;
#if GDL_PTR32
    uintptr_t base;
#endif
    unsigned int i;
    ROMTEX *rt;

    if (info->unready > 7)
        return;
#if GDL_PTR32
    base = (uintptr_t)header->tex_start;
#endif
    for (i = 0; i < header->romtex_cnt; i++) {
        rt = &header->romtexs[i];
        rt->TexDef = 0;
        if (rt->Width >= 1 && rt->Height >= 1 && !(rt->Flags & 0x100)) {
#if GDL_PTR32
            rt->TexBase = (unsigned int *)((uintptr_t)rt->TexBase + base);
#endif
            /* Elsewhere TexBase stays an offset from tex_start (pbLoadTex). */
        } else {
            rt->Flags |= 0x100;
            rt->TexBase = 0;
        }
    }
    sXlatModelTextures(model);
}

GDL_STATIC sVideoSpaceNode_s *sAllocateVideoSpace(sVideoSpaceNode_s *Node)
{
    sVideoSpaceNode_s *New = sFindAndRemoveVideoSpace(Node);

    if (!New) {
        New = (sVideoSpaceNode_s *)calloc(1, sizeof(sVideoSpaceNode_s));
        New->Format = Node->Format;
        if (Node->DataType == sDataTypePalette)
            pbTexNumPalettes++;
        else
            pbTexNumTextures++;
    }
    memcpy(New, Node, 5 * sizeof(int));
    sInsertVideoSpace(New);
    return New;
}

GDL_STATIC void sFreeVideoSpaceData(sVideoSpaceNode_s *Node, char NukeData)
{
    int i;

    if (!Node->Ptr)
        return;
    if (Node->DataType == sDataTypePalette) {
        for (i = 0; i < 2; i++) {
            if (CurPaletteVideoSpace[i] == Node) {
                D3DDevice_SetPalette(i, 0);
                CurPaletteVideoSpace[i] = 0;
            }
        }
        D3DResource_Release(Node->Ptr);
        pbTexNumPalettes--;
    } else {
        for (i = 0; i < 2; i++) {
            if (CurTextureVideoSpace[i] == Node) {
                D3DDevice_SetTexture(i, 0);
                CurTextureVideoSpace[i] = 0;
            }
        }
        D3DResource_Release(Node->Ptr);
        pbTexNumTextures--;
    }
    Node->Ptr = 0;
}

GDL_STATIC void sFreeVideoSpace(unsigned int TexIndex, sDataType DataType)
{
    sVideoSpaceNode_s **prev = &sVideoSpaceBase;
    sVideoSpaceNode_s *n;

    while ((n = *prev) != 0) {
        if (n->TexIndex == TexIndex && n->DataType == DataType) {
            *prev = n->Next;
            sFreeVideoSpaceData(n, 1);
            free(n);
        } else {
            prev = &n->Next;
        }
    }
}

static void sFreeAllVideoSpace(void)
{
    sVideoSpaceNode_s *n;

    while (sVideoSpaceBase) {
        n = sVideoSpaceBase;
        sVideoSpaceBase = n->Next;
        sFreeVideoSpaceData(n, 1);
        free(n);
    }
}

/* PS2 CLUT order: bits 3 and 4 of the index swap */
static unsigned int sClutIndex(unsigned int i)
{
    unsigned int e = i & 0x1f;
    unsigned int t = e >> 3;

    return (((i >> 5) * 2 + (t & 1)) * 2 + (t >> 1)) * 8 + (e & 7);
}
#define C5U(x) (((x) & 0x1f) * 255 / 31)
#define C5S(x) ((int)((x) & 0x1f) * 255 / 31)
#define PACK(a, r, g, b) (((((((a) << 8) + (r)) << 8) + (g)) << 8) + (b))
#define X16U(s) PACK(0 - ((s) >> 15), C5U(s), C5U((s) >> 5), C5U((s) >> 10))
#define X16S(s) PACK(0 - ((s) >> 15), C5S(s), C5S((s) >> 5), C5S((s) >> 10))
#define X32(s) ((((((s) >> 24) * 255 >> 7) * 256 + ((s) & 0xff)) * 256 + ((unsigned char *)&(s))[1]) * 256 + ((unsigned char *)&(s))[2])

static void sXlatPalette(uintptr_t Palette, int TexFormat, int PaletteMode,
                         sVideoSpaceNode_s *Node)
{
    D3DPalette *NewPalette;
    int NumEntries;
    unsigned int *Dest;
    unsigned int *d;
    int Size;

    NumEntries = 256;
    if (TexFormat == 0x14)
        NumEntries = 16;
    if (Node->Ptr)
        return;
    Size = 0;
    if (NumEntries <= 32)
        Size = 3;
    if (D3DDevice_CreatePalette(Size, &NewPalette))
        return;
    Node->Ptr = NewPalette;
    D3DPalette_Lock(NewPalette, &Dest, 0);
    if (NewPalette) {
        d = Dest;
        if (Node->Format == 2) {
            if (PaletteMode != 1 && NumEntries != 16) {
                for (int i = 0; i < 256; i++) {
                    unsigned int Source = ((unsigned short *)Palette)[sClutIndex(i)];
                    *d++ = X16U(Source);
                }
            } else {
                for (int i = 0; i < NumEntries; i++) {
                    unsigned int Source = *(unsigned short *)Palette;
                    *d++ = X16U(Source);
                    Palette += 2;
                }
            }
        } else {
            if (PaletteMode != 1 && NumEntries != 16) {
                for (int i = 0; i < 256; i++) {
                    unsigned int Source = ((unsigned int *)Palette)[sClutIndex(i)];
                    *d++ = X32(Source);
                }
            } else {
                for (int i = 0; i < NumEntries; i++) {
                    unsigned int Source = *(unsigned int *)Palette;
                    *d++ = X32(Source);
                    Palette += 4;
                }
            }
        }
        if (NumEntries == 16)
            sNum16EntryPalettes++;
        else
            sNum256EntryPalettes++;
        Node->Format = 2;
    } else {
        if (Node->Format == 2) {
            if (PaletteMode != 1 && NumEntries != 16) {
                for (int i = 0; i < 256; i++) {
                    unsigned short Source = ((unsigned short *)Palette)[sClutIndex(i)];
                    *Dest++ = X16S(Source);
                }
            } else {
                for (int i = 0; i < NumEntries; i++) {
                    unsigned short Source = *(unsigned short *)Palette;
                    *Dest++ = X16S(Source);
                    Palette += 2;
                }
            }
        } else {
            if (PaletteMode != 1 && NumEntries != 16) {
                for (int i = 0; i < 256; i++) {
                    unsigned int Source = ((unsigned int *)Palette)[sClutIndex(i)];
                    *Dest++ = X32(Source);
                }
            } else {
                for (int i = 0; i < NumEntries; i++) {
                    unsigned int Source = *(unsigned int *)Palette;
                    *Dest++ = X32(Source);
                    Palette += 4;
                }
            }
        }
        Node->Format = 0;
    }
}

static void sXlatTexture(uintptr_t Texture, sVideoSpaceNode_s *TextureNode,
                         sVideoSpaceNode_s *PaletteNode)
{
    unsigned int PixelMask;
    D3DTexture *NewTexture;
    const void *TexToSwizzle;
    unsigned int InBitsPerPixel;
    unsigned int OutBitsPerPixel;
    char Use16Bit;
    unsigned int DestSize;
    unsigned int *SrcPtr;
    unsigned int Src;
    D3DLOCKED_RECT LockRect;
    char UsePalette;
    unsigned int PixelsPer32;
    char CanUsePalette;
    unsigned int *Palette;
    unsigned int i;
    int Width = TextureNode->Width;
    int Height = TextureNode->Height;

    DestSize = Width * Height;
    PixelMask = 0;
    switch (TextureNode->Format) {
    case 0: InBitsPerPixel = 32; break;
    case 1: InBitsPerPixel = 24; break;
    case 2: InBitsPerPixel = 16; break;
    case 0x13: InBitsPerPixel = 8; break;
    case 0x14: InBitsPerPixel = 4; break;
    case 0x1b: InBitsPerPixel = 8; break;
    }
    if (PaletteNode && PaletteNode->Format == 2)
        CanUsePalette = 1;
    else
        CanUsePalette = 0;
    if (CanUsePalette && Width >= 8 && Height >= 8 && InBitsPerPixel <= 8)
        UsePalette = 1;
    else
        UsePalette = 0;
    if (TextureNode->Ptr)
        return;
    PixelsPer32 = 32 / InBitsPerPixel;
    for (i = 0; i < InBitsPerPixel; i++)
        PixelMask = PixelMask * 2 | 1;
    if (InBitsPerPixel <= 8 && (!PaletteNode || !PaletteNode->Ptr))
        return;
    Use16Bit = InBitsPerPixel == 16;
    OutBitsPerPixel = UsePalette ? 8 : Use16Bit ? 16 : 32;
    if (D3DXCreateTexture(g_pd3dDevice, Width, Height, 1, 0,
                          UsePalette ? 0xb : Use16Bit ? 2 : 6, 0, &NewTexture))
        return;
    if (!XlatedTexture) {
        XlatedTexture = (unsigned int *)malloc(0x40000);
        if (!XlatedTexture) {
            D3DResource_Release(NewTexture);
            return;
        }
    }
    if (InBitsPerPixel <= 8 && !UsePalette) {
        if (CanUsePalette) {
            D3DPalette_Lock((D3DPalette *)PaletteNode->Ptr, &Palette, 0);
        } else {
            Palette = (unsigned int *)PaletteNode->Ptr;
        }
        SrcPtr = (unsigned int *)Texture;
        Src = Texture;
        for (i = 0; i < DestSize; i++) {
            if (!(i & (PixelsPer32 - 1)))
                Src = *SrcPtr++;
            XlatedTexture[i] = Palette[(Src >> ((i & (PixelsPer32 - 1)) * InBitsPerPixel)) & PixelMask];
        }
        TextureNode->Format = 0;
    } else if (InBitsPerPixel == 16) {
        SrcPtr = (unsigned int *)Texture;
        Src = Texture;
        for (i = 0; i < DestSize; i++) {
            unsigned int Source;
            if (!(i & (PixelsPer32 - 1)))
                Src = *SrcPtr++;
            Source = (Src >> ((i & (PixelsPer32 - 1)) * 16)) & PixelMask;
            XlatedTexture[i] = X16U(Source);
        }
        TextureNode->Format = 0;
    } else if (InBitsPerPixel == 32) {
        SrcPtr = (unsigned int *)Texture;
        Src = Texture;
        for (i = 0; i < DestSize; i++) {
            if (!(i & (PixelsPer32 - 1)))
                Src = *SrcPtr++;
            XlatedTexture[i] = X32(Src);
        }
        TextureNode->Format = 0;
    }
    TexToSwizzle = XlatedTexture;
    if (UsePalette) {
        if (InBitsPerPixel == 4) {
            SrcPtr = (unsigned int *)Texture;
            for (i = 0; i < DestSize; i++) {
                if (!(i & (PixelsPer32 - 1)))
                    Src = *SrcPtr++;
                ((unsigned char *)XlatedTexture)[i] =
                    (unsigned char)((Src >> ((i & (PixelsPer32 - 1)) * 4)) & PixelMask);
            }
            TextureNode->Format = 0x13;
        } else {
            TexToSwizzle = (const void *)Texture;
        }
    } else if (Use16Bit) {
        for (i = 0; i < DestSize; i++) {
            unsigned int c = XlatedTexture[i];
            unsigned int a = ((c >> 24) + 0x40) >> 7;
            if (a >= 1)
                a = 1;
            ((unsigned short *)XlatedTexture)[i] = (unsigned short)(
                (a << 15) + (((c >> 19) & 0x1f) << 10) + (((c >> 11) & 0x1f) << 5) +
                ((c >> 3) & 0x1f));
        }
        TextureNode->Format = 2;
    }
    D3DTexture_LockRect(NewTexture, 0, &LockRect, 0, 0);
    XGSwizzleRect(TexToSwizzle, 0, 0, LockRect.pBits, TextureNode->Width, TextureNode->Height,
                  0, OutBitsPerPixel >> 3);
    TextureNode->Ptr = NewTexture;
}

static void sSetTexture(unsigned int TexIndex, unsigned char Stage)
{
    sVideoSpaceNode_s *PaletteVideoSpace;
    sVideoSpaceNode_s *TextureVideoSpace;
    ROMTEX *rt = MBGetRomTexture(TexIndex);

    TextureVideoSpace = (sVideoSpaceNode_s *)rt->TexDef + 1;
    if (TextureVideoSpace && TextureVideoSpace->Ptr) {
        if (TextureVideoSpace->PalIndex != -1) {
            if (TextureVideoSpace->PalIndex == TextureVideoSpace->TexIndex)
                PaletteVideoSpace = (sVideoSpaceNode_s *)rt->TexDef;
            else
                PaletteVideoSpace = sFindPaletteVideoSpace(TextureVideoSpace->PalIndex);
            sXlatPalette(0, TextureVideoSpace->Format, 1, PaletteVideoSpace);
            sXlatTexture(0, TextureVideoSpace, PaletteVideoSpace);
        }
        if (TextureVideoSpace->PalIndex != -1) {
            D3DDevice_SetPalette(Stage, (D3DPalette *)PaletteVideoSpace->Ptr);
            CurPaletteVideoSpace[Stage] = PaletteVideoSpace;
        }
        D3DDevice_SetTexture(Stage, TextureVideoSpace->Ptr);
        CurTextureVideoSpace[Stage] = TextureVideoSpace;
        sCurrentWidth = TextureVideoSpace->Width;
        sCurrentHeight = TextureVideoSpace->Height;
    }
}

void pbSetTexture(unsigned int texidx, unsigned char Stage)
{
    sSetTexture(texidx, Stage);
}

extern "C" int pbLoadTex(unsigned int texidx)
{
    uintptr_t image_base;
    sVideoSpaceNode_s *PaletteVideoSpace;
    int width;
    int height;
    int texformat;
    sVideoSpaceNode_s VideoSpaceNode;
    sVideoSpaceNode_s *TextureVideoSpace;
    PBGLOBAL *g = pbg;
    unsigned int model = texidx >> 16;
    unsigned int index = texidx & 0xffff;
    unsigned char *bits;
    ROMTEX *rt;
    int psm, cpsm;

    sUse32BitTex = Use32BitTex;
    PaletteVideoSpace = 0;
    Use32BitTex = 0;
    rt = MBGetRomTexture(texidx);
    if (g->model_p->info[model].unready || (rt->Flags & 0x100)) {
        index = 0;
        texidx = 0;
        model = 0;
        rt = MBGetRomTexture(0);
    }
    bits = &g->model_p->info[model].header->texbits[index];
    if (*bits & (1 << tex_load_page))
        return 1;
    if (!loading_lightmaps)
        *bits |= 1 << tex_load_page;
    width = rt->Width;
    height = rt->Height;
#if GDL_PTR32
    image_base = (uintptr_t)rt->TexBase;
#else
    image_base = (uintptr_t)g->model_p->info[model].header->tex_start + rt->TexBase;
#endif
    psm = rt->Format & 7;
    cpsm = rt->Format >> 4;
    if (cpsm & 8) {
        if (cpsm == 8) {
            texformat = 0x13;
            PaletteVideoSpace = sFindPaletteVideoSpace(0xffff0001);
        } else {
            texformat = 0x14;
            PaletteVideoSpace = sFindPaletteVideoSpace(0xffff0000);
        }
        sXlatPalette(0, texformat, 1, PaletteVideoSpace);
    } else if (cpsm > 0) {
        texformat = texfmt_clut[cpsm];
        memset(&VideoSpaceNode, 0, sizeof(VideoSpaceNode));
        VideoSpaceNode.TexIndex = texidx;
        VideoSpaceNode.Format = clutfmt[cpsm];
        VideoSpaceNode.DataType = sDataTypePalette;
        PaletteVideoSpace = (sVideoSpaceNode_s *)rt->TexDef;
        memcpy(PaletteVideoSpace, &VideoSpaceNode, 5 * sizeof(int));
        if (!PaletteVideoSpace->Ptr)
            PaletteVideoSpace->Format = VideoSpaceNode.Format;
        sXlatPalette(image_base, texformat, 0, PaletteVideoSpace);
        image_base += clutsz[cpsm];
    } else {
        texformat = texfmt_direct[psm];
    }
    memset(&VideoSpaceNode, 0, sizeof(VideoSpaceNode));
    VideoSpaceNode.PalIndex = -1;
    if (PaletteVideoSpace)
        VideoSpaceNode.PalIndex = PaletteVideoSpace->TexIndex;
    VideoSpaceNode.Width = width;
    VideoSpaceNode.Height = height;
    VideoSpaceNode.TexIndex = texidx;
    VideoSpaceNode.DataType = sDataTypeTexture;
    VideoSpaceNode.Format = texformat;
    TextureVideoSpace = (sVideoSpaceNode_s *)rt->TexDef + 1;
    memcpy(TextureVideoSpace, &VideoSpaceNode, 5 * sizeof(int));
    if (!TextureVideoSpace->Ptr)
        TextureVideoSpace->Format = texformat;
    sXlatTexture(image_base, TextureVideoSpace, PaletteVideoSpace);
    return 1;
}

#define PALA(v) (((v) << 24) | 0xffffff)
#define PALC(v) ((0x80 << 24) | ((v) << 16) | ((v) << 8) | (v))

extern "C" void pbLoadPalettes(void)
{
    sVideoSpaceNode_s VideoSpaceNode;
    sceGsLoadImage palimage;
    unsigned int *pal = (unsigned int *)GetMemBase();
    int i, p;

    for (i = 0; i < 256; i++) {
        p = sClutIndex(i);
        pal[(p >> 4) * 32 + (p & 15)] = PALA(i);
        pal[(p >> 4) * 32 + 16 + (p & 15)] = PALC(i);
    }
    for (i = 0; i < 16; i++) {
        pal[0x200 + (i >> 3) * 32 + (i & 7)] = PALA(i * 8);
        pal[0x200 + (i >> 3) * 32 + 8 + (i & 7)] = PALC(i * 16);
    }
    pal[0x263] = 0x7fffffff;
    pal[0x267] = 0x80ffffff;
    sceGsSetDefDrawEnv(&palimage, (short)palette_page_start, 1, 0, 0, 0, 0x20, 0x20);
    AudioEndGame(0);
    sceGsSetDefDrawEnv(&palimage, pal);
    palette_alpha8_addr = palette_page_start;
    palette_color8_addr = palette_page_start + 4;
    palette_alpha4_addr = palette_page_start + 8;
    palette_color4_addr = palette_page_start + 9;
    for (i = 0; i < 256; i++)
        pal[i] = (i << 24) | 0xffffff;
    memset(&VideoSpaceNode, 0, sizeof(VideoSpaceNode));
    VideoSpaceNode.TexIndex = 0xffff0001;
    VideoSpaceNode.DataType = sDataTypePalette;
    VideoSpaceNode.PalIndex = 0;
    sXlatPalette((uintptr_t)pal, 0x13, 1, sAllocateVideoSpace(&VideoSpaceNode));
    for (i = 0; i < 16; i++)
        pal[i] = (i * 0x8000000) | 0xffffff;
    memset(&VideoSpaceNode, 0, sizeof(VideoSpaceNode));
    VideoSpaceNode.TexIndex = 0xffff0000;
    VideoSpaceNode.DataType = sDataTypePalette;
    VideoSpaceNode.PalIndex = 0;
    sXlatPalette((uintptr_t)pal, 0x14, 1, sAllocateVideoSpace(&VideoSpaceNode));
}

extern "C" void pbLoadLightMaps(void)
{
    PBGLOBAL *pbg_p = pbg;
    int tot = 0;
    int i;
    int first;
    int j;
    PBMODELINFO *info;

    loading_lightmaps = 1;
    for (i = 0; i < pbg_p->model_p->count; i++) {
        info = pbg_p->model_p->info;
        if (info[i].unready)
            continue;
        if (!info[i].header->lmtex_num)
            continue;
        first = info[i].header->lmtex_first;
        for (j = 0; j < info[i].header->lmtex_num; j++) {
            if (!pbLoadTex((i << 16) | ((first + j) & 0xffff)))
                FatalErrorf(lbl_0012F994, 0x200, j + 1, info[i].header->lmtex_num,
                            pbg_p->model_p->info[i].header->DirName);
            tot++;
        }
    }
    if (!tot)
        pbLoadTex(0);
    loading_lightmaps = 0;
}

void pbDeleteModelTextures(int model)
{
    sVideoSpaceNode_s *BasePtr;
    PBMODELINFO *info = &pbg->model_p->info[model];
    MODELHEADER *header;
    PBGLOBAL_MODEL *m;
    unsigned int i;

    if (info->unready)
        return;
    header = info->header;
    BasePtr = (sVideoSpaceNode_s *)header->texinfo;
    if (BasePtr) {
        for (i = 0; i < header->romtex_cnt * 2; i++) {
            if (BasePtr[i].Ptr) {
                sFindAndRemoveVideoSpace(&BasePtr[i]);
                sFreeVideoSpaceData(&BasePtr[i], 0);
            }
        }
        free(BasePtr);
        header->texinfo = 0;
    }
    for (i = 0; i < header->romtex_cnt; i++) {
        sFreeVideoSpace((model << 16) | (i & 0xffff), sDataTypePalette);
        sFreeVideoSpace((model << 16) | (i & 0xffff), sDataTypeTexture);
    }
}

extern "C" void pbRemoveAllTextures(int level)
{
    PBGLOBAL *g = pbg;

    memset(sTextureCacheEntries, 0, sizeof(sTextureCacheEntries));
    lbl_00BA6E80 = lbl_00BA6E20[level];
    sNum16EntryPalettes = 0;
    sNum256EntryPalettes = 0;
    for (; g->model_p->count > lbl_00BA6E80; lbl_00BA6E80++)
        pbDeleteModelTextures(lbl_00BA6E80);
    if (!level)
        sFreeAllVideoSpace();
}
