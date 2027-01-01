/* Whole-game snapshots for rollback (docs/netstate.md).
 *
 * A snapshot is a raw copy of the memory the game logic owns:
 *
 *   - the game's .data and .bss, which the build gathers into sections of
 *     their own (tools/scripts/gamedata_sections.py): "gdld" and "gdlb" in
 *     the PE image, gdl_data and gdl_bss in the ELF one;
 *   - the used part of the game's memory pool (ml_mem.c's InitMemHandler,
 *     a 24 MB block AllocMem hands out from the bottom and AllocHiMem from
 *     the top).
 *
 * Nothing of the platform layer, SDL, the C runtime, the renderer or the
 * sound mixer is in it. In one process the addresses stay put, so a
 * restore is the same copies the other way (tier a in docs/netstate.md).
 *
 *   GDL_NETSTATE_BENCH=1        time the game logic, the sound update and
 *                               MBEndFrame apart, and a save and a restore
 *                               of the whole state every gameplay frame;
 *                               a report every GDL_NETSTATE_BENCH_EVERY
 *                               (300) such frames
 *   GDL_NETSTATE_DUMP=F:<file>  write frame F's snapshot to <file> (game
 *                               memory: keep it under scratch/, never
 *                               commit or upload it)
 *
 * Off (the default) every hook returns at once. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <time.h>
#endif

#ifdef __APPLE__
#include <mach-o/dyld.h>
#include <mach-o/getsect.h>
#endif

#include "gdl_netstate.h"
#include "gdl_platform.h"
#include "gdl_rt.h"

/* The game's memory pool (decomp src/code/mb/ml_mem.c). */
extern int *lbl_00B89168;          /* the pool's base */
extern int lbl_00B891A0;           /* bytes AllocMem has handed out */
extern int MEM_BYTES;              /* the pool's size less AllocHiMem's part */
extern unsigned int himem_alloced; /* AllocHiMem's part, at the top */
extern int lbl_00BCDF8C;           /* main.c's main_state */
extern int NumEnemies;
extern int NumItems;

int gdl_statehash_player_states(int out[4]); /* statehash.c */

/* ---- The regions -------------------------------------------------- */

static int find_sections(char **data, size_t *data_len, char **bss, size_t *bss_len)
{
#ifdef _WIN32
    unsigned char *base = (unsigned char *)GetModuleHandleA(NULL);
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)base;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + dos->e_lfanew);
    IMAGE_SECTION_HEADER *s = IMAGE_FIRST_SECTION(nt);
    int found = 0;

    *data = *bss = NULL;
    *data_len = *bss_len = 0;
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; i++, s++) {
        if (memcmp(s->Name, "gdld\0", 5) == 0) {
            *data = (char *)base + s->VirtualAddress;
            *data_len = s->Misc.VirtualSize;
            found |= 1;
        } else if (memcmp(s->Name, "gdlb\0", 5) == 0) {
            *bss = (char *)base + s->VirtualAddress;
            *bss_len = s->Misc.VirtualSize;
            found |= 2;
        }
    }
    return found == 3;
#elif defined(__APPLE__)
    /* Mach-O (docs/macos.md): gamedata_sections.py's __DATA,__gdl_data and
     * __gdl_bss, from the executable's own load commands. */
    const struct mach_header_64 *mh = (const struct mach_header_64 *)_dyld_get_image_header(0);
    unsigned long n = 0;

    *data = (char *)getsectiondata(mh, "__DATA", "__gdl_data", &n);
    *data_len = *data ? n : 0;
    n = 0;
    *bss = (char *)getsectiondata(mh, "__DATA", "__gdl_bss", &n);
    *bss_len = *bss ? n : 0;
    return *data && *bss;
#else
    extern char __start_gdl_data[] __attribute__((weak));
    extern char __stop_gdl_data[] __attribute__((weak));
    extern char __start_gdl_bss[] __attribute__((weak));
    extern char __stop_gdl_bss[] __attribute__((weak));
    *data = __start_gdl_data;
    *data_len = __start_gdl_data ? (size_t)(__stop_gdl_data - __start_gdl_data) : 0;
    *bss = __start_gdl_bss;
    *bss_len = __start_gdl_bss ? (size_t)(__stop_gdl_bss - __start_gdl_bss) : 0;
    return __start_gdl_data && __start_gdl_bss;
#endif
}

#define GDL_HOST_BLOCKS 64
extern void *gdl_host_block_p[GDL_HOST_BLOCKS]; /* netstate_mark.c */
extern size_t gdl_host_block_n[GDL_HOST_BLOCKS];

int gdl_netstate_regions(GdlNetRegion *r, int max)
{
    static char *data, *bss;
    static size_t data_len, bss_len;
    static int looked, ok;
    int n = 0;

    if (!looked) {
        looked = 1;
        ok = find_sections(&data, &data_len, &bss, &bss_len);
        if (!ok)
            printf("gdl: netstate: the game's data sections weren't found (GDL_NETSTATE_SECTIONS off?)\n");
    }
    if (!ok || max < 4 + GDL_HOST_BLOCKS)
        return 0;
    r[n++] = (GdlNetRegion){GDL_NET_REGION_DATA, data, data_len};
    r[n++] = (GdlNetRegion){GDL_NET_REGION_BSS, bss, bss_len};
    if (lbl_00B89168) {
        char *pool = (char *)lbl_00B89168;
        /* Up to the most the bottom part has held: a level marks the pool
         * and releases back to the mark (ml_mem.c), and objects made above
         * it live on there (the model tree's nodes for one: a rollback that
         * left them out replayed a moving node from where it had got to). */
        static char *hw_pool;
        static size_t hw;
        if (hw_pool != pool) {
            hw_pool = pool;
            hw = 0;
        }
        if ((size_t)lbl_00B891A0 > hw)
            hw = (size_t)lbl_00B891A0;
        if (hw > (size_t)MEM_BYTES)
            hw = (size_t)MEM_BYTES;
        r[n++] = (GdlNetRegion){GDL_NET_REGION_POOL, pool, hw};
        if (himem_alloced)
            r[n++] = (GdlNetRegion){GDL_NET_REGION_POOL_HI, pool + MEM_BYTES, (size_t)himem_alloced};
    }
    /* Host heap blocks the game writes in play: world.1b.c's copies of a
     * world's objects, item info and world animations (src/game/patches.txt). */
    for (int i = 0; i < GDL_HOST_BLOCKS && n < max; i++)
        if (gdl_host_block_p[i] && gdl_host_block_n[i])
            r[n++] = (GdlNetRegion){GDL_NET_REGION_HOST, gdl_host_block_p[i], gdl_host_block_n[i]};
    return n;
}

/* ---- Save and restore (in one process) ------------------------------ */

/* The platform's part of the game's state (src/platform): the frame clock,
 * the timers and tick count, the pads' packet numbers. */
void gdl_clock_set_frame(uint64_t frame);
uint64_t gdl_clock_frame(void);
size_t gdl_timer_sim_state(void *buf, size_t cap, int restore);
size_t gdl_pad_sim_state(void *buf, size_t cap, int restore);
size_t gdl_fd_sim_state(void *buf, size_t cap, int restore); /* fakelib_files.c */
extern unsigned gdl_model_setups;                             /* model_expand.c */

#define PORT_BYTES 8192

typedef struct {
    uint32_t magic, version, nregions, port_len;
    uint64_t frame; /* the frame clock */
    uint32_t loads; /* gdl_model_setups: a restore across a load is refused */
    uint32_t pad2;
    /* Where the saving process had its image and pool: a load into
     * another process moves the pointers (gdl_netstate_load). */
    uint64_t img_lo, img_hi, pool, pool_len;
    struct {
        uint32_t kind, pad;
        uint64_t addr, len;
    } r[GDL_NET_MAX_REGIONS];
} Header;

#define MAGIC 0x5453454Eu /* "NEST" */

size_t gdl_netstate_size(void)
{
    GdlNetRegion r[GDL_NET_MAX_REGIONS];
    int n = gdl_netstate_regions(r, GDL_NET_MAX_REGIONS);
    size_t total = sizeof(Header) + PORT_BYTES;
    for (int i = 0; i < n; i++)
        total += r[i].len;
    return n ? total : 0;
}

static void image_range(uintptr_t *lo, uintptr_t *hi, uintptr_t *code_lo, uintptr_t *code_hi);

/* The game's sound queue (decomp code/game/audio.c's bss: audioQue,
 * audQuePos, audQueEndtime). The unit is the sound side's
 * (gamedata_sections.py), but the queue is the game's: AudioQueUpdate
 * starts an entry at the frame's vb_counter (game state) and ends it at
 * vb_counter + its length, and game_main's 0x4010 case waits for the queue
 * to drain (AudioStillPlaying) before a level ends. Left out of a snapshot,
 * an entry queued in the frame a go-back left stayed queued over the
 * restore and the replay started it at the restored, earlier vb_counter:
 * the level ended up to the replayed frames early on that console alone (S3
 * at wave 0xc02, three consoles: one switched to the map screen at frame
 * 3755 instead of 3758). Playing the entry stays the mixer's: a replay's
 * AudioTrack4 is dsound's replay journal's. */
extern unsigned char audioQue[2 * 16 * 0x14];
extern int audQuePos[2];
extern float audQueEndtime[2];

static size_t audio_queue_state(void *buf, size_t cap, int restore)
{
    size_t need = sizeof(audioQue) + sizeof(audQuePos) + sizeof(audQueEndtime);
    unsigned char *p = (unsigned char *)buf;
    if (cap < need)
        return 0;
    if (restore) {
        memcpy(audioQue, p, sizeof(audioQue));
        memcpy(audQuePos, p + sizeof(audioQue), sizeof(audQuePos));
        memcpy(audQueEndtime, p + sizeof(audioQue) + sizeof(audQuePos), sizeof(audQueEndtime));
    } else {
        memcpy(p, audioQue, sizeof(audioQue));
        memcpy(p + sizeof(audioQue), audQuePos, sizeof(audQuePos));
        memcpy(p + sizeof(audioQue) + sizeof(audQuePos), audQueEndtime, sizeof(audQueEndtime));
    }
    return need;
}

/* The option menus' two pages that are the port's (gfx_menu.c,
 * buttons_menu.c). They hold pointers into the game's memory, so they are
 * good in this process alone: a live copy has no platform part, and
 * gdl_netstate_load leaves them out. */
size_t gdl_gfx_menu_sim_state(void *buf, size_t cap, int restore);
size_t gdl_btn_menu_sim_state(void *buf, size_t cap, int restore);

/* The platform part: copied out into p (PORT_BYTES at most) or back. */
static size_t port_save(void *p)
{
    char *q = (char *)p;
    size_t a = gdl_timer_sim_state(q, PORT_BYTES, 0);
    a += gdl_pad_sim_state(q + a, PORT_BYTES - a, 0);
    a += gdl_fd_sim_state(q + a, PORT_BYTES - a, 0);
    a += audio_queue_state(q + a, PORT_BYTES - a, 0);
    a += gdl_gfx_menu_sim_state(q + a, PORT_BYTES - a, 0);
    a += gdl_btn_menu_sim_state(q + a, PORT_BYTES - a, 0);
    return a;
}

static void port_restore(const void *p, size_t len, int same_process)
{
    char *q = (char *)p;
    size_t a = gdl_timer_sim_state(q, len, 1);
    a += gdl_pad_sim_state(q + a, len - a, 1);
    a += gdl_fd_sim_state(q + a, len - a, 1);
    a += audio_queue_state(q + a, len - a, 1);
    if (same_process) {
        a += gdl_gfx_menu_sim_state(q + a, len - a, 1);
        gdl_btn_menu_sim_state(q + a, len - a, 1);
    }
}

size_t gdl_netstate_save(void *buf, size_t cap)
{
    GdlNetRegion r[GDL_NET_MAX_REGIONS];
    int n = gdl_netstate_regions(r, GDL_NET_MAX_REGIONS);
    Header *h = (Header *)buf;
    char *p = (char *)buf + sizeof(Header);
    size_t total = sizeof(Header) + PORT_BYTES, a;

    for (int i = 0; i < n; i++)
        total += r[i].len;
    if (!n || total > cap)
        return 0;
    memset(h, 0, sizeof(*h));
    h->magic = MAGIC;
    h->version = 2;
    {
        uintptr_t lo, hi, clo, chi;
        image_range(&lo, &hi, &clo, &chi);
        h->img_lo = lo;
        h->img_hi = hi;
        h->pool = (uint64_t)(uintptr_t)lbl_00B89168;
        h->pool_len = (uint64_t)MEM_BYTES + himem_alloced;
    }
    h->nregions = (uint32_t)n;
    h->frame = gdl_clock_frame();
    h->loads = gdl_model_setups;
    for (int i = 0; i < n; i++) {
        h->r[i].kind = (uint32_t)r[i].kind;
        h->r[i].addr = (uint64_t)(uintptr_t)r[i].addr;
        h->r[i].len = r[i].len;
        memcpy(p, r[i].addr, r[i].len);
        p += r[i].len;
    }
    a = port_save(p);
    h->port_len = (uint32_t)a;
    return total - PORT_BYTES + a;
}

/* Globals inside the game's sections that follow the renderer, not the
 * game, so a restore leaves them as they are and the tests don't compare
 * them (docs/netstate.md). They sit in data units with other globals, so
 * the build can't move them out as it does the sound engine's objects. */
extern unsigned char pb_global_model[0x160]; /* the frame's model draw list */
/* The sound queue's tracks (audio_whole.c), data stubs (switch_stubs.py)
 * at the stub's size: they follow the mixer's voices. */
extern unsigned char tempTrackData[0xC00];
extern unsigned char audioTrackData[0x800];
extern unsigned char audQueMod[0x800];
/* The music stream's buffer in the pool (adstream_all.h, AllocMem(0x3F000)):
 * filled from the disc as the stream plays. */
extern unsigned char *gBuf;
extern unsigned char lbl_00B884F0[4]; /* bank_all.h's bankNeedNotify */
extern void *gdl_sound_blocks;        /* mempool.c's block table (netstate_mark.c) */
extern int gdl_sound_blocks_len;

typedef struct {
    uintptr_t addr;
    size_t len;
} Hole;

/* What the draw writes for itself (the model tree's traversal, which a
 * rollback replay leaves out): the texture pages' flip counters
 * (pb_dma.c) and the blit highlight's phase, data stubs at the original's
 * sizes; pb_objects.c's statics from pb_do_poslights on (0xDC bytes in the
 * original); each model's texture bits and texture table pointer
 * (model_expand.c). Live values stay over a restore: they follow the
 * texture manager and the renderer, which are never rolled back. */
extern unsigned char tex_load_page[], tex_draw_page[], HILITE_FRAC[], pb_do_poslights[];
/* pb_objregs' and pb_texture_rest's draw registers kept in data stubs (the
 * units themselves are the render side, gamedata_sections.py):
 * sTextureMult, sTextureAdd, sActualZTestFunc, sCurrentWidth/Height. */
extern unsigned char lbl_0012F73C[], lbl_0012F74C[], lbl_0012F760[], lbl_0012F974[], lbl_0012F978[];
extern int nBlit; /* the draw's blit count (mb_blit_draw, pb_objregs; pb_tree resets it) */
extern unsigned char lbl_00130498[]; /* g3dmain's render device: its render state flags first */
int gdl_model_texbits(int i, unsigned char **p, unsigned *n); /* model_expand.c */
void *gdl_model_texinfo_at(int i);                             /* model_expand.c */
#define MAX_HOLES (64 + 256) /* the fixed ones, then the help text's words */

int gdl_word_holes(uintptr_t *p, size_t *n, int max);

static int holes(Hole *h)
{
    int n = 0;
    static int no_render_holes = -1;
    if (no_render_holes < 0)
        no_render_holes = getenv("GDL_NETSTATE_NO_RENDER_HOLES") != NULL; /* debugging */
    if (no_render_holes)
        goto sound;
    h[n++] = (Hole){(uintptr_t)tex_load_page, sizeof(int)};
    h[n++] = (Hole){(uintptr_t)tex_draw_page, sizeof(int)};
    h[n++] = (Hole){(uintptr_t)HILITE_FRAC, sizeof(float)};
    h[n++] = (Hole){(uintptr_t)pb_do_poslights, 0xDC};
    h[n++] = (Hole){(uintptr_t)lbl_0012F73C, 16};
    h[n++] = (Hole){(uintptr_t)lbl_0012F74C, 16};
    h[n++] = (Hole){(uintptr_t)lbl_0012F760, 4};
    h[n++] = (Hole){(uintptr_t)lbl_0012F974, 4};
    h[n++] = (Hole){(uintptr_t)lbl_0012F978, 4};
    h[n++] = (Hole){(uintptr_t)&nBlit, sizeof nBlit};
    h[n++] = (Hole){(uintptr_t)lbl_00130498, 4};
    for (int i = 0; i < 0x15; i++) {
        unsigned char *tb;
        unsigned len;
        if (gdl_model_texbits(i, &tb, &len) && len)
            h[n++] = (Hole){(uintptr_t)tb, len};
        if (gdl_model_texinfo_at(i))
            h[n++] = (Hole){(uintptr_t)gdl_model_texinfo_at(i), sizeof(void *)};
    }
sound:
    h[n++] = (Hole){(uintptr_t)pb_global_model, sizeof(pb_global_model)};
    h[n++] = (Hole){(uintptr_t)tempTrackData, sizeof(tempTrackData)};
    h[n++] = (Hole){(uintptr_t)audioTrackData, sizeof(audioTrackData)};
    h[n++] = (Hole){(uintptr_t)audQueMod, sizeof(audQueMod)};
    h[n++] = (Hole){(uintptr_t)lbl_00B884F0, sizeof(lbl_00B884F0)};
    if (gBuf)
        h[n++] = (Hole){(uintptr_t)gBuf, 0x3F000};
    if (gdl_sound_blocks)
        h[n++] = (Hole){(uintptr_t)gdl_sound_blocks, (size_t)gdl_sound_blocks_len};
    { /* the help text's swappable words (xapi/file.c): each console's own */
        uintptr_t wa[256];
        size_t wn[256];
        int k = gdl_word_holes(wa, wn, MAX_HOLES - n < 256 ? MAX_HOLES - n : 256);
        for (int i = 0; i < k; i++)
            h[n++] = (Hole){wa[i], wn[i]};
    }
    return n;
}

/* Copies len bytes from src to dst, where dst lies at address `at` of the
 * game (dst itself on a restore, the live address on a compare's mask),
 * skipping the holes. */
static void copy_around_holes(void *dst, const void *src, uintptr_t at, size_t len)
{
    Hole hs[MAX_HOLES];
    int n = holes(hs);
    size_t off = 0;

    while (off < len) {
        size_t next = len; /* the next hole's start, as an offset */
        size_t skip_to = off;
        for (int i = 0; i < n; i++) {
            uintptr_t s = hs[i].addr, e = hs[i].addr + hs[i].len;
            if (e <= at + off || s >= at + len)
                continue;
            if (s <= at + off) {
                if (e - at > skip_to)
                    skip_to = e - at;
            } else if (s - at < next) {
                next = s - at;
            }
        }
        if (skip_to > off) {
            off = skip_to;
            continue;
        }
        memcpy((char *)dst + off, (const char *)src + off, next - off);
        off = next;
    }
}

/* Written but never read: each loaded sound's lastplay (game/audio.h's
 * s_audsound, +0x18 of 0x1C), set when the game queues it and again when
 * the mixer starts it (AudioTrackSet, from the mixer's response). Nothing
 * reads it, so it may differ after a re-run; the tests don't compare it.
 * A view of the decomp's s_auddata and s_audbank, as audio.h lays them. */
typedef struct {
    char file[16], name[16];
    int unk20;
    short nsounds, first, loaded;
    unsigned short playing;
} AudBankView;
typedef struct {
    int nmodes, nbanks, unk08;
    void *modes;
    AudBankView *banks;
    unsigned char *sounds;
} AudDataView;
extern AudDataView *AudioData; /* audio.c, pointing at its copy (audio_whole.c) */

/* The sound side's handles in the game's items (statehash.c): a restore
 * puts the live ones back over the snapshot's, where the same sound item is
 * at the same place, and the tests don't compare them. */
#define MAX_KEEP 512
int gdl_netstate_item_sounds(short **field, int *sound, int max);
static struct {
    short *f[MAX_KEEP];
    int snd[MAX_KEEP];
    short v[MAX_KEEP];
    int n;
} keep;

static void keep_take(void)
{
    keep.n = gdl_netstate_item_sounds(keep.f, keep.snd, MAX_KEEP);
    for (int i = 0; i < keep.n; i++)
        keep.v[i] = *keep.f[i];
}

static void keep_put(void)
{
    short *f[MAX_KEEP];
    int snd[MAX_KEEP];
    int n = gdl_netstate_item_sounds(f, snd, MAX_KEEP);
    for (int j = 0; j < n; j++)
        for (int i = 0; i < keep.n; i++)
            if (f[j] == keep.f[i] && snd[j] == keep.snd[i]) {
                *f[j] = keep.v[i];
                break;
            }
}

static int unread(uintptr_t a)
{
    static AudDataView *seen;
    static uintptr_t lo, hi;

    if (!AudioData || !AudioData->sounds)
        return 0;
    if (seen != AudioData || lo != (uintptr_t)AudioData->sounds) {
        int n = 0;
        for (int i = 0; i < AudioData->nbanks; i++)
            if (AudioData->banks[i].first + AudioData->banks[i].nsounds > n)
                n = AudioData->banks[i].first + AudioData->banks[i].nsounds;
        seen = AudioData;
        lo = (uintptr_t)AudioData->sounds;
        hi = lo + (uintptr_t)n * 0x1C;
    }
    return a >= lo && a < hi && (a - lo) % 0x1C >= 0x18;
}

/* Whether the byte of the game at `a` is in a hole, or not compared. */
static int in_hole(uintptr_t a)
{
    Hole hs[MAX_HOLES];
    int n = holes(hs);
    for (int i = 0; i < n; i++)
        if (a >= hs[i].addr && a < hs[i].addr + hs[i].len)
            return 1;
    for (int i = 0; i < keep.n; i++)
        if (a >= (uintptr_t)keep.f[i] && a < (uintptr_t)keep.f[i] + sizeof(short))
            return 1;
    return unread(a);
}

/* canon.c (docs/livecopy.md): zeroes the bytes of buf, a copy of the
 * game's [at, at + len), that a snapshot leaves out or the tests don't
 * compare: the holes, the sound side's handles in the items (keep_take)
 * and each loaded sound's lastplay. */
void gdl_netstate_mask(unsigned char *buf, uintptr_t at, size_t len)
{
    Hole hs[MAX_HOLES];
    int n = holes(hs);
    uintptr_t end = at + len;

    for (int i = 0; i < n; i++) {
        uintptr_t s = hs[i].addr > at ? hs[i].addr : at;
        uintptr_t e = hs[i].addr + hs[i].len < end ? hs[i].addr + hs[i].len : end;
        if (s < e)
            memset(buf + (s - at), 0, e - s);
    }
    keep_take();
    for (int i = 0; i < keep.n; i++) {
        uintptr_t a = (uintptr_t)keep.f[i];
        if (a >= at && a + sizeof(short) <= end)
            memset(buf + (a - at), 0, sizeof(short));
    }
    if (AudioData && AudioData->sounds) {
        uintptr_t lo = (uintptr_t)AudioData->sounds;
        for (uintptr_t a = lo + 0x18; unread(a) && a < end; a += 0x1C)
            if (a >= at && a + 4 <= end)
                memset(buf + (a - at), 0, 4);
    }
}

/* canon.c: the holes now, as (address, length) pairs into a and n, for
 * gdl_netstate_put_at: a restore that writes the game's memory piece by
 * piece takes them first, since working them out reads that memory. */
int gdl_netstate_hole_list(uintptr_t *a, size_t *n, int max)
{
    Hole hs[MAX_HOLES];
    int k = holes(hs);
    if (k > max)
        k = max;
    for (int i = 0; i < k; i++) {
        a[i] = hs[i].addr;
        n[i] = hs[i].len;
    }
    return k;
}

/* canon.c: puts len bytes back at dst, skipping the listed holes. */
void gdl_netstate_put_at(void *dst, const void *src, size_t len, const uintptr_t *ha, const size_t *hn, int nh)
{
    uintptr_t at = (uintptr_t)dst;
    size_t off = 0;

    while (off < len) {
        size_t next = len, skip_to = off;
        for (int i = 0; i < nh; i++) {
            uintptr_t s = ha[i], e = ha[i] + hn[i];
            if (e <= at + off || s >= at + len)
                continue;
            if (s <= at + off) {
                if (e - at > skip_to)
                    skip_to = e - at;
            } else if (s - at < next) {
                next = s - at;
            }
        }
        if (skip_to > off) {
            off = skip_to;
            continue;
        }
        memcpy((char *)dst + off, (const char *)src + off, next - off);
        off = next;
    }
}

void gdl_netstate_keep(int put)
{
    if (put)
        keep_put();
    else
        keep_take();
}

/* Whose the draws are, for the 60 fps pictures (draw_owner.c): not part of
 * the state, but it goes back with it. */
void gdl_owner_keep(int slot);
void gdl_owner_back(int slot);
void gdl_owner_forget(void);

int gdl_netstate_restore(const void *buf, size_t len)
{
    const Header *h = (const Header *)buf;
    const char *p = (const char *)buf + sizeof(Header);

    if (len < sizeof(Header) || h->magic != MAGIC || h->version != 2 || h->nregions > GDL_NET_MAX_REGIONS)
        return -1;
    /* A model was set up since (a load): its host copies (model_expand.c)
     * are not in the snapshot, and the pool's layout may have moved. */
    if (h->loads != gdl_model_setups)
        return -2;
    keep_take();
    for (uint32_t i = 0; i < h->nregions; i++) {
        void *dst = (void *)(uintptr_t)h->r[i].addr;
        copy_around_holes(dst, p, (uintptr_t)dst, (size_t)h->r[i].len);
        p += h->r[i].len;
    }
    keep_put();
    port_restore(p, h->port_len, 1);
    gdl_clock_set_frame(h->frame);
    gdl_owner_forget();
    return 0;
}

/* The symbol at an address and the offset into it, for the test's reports:
 * from the PDB on Windows (a RelWithDebInfo build), else nothing. */
#ifdef _WIN32
#include <dbghelp.h>
#endif
static const char *sym_at(uint64_t a, char *out, size_t n)
{
    out[0] = 0;
#ifdef _WIN32
    {
        static int inited;
        union {
            SYMBOL_INFO s;
            char b[sizeof(SYMBOL_INFO) + 256];
        } u;
        DWORD64 disp = 0;
        if (!inited) {
            SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS);
            inited = SymInitialize(GetCurrentProcess(), NULL, TRUE) ? 1 : -1;
        }
        memset(&u, 0, sizeof(u));
        u.s.SizeOfStruct = sizeof(SYMBOL_INFO);
        u.s.MaxNameLen = 255;
        if (inited > 0 && SymFromAddr(GetCurrentProcess(), (DWORD64)a, &disp, &u.s))
            snprintf(out, n, " (%s+0x%llX)", u.s.Name, (unsigned long long)disp);
    }
#else
    (void)a;
    (void)n;
#endif
    return out;
}

/* Which registered host block (netstate_mark.c) starts at p, as its id. */
static const char *host_block_name(uintptr_t p)
{
    static char buf[16];
    for (int i = 0; i < GDL_HOST_BLOCKS; i++)
        if ((uintptr_t)gdl_host_block_p[i] == p) {
            snprintf(buf, sizeof buf, "%d", i);
            return buf;
        }
    return "?";
}

/* Where two snapshots of the same regions differ: the count of differing
 * bytes in each region and the first offset; 0 when they are the same. */
/* uv_check: the pool's used part only grows (the high-water mark), so its
 * length may differ from the snapshot's; the bytes both have are compared. */
static int snap_len_ok;

static size_t snap_diff(const unsigned char *x, const unsigned char *y, char *why, size_t whylen)
{
    const Header *hx = (const Header *)x, *hy = (const Header *)y;
    const unsigned char *px = x + sizeof(Header), *py = y + sizeof(Header);
    static const char *names[] = {"?", "data", "bss", "pool", "pool top", "host"};
    size_t total = 0;
    int len = 0;

    why[0] = 0;
    keep_take(); /* the sound items now, for in_hole */
    if (hx->nregions != hy->nregions)
        return snprintf(why, whylen, "region counts %u and %u", hx->nregions, hy->nregions), 1;
    for (uint32_t i = 0; i < hx->nregions; i++) {
        size_t n = hx->r[i].len < hy->r[i].len ? (size_t)hx->r[i].len : (size_t)hy->r[i].len;
        size_t diff = 0, last = 0, spots[4];
        int nspots = 0;
        for (size_t k = 0; k < n; k++)
            if (px[k] != py[k] && !in_hole(hx->r[i].addr + k)) {
                /* A new spot: the first difference, or one 256 bytes on. */
                if ((!diff || k - last > 256) && nspots < 4)
                    spots[nspots++] = k;
                last = k;
                diff++;
            }
        if (hx->r[i].len != hy->r[i].len && !(snap_len_ok && hx->r[i].kind == GDL_NET_REGION_POOL))
            diff++;
        if (diff && len < (int)whylen) {
            len += snprintf(why + len, whylen - len, " %s: %zu bytes%s at", names[hx->r[i].kind < 6 ? hx->r[i].kind : 0],
                            diff, hx->r[i].len != hy->r[i].len ? " (lengths differ)" : "");
            if (hx->r[i].kind == GDL_NET_REGION_HOST && len < (int)whylen)
                len += snprintf(why + len, whylen - len, " (block %s, 0x%X bytes)", host_block_name((uintptr_t)hx->r[i].addr),
                                (unsigned)hx->r[i].len);
            for (int s = 0; s < nspots && len < (int)whylen; s++) {
                char sym[300];
                len += snprintf(why + len, whylen - len, " +0x%zX%s", spots[s],
                                sym_at(hx->r[i].addr + spots[s], sym, sizeof sym));
            }
            if (len < (int)whylen)
                len += snprintf(why + len, whylen - len, ";");
        }
        total += diff;
        px += hx->r[i].len;
        py += hy->r[i].len;
    }
    if (hx->port_len != hy->port_len || memcmp(px, py, hx->port_len) != 0) {
        total++;
        if (len < (int)whylen) {
            /* Which part: the timers come first, then the pads, then the
             * files, then the sound queue, then the port's menu pages. */
            static unsigned char tmp[PORT_BYTES];
            size_t k = 0, nt = gdl_timer_sim_state(tmp, sizeof tmp, 0);
            size_t np = gdl_pad_sim_state(tmp, sizeof tmp, 0);
            size_t nf = gdl_fd_sim_state(tmp, sizeof tmp, 0);
            size_t nq = audio_queue_state(tmp, sizeof tmp, 0);
            while (k < hx->port_len && k < hy->port_len && px[k] == py[k])
                k++;
            if (k >= nt + np + nf && k < hx->port_len && k < hy->port_len) {
                snprintf(why + len, whylen - len, " platform state differs at +%zu (%s);", k,
                         k < nt + np + nf + nq ? "the sound queue" : "the port's menu pages");
            } else if (k >= nt + np && k < hx->port_len && k < hy->port_len) {
                size_t slot = (k - nt - np) / sizeof(long);
                long a = 0, b = 0;
                memcpy(&a, px + nt + np + slot * sizeof(long), sizeof a);
                memcpy(&b, py + nt + np + slot * sizeof(long), sizeof b);
                snprintf(why + len, whylen - len, " platform state differs at +%zu (file slot %zu: at %ld, then %ld);", k,
                         slot, a, b);
            } else {
                snprintf(why + len, whylen - len, " platform state differs at +%zu (%s);", k,
                         k < nt ? "timers" : "pads");
            }
        }
    }
    if (hx->frame != hy->frame && len < (int)whylen)
        total++;
    return total;
}

/* ---- Dirty-page snapshots -------------------------------------------- *
 *
 * A full copy costs 11 ms on the Switch; the game writes about 300 of its
 * 7,000 pages in a level. So a level gets a base copy of every page once
 * (at its first save), and a save copies only the "hot" pages: those that
 * have ever differed from the base. A restore puts a slot's pages back,
 * and the base's copy of any page that turned hot after the slot was
 * saved (it was still the base's then).
 *
 * Which pages turn hot is found by comparing, not by the OS (no write
 * watch or page protection, so it works the same on every platform): each
 * save compares a share of the cold pages with the base, so every cold
 * page is checked once every GDL_NETSTATE_CHECK saves (16; 1 checks all of
 * them every save, as the tests do). A page found written is hot from then
 * on, and a slot saved since that page was last seen unchanged no longer
 * restores (it may hold a stale copy of nothing at all). When the pool's
 * used part grows past the room taken for it the base is taken again and
 * the hot pages carry over by address; after a load they start again.
 *
 * The layout: data and bss whole, the pool's used part and 1 MB above it
 * (AllocMem in play hands out from there; a new base is taken when the used
 * part grows past it) and its top part. Pages wholly in a hole aren't
 * tracked. */
#define PAGE 4096u
#define POOL_SLACK (1u << 20)

static struct {
    int ok;
    unsigned gen;   /* the layout's number; a slot of another can't restore */
    unsigned loads; /* gdl_model_setups when the base was taken */
    int nreg;
    GdlNetRegion reg[GDL_NET_MAX_REGIONS];
    uint32_t npages;
    uintptr_t *addr;    /* each page's address */
    uint32_t *len;      /* its length (a region's last page may be short) */
    size_t *off;        /* its offset in base */
    unsigned char *hot; /* 1 hot, 2 not tracked (in a hole) */
    uint32_t *seen;     /* a cold page's last check that found it unchanged (a save number) */
    uint32_t *hot_list, nhot;
    unsigned char *base;
    size_t base_len;
    uint32_t cursor;   /* the next cold page to check */
    uint32_t seq;      /* saves so far */
    unsigned check;    /* saves per full round of the cold pages */
    uint32_t *stamp;   /* drestore's per-page marks */
    uint32_t stamp_now;
    unsigned long long promoted, invalidated, rebuilds;
    const char *why; /* the last refused restore's reason */
} dz;

typedef struct {
    int valid;
    unsigned gen;
    uint32_t seq;
    uint64_t frame;
    uint32_t npages, cap;
    uint32_t *idx;
    unsigned char *data;
    uint32_t port_len;
    unsigned char port[PORT_BYTES];
} Slot;

static Slot ring[GDL_NET_RING];

/* GDL_WRITE_TRACK builds (netstate_track.c): the pages the game's stores
 * marked, over two spans: the image from the data's start to the bss's end,
 * and the whole pool. */
int gdl_wt_on(void);
void gdl_wt_arm(int on);
void gdl_wt_set_span(int i, uintptr_t lo, uintptr_t hi, unsigned char *bits);
static struct {
    uintptr_t lo[2], hi[2];
    unsigned char *bits[2];
    size_t cap[2];
} wt;

static int wt_emulated; /* GDL_WT_CENSUS=3 (pc64): the census marks the pages */
static int undo_force_off; /* GDL_WT_CENSUS=3: dirty slots, not undo slots */
int gdl_wp_wanted(void); /* netstate_wp.c: GDL_WT_PROTECT */

static void wt_setup(void)
{
    GdlNetRegion r[GDL_NET_MAX_REGIONS];
    int n = gdl_netstate_regions(r, GDL_NET_MAX_REGIONS);
    uintptr_t lo[2] = {UINTPTR_MAX, (uintptr_t)lbl_00B89168}, hi[2] = {0, 0};

    if ((!gdl_wt_on() && !wt_emulated && !gdl_wp_wanted()) || !n || !lbl_00B89168)
        return;
    for (int i = 0; i < n; i++)
        if (r[i].kind == GDL_NET_REGION_DATA || r[i].kind == GDL_NET_REGION_BSS) {
            if ((uintptr_t)r[i].addr < lo[0])
                lo[0] = (uintptr_t)r[i].addr;
            if ((uintptr_t)r[i].addr + r[i].len > hi[0])
                hi[0] = (uintptr_t)r[i].addr + r[i].len;
        }
    hi[1] = lo[1] + (size_t)MEM_BYTES + himem_alloced;
    for (int k = 0; k < 2; k++) {
        size_t need = ((hi[k] - lo[k]) >> 12) + 2;
        lo[k] &= ~(uintptr_t)4095;
        gdl_wt_set_span(k, 0, 0, NULL);
        if (need > wt.cap[k]) {
            free(wt.bits[k]);
            wt.bits[k] = (unsigned char *)malloc(need);
            wt.cap[k] = wt.bits[k] ? need : 0;
        }
        if (!wt.bits[k])
            return;
        memset(wt.bits[k], 0, wt.cap[k]);
        wt.lo[k] = lo[k];
        wt.hi[k] = hi[k];
        gdl_wt_set_span(k, lo[k], hi[k], wt.bits[k]);
    }
}

/* Whether dirty saves trust the write tracker (a GDL_WRITE_TRACK build, or
 * the census's emulation of one). */
int gdl_netstate_tracked(void)
{
    return gdl_wt_on() || wt_emulated || gdl_wp_wanted();
}

static int undo_mode(void);

/* rollback.c: undo slots put back every page the tracker logged, so no
 * rewalk is needed after a go-back. */
int gdl_netstate_undo(void)
{
    return undo_mode();
}

static int wt_marked(uintptr_t a)
{
    for (int k = 0; k < 2; k++)
        if (wt.bits[k] && a >= wt.lo[k] && a < wt.hi[k])
            return wt.bits[k][(a - wt.lo[k]) >> 12];
    return 1; /* not watched: count it written */
}

/* The regions the layout covers now: the pool's used part rounded up with
 * room to grow. Returns the count. */
static int dirty_regions(GdlNetRegion *r)
{
    int n = gdl_netstate_regions(r, GDL_NET_MAX_REGIONS);
    for (int i = 0; i < n; i++)
        if (r[i].kind == GDL_NET_REGION_POOL) {
            size_t want = ((r[i].len + POOL_SLACK + PAGE - 1) / PAGE) * PAGE;
            if (want > (size_t)MEM_BYTES)
                want = (size_t)MEM_BYTES;
            if (want > r[i].len)
                r[i].len = want;
        }
    return n;
}

/* Whether the live layout still fits the base's: the same regions, and the
 * pool's used part inside the room taken for it. */
static int layout_fits(void)
{
    GdlNetRegion r[GDL_NET_MAX_REGIONS];
    int n = gdl_netstate_regions(r, GDL_NET_MAX_REGIONS);
    if (!dz.ok || n != dz.nreg || dz.loads != gdl_model_setups)
        return 0;
    for (int i = 0; i < n; i++) {
        if (r[i].addr != dz.reg[i].addr || r[i].kind != dz.reg[i].kind)
            return 0;
        if (r[i].kind == GDL_NET_REGION_POOL ? r[i].len > dz.reg[i].len : r[i].len != dz.reg[i].len)
            return 0;
    }
    return 1;
}

static int cmp_uptr(const void *a, const void *b)
{
    uintptr_t x = *(const uintptr_t *)a, y = *(const uintptr_t *)b;
    return x < y ? -1 : x > y;
}

/* A new layout and base copy; the hot pages carry over by address. */
static int dirty_rebuild(void)
{
    GdlNetRegion r[GDL_NET_MAX_REGIONS];
    int n = dirty_regions(r);
    uint32_t pages = 0, oldhot = dz.nhot;
    uintptr_t *was = NULL;
    size_t total = 0;
    Hole hs[MAX_HOLES];
    int nh = holes(hs);

    if (!n)
        return 0;
    /* A load (a model set up) writes much of the pool: the hot pages start
     * again. A pool grown in play keeps them. */
    if (dz.loads != gdl_model_setups)
        oldhot = 0;
    if (oldhot && (was = (uintptr_t *)malloc(oldhot * sizeof *was)) != NULL) {
        for (uint32_t i = 0; i < oldhot; i++)
            was[i] = dz.addr[dz.hot_list[i]];
        qsort(was, oldhot, sizeof *was, cmp_uptr);
    }
    for (int i = 0; i < n; i++) {
        pages += (uint32_t)((r[i].len + PAGE - 1) / PAGE);
        total += r[i].len;
    }
    free(dz.addr);
    free(dz.len);
    free(dz.off);
    free(dz.hot);
    free(dz.seen);
    free(dz.hot_list);
    free(dz.stamp);
    dz.addr = (uintptr_t *)malloc(pages * sizeof *dz.addr);
    dz.len = (uint32_t *)malloc(pages * sizeof *dz.len);
    dz.off = (size_t *)malloc(pages * sizeof *dz.off);
    dz.hot = (unsigned char *)calloc(pages, 1);
    dz.seen = (uint32_t *)calloc(pages, sizeof *dz.seen);
    dz.hot_list = (uint32_t *)malloc(pages * sizeof *dz.hot_list);
    dz.stamp = (uint32_t *)calloc(pages, sizeof *dz.stamp);
    if (total > dz.base_len) {
        free(dz.base);
        dz.base_len = total + (total >> 3);
        dz.base = (unsigned char *)malloc(dz.base_len);
    }
    dz.ok = dz.addr && dz.len && dz.off && dz.hot && dz.seen && dz.hot_list && dz.stamp && dz.base;
    if (!dz.ok) {
        printf("gdl: netstate: no memory for dirty-page snapshots (%.1f MB)\n", total / 1048576.0);
        free(was);
        return 0;
    }
    dz.npages = 0;
    dz.nhot = 0;
    {
        size_t off = 0;
        for (int i = 0; i < n; i++) {
            for (size_t o = 0; o < r[i].len; o += PAGE) {
                uint32_t p = dz.npages++;
                uintptr_t a = (uintptr_t)r[i].addr + o;
                uint32_t l = (uint32_t)(r[i].len - o < PAGE ? r[i].len - o : PAGE);
                dz.addr[p] = a;
                dz.len[p] = l;
                dz.off[p] = off + o;
                dz.seen[p] = dz.seq;
                for (int k = 0; k < nh; k++)
                    if (hs[k].addr <= a && hs[k].addr + hs[k].len >= a + l)
                        dz.hot[p] = 2;
                if (!dz.hot[p] && was && bsearch(&a, was, oldhot, sizeof *was, cmp_uptr)) {
                    dz.hot[p] = 1;
                    dz.hot_list[dz.nhot++] = p;
                }
            }
            memcpy(dz.base + off, r[i].addr, r[i].len);
            off += r[i].len;
        }
    }
    free(was);
    dz.nreg = n;
    memcpy(dz.reg, r, sizeof(GdlNetRegion) * n);
    dz.loads = gdl_model_setups;
    dz.gen++;
    dz.cursor = 0;
    dz.rebuilds++;
    wt_setup();
    if (!dz.check) {
        const char *e = getenv("GDL_NETSTATE_CHECK");
        dz.check = e && atoi(e) > 0 ? (unsigned)atoi(e) : 16;
    }
    for (int i = 0; i < GDL_NET_RING; i++)
        ring[i].valid = 0;
    return 1;
}

/* Whether page p differs from the base outside the holes (the verify and
 * the census: a hole's change is the render side's). */
static int page_differs(uint32_t p)
{
    const unsigned char *x = (const unsigned char *)dz.addr[p], *y = dz.base + dz.off[p];
    if (memcmp(x, y, dz.len[p]) == 0)
        return 0;
    for (size_t at = 0; at < dz.len[p]; at++)
        if (x[at] != y[at] && !in_hole(dz.addr[p] + at))
            return 1;
    return 0;
}

static unsigned long long slot_drops; /* never reset, unlike dz.invalidated (the bench's) */

/* Page p was found written: hot from now on; slots saved since it was last
 * seen unchanged can't be trusted with it. */
static void promote(uint32_t p, int saving, int exact)
{
    static int trace = -1;
    dz.hot[p] = 1;
    dz.hot_list[dz.nhot++] = p;
    dz.promoted++;
    if (trace < 0)
        trace = getenv("GDL_NETSTATE_TRACE") != NULL;
    if (trace) {
        /* GDL_NETSTATE_TRACE: each page found written, by region and offset,
         * with the pool's used part then and the saves since the page was
         * last seen unchanged. */
        static const char *nm[] = {"?", "data", "bss", "pool", "pool top", "host"};
        for (int i = 0; i < dz.nreg; i++)
            if (dz.addr[p] >= (uintptr_t)dz.reg[i].addr && dz.addr[p] < (uintptr_t)dz.reg[i].addr + dz.reg[i].len) {
                char sym[300];
                printf("gdl: netstate trace: frame %llu save %u: %s +0x%zX written (pool used 0x%X, %u saves "
                       "unseen)%s\n",
                       (unsigned long long)gdl_clock_frame(), dz.seq, nm[dz.reg[i].kind < 6 ? dz.reg[i].kind : 0],
                       (size_t)(dz.addr[p] - (uintptr_t)dz.reg[i].addr), (unsigned)lbl_00B891A0, dz.seq - dz.seen[p],
                       sym_at(dz.addr[p], sym, sizeof sym));
                break;
            }
    }
    for (int i = 0; i < GDL_NET_RING && !exact; i++)
        if (i != saving && ring[i].valid && ring[i].gen == dz.gen && ring[i].seq > dz.seen[p]) {
            ring[i].valid = 0;
            dz.invalidated++;
            slot_drops++;
        }
}

/* rollback.c: how many slots a newly hot page has dropped so far. */
unsigned long long gdl_netstate_ddropped(void)
{
    return slot_drops;
}

static int slot_room(Slot *s, uint32_t pages)
{
    if (pages <= s->cap)
        return 1;
    {
        uint32_t cap = pages + pages / 4 + 16;
        uint32_t *idx = (uint32_t *)realloc(s->idx, cap * sizeof *idx);
        unsigned char *data;
        if (!idx)
            return 0;
        s->idx = idx;
        data = (unsigned char *)realloc(s->data, (size_t)cap * PAGE);
        if (!data)
            return 0;
        s->data = data;
        s->cap = cap;
    }
    return 1;
}

/* rollback.c: the cold-page check to use (GDL_NETSTATE_CHECK wins). */
void gdl_netstate_set_check(unsigned n)
{
    if (!getenv("GDL_NETSTATE_CHECK"))
        dz.check = n;
}

/* ---- Write census (GDL_WT_CENSUS=1, Windows x64) ------------------------ *
 *
 * Which code writes the pages the write tracker must see. After each dirty
 * save every OS page under a cold page of the tracker's two spans (the
 * image's data and bss, the pool) is made read-only; the first store to a
 * cold page faults, and the handler notes the storing instruction, its two
 * callers and the phase of the frame (the main loop's marks), lets that one
 * instruction run (a single step) and protects the page again while it
 * still holds a cold page not yet written. At exit the stores are listed by
 * writer: "miss" where the Switch's tracker (GDL_WRITE_TRACK) wouldn't have
 * marked the page (a store outside the armed logic, or from code it doesn't
 * instrument), so that code needs instrumenting or a mark of its own.
 *
 * The rollback runs it (GDL_ROLLBACK_SIM) saves every main-loop frame. */
#if defined(_WIN32) && defined(_M_X64)

enum { CZ_FRAME_END, CZ_LOGIC, CZ_SOUND, CZ_GAME, CZ_DRAW };
static const char *cz_phase_name[] = {"frame end", "logic", "sound", "game", "MBEndFrame"};

typedef struct {
    uint64_t pc, caller, caller2;
    int phase, other_thread, tracked;
    unsigned long long count, misses;
    uintptr_t first_addr, miss_addr;
    unsigned long long first_frame, miss_frame;
} CzRec;

static struct {
    int on, phase, model;
    uintptr_t lo[2];
    size_t npg[2];
    unsigned char *prot[2]; /* each OS page from lo: 1 read-only now */
    unsigned char *wr;      /* each dz page since the last save: 1 written by untracked
                             * code only so far, 2 by code the tracker sees */
    int *who;               /* with wr 1: the first untracked writer (rec) */
    size_t wr_cap;
    CzRec rec[4096];
    int nrec;
    unsigned long long events, dropped, faults;
    DWORD main_thread;
    CRITICAL_SECTION lock;
} cz;

static __declspec(thread) uintptr_t cz_pending; /* the OS page to protect again after a single step */

static int cz_span_of(uintptr_t a, size_t *pg)
{
    for (int k = 0; k < 2; k++)
        if (cz.prot[k] && a >= cz.lo[k] && a < cz.lo[k] + cz.npg[k] * 4096u) {
            *pg = (a - cz.lo[k]) >> 12;
            return k;
        }
    return -1;
}

/* The dz page holding a, or -1. */
static int64_t cz_dz_page(uintptr_t a)
{
    uint32_t first = 0;
    for (int i = 0; i < dz.nreg; i++) {
        uintptr_t lo = (uintptr_t)dz.reg[i].addr;
        uint32_t n = (uint32_t)((dz.reg[i].len + PAGE - 1) / PAGE);
        if (a >= lo && a < lo + dz.reg[i].len)
            return first + (uint32_t)((a - lo) / PAGE);
        first += n;
    }
    return -1;
}

/* Whether the OS page at a still covers a cold dz page not written yet. */
static int cz_wanted(uintptr_t a)
{
    for (uintptr_t x = a; x < a + 4096; x += 16) {
        int64_t p = cz_dz_page(x);
        if (p >= 0 && !dz.hot[p] && cz.wr[p] != 2)
            return 1;
        if (p >= 0) /* skip to the next dz page */
            x = dz.addr[p] + dz.len[p] - 16;
    }
    return 0;
}

static void cz_callers(const CONTEXT *ctx, uint64_t *c1, uint64_t *c2)
{
    CONTEXT c = *ctx;
    uint64_t out[2] = {0, 0};
    for (int i = 0; i < 2; i++) {
        DWORD64 img = 0;
        PRUNTIME_FUNCTION f = RtlLookupFunctionEntry(c.Rip, &img, NULL);
        if (f) {
            PVOID hd;
            DWORD64 ef;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, img, c.Rip, f, &c, &hd, &ef, NULL);
        } else {
            c.Rip = *(DWORD64 *)c.Rsp;
            c.Rsp += 8;
        }
        out[i] = c.Rip;
        if (!c.Rip)
            break;
    }
    *c1 = out[0];
    *c2 = out[1];
}

static int cz_tracked_file(const char *f);
static void cz_where(uint64_t pc, char *out, size_t n, char *file, size_t fn);

/* Whether the store at pc is one the tracker sees when armed: in code it
 * instruments, or memcpy/memset/memmove (wrapped at link time). */
static int cz_wrapped(const char *w)
{
    /* netstate_track.c's link-time wraps (the C library's writers); model 1
     * had only the first three. */
    static const char *const names[] = {"memcpy", "memset", "memmove", "__stdio_common_vs", "strcpy", "strncpy",
                                        "strcat", "strncat", "stpcpy", "qsort", "modf",
                                        "sprintf", "vsprintf", "snprintf", "vsnprintf"};
    if (strncmp(w, "gdl_ds_", 7) == 0)
        w += 7; /* the data stubs' alternate names for the C library's */
    for (size_t i = 0; i < (cz.model >= 2 ? sizeof names / sizeof names[0] : 3); i++)
        if (strncmp(w, names[i], strlen(names[i])) == 0)
            return 1;
    return 0;
}

static int cz_tracked_pc(uint64_t pc, uint64_t c1, uint64_t c2)
{
    char w[300], f[400];
    cz_where(pc, w, sizeof w, f, sizeof f);
    if (cz_wrapped(w) || cz_tracked_file(f))
        return 1;
    if (cz.model < 2)
        return 0;
    /* Inside the C library: one of the wrapped calls up the stack. */
    cz_where(c1, w, sizeof w, f, sizeof f);
    if (cz_wrapped(w))
        return 1;
    cz_where(c2, w, sizeof w, f, sizeof f);
    return cz_wrapped(w);
}

/* At a dirty save: a cold page only untracked code wrote, which now
 * differs from the base, is one the tracker would have missed. */
static void cz_check_misses(void)
{
    if (!cz.on || !cz.wr || !dz.ok)
        return;
    for (uint32_t p = 0; p < dz.npages && p < cz.wr_cap; p++)
        if (cz.wr[p] == 1 && !dz.hot[p] && !(cz.model >= 3 && (wt_marked(dz.addr[p]) ||
                                                                wt_marked(dz.addr[p] + dz.len[p] - 1))) &&
            page_differs(p)) {
            CzRec *c = &cz.rec[cz.who[p]];
            if (!c->misses++) {
                const unsigned char *x = (const unsigned char *)dz.addr[p], *y = dz.base + dz.off[p];
                size_t at = 0;
                while (at < dz.len[p] && (x[at] == y[at] || in_hole(dz.addr[p] + at)))
                    at++;
                c->miss_addr = dz.addr[p] + at;
                c->miss_frame = gdl_clock_frame();
            }
        }
}

void gdl_wt_mark(void *p, unsigned long n); /* netstate_track.c */

/* GDL_WT_CENSUS=4: the OS pages logged in this interval (one bit each). */
static unsigned char *cz_lg[2];
static size_t cz_lg_cap[2];

static int cz_logged(uintptr_t a)
{
    size_t pg;
    int k = cz_span_of(a, &pg);
    return k >= 0 && cz_lg[k] && cz_lg[k][pg];
}

static void cz_set_logged(uintptr_t a)
{
    size_t pg;
    int k = cz_span_of(a, &pg);
    if (k >= 0 && cz_lg[k])
        cz_lg[k][pg] = 1;
}

/* The store's record (found or added), or -1. */
static int cz_record(PEXCEPTION_POINTERS e, uintptr_t a)
{
    uint64_t c1, c2;
    int other = GetCurrentThreadId() != cz.main_thread, r;
    cz.events++;
    cz_callers(e->ContextRecord, &c1, &c2);
    for (r = 0; r < cz.nrec; r++)
        if (cz.rec[r].pc == e->ContextRecord->Rip && cz.rec[r].caller == c1 && cz.rec[r].phase == cz.phase &&
            cz.rec[r].other_thread == other)
            break;
    if (r == cz.nrec) {
        CzRec *n;
        if (cz.nrec >= (int)(sizeof cz.rec / sizeof cz.rec[0])) {
            cz.dropped++;
            return -1;
        }
        n = &cz.rec[cz.nrec++];
        memset(n, 0, sizeof *n);
        n->pc = e->ContextRecord->Rip;
        n->caller = c1;
        n->caller2 = c2;
        n->phase = cz.phase;
        n->other_thread = other;
        n->first_addr = a;
        n->first_frame = gdl_clock_frame();
        /* Only the game's thread is tracked (netstate_track.c's wt_main):
         * the sound engine's thread writes the sound side. */
        n->tracked = !other && cz_tracked_pc(n->pc, n->caller, n->caller2);
    }
    cz.rec[r].count++;
    return r;
}

static LONG CALLBACK cz_handler(PEXCEPTION_POINTERS e)
{
    DWORD code = e->ExceptionRecord->ExceptionCode;
    DWORD old;

    if (code == EXCEPTION_SINGLE_STEP && cz_pending) {
        uintptr_t pgaddr = cz_pending;
        size_t pg;
        int k = cz_span_of(pgaddr, &pg);
        cz_pending = 0;
        EnterCriticalSection(&cz.lock);
        if (k >= 0 && !cz.prot[k][pg] && (cz.model >= 4 ? !cz_logged(pgaddr) : cz_wanted(pgaddr))) {
            VirtualProtect((void *)pgaddr, 4096, PAGE_READONLY, &old);
            cz.prot[k][pg] = 1;
        }
        LeaveCriticalSection(&cz.lock);
        e->ContextRecord->EFlags &= ~0x100u;
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    if (code != EXCEPTION_ACCESS_VIOLATION || e->ExceptionRecord->NumberParameters < 2 ||
        e->ExceptionRecord->ExceptionInformation[0] != 1)
        return EXCEPTION_CONTINUE_SEARCH;
    {
        uintptr_t a = (uintptr_t)e->ExceptionRecord->ExceptionInformation[1];
        uintptr_t pgaddr = a & ~(uintptr_t)4095;
        size_t pg;
        int k = cz_span_of(a, &pg);
        int64_t p;
        if (k < 0 || !cz.prot[k][pg])
            return EXCEPTION_CONTINUE_SEARCH;
        EnterCriticalSection(&cz.lock);
        cz.faults++;
        VirtualProtect((void *)pgaddr, 4096, PAGE_READWRITE, &old);
        cz.prot[k][pg] = 0;
        if (cz.model >= 4) {
            /* Undo slots (GDL_WT_CENSUS=4): a store the tracker sees logs
             * the page before it (as the hook would) and the page stays
             * open for the interval; any other runs alone and the page
             * closes again, so a later tracked store logs it then. */
            int r = cz_record(e, a);
            int tracked = r >= 0 && cz.rec[r].tracked;
            if (tracked) {
                gdl_wt_mark((void *)a, 1);
                cz_set_logged(pgaddr);
                LeaveCriticalSection(&cz.lock);
                return EXCEPTION_CONTINUE_EXECUTION;
            }
            LeaveCriticalSection(&cz.lock);
            cz_pending = pgaddr;
            e->ContextRecord->EFlags |= 0x100u;
            return EXCEPTION_CONTINUE_EXECUTION;
        }
        p = cz_dz_page(a);
        if (p >= 0 && !dz.hot[p] && cz.wr[p] != 2) {
            uint64_t c1, c2;
            int other = GetCurrentThreadId() != cz.main_thread, r;
            cz.events++;
            cz_callers(e->ContextRecord, &c1, &c2);
            for (r = 0; r < cz.nrec; r++)
                if (cz.rec[r].pc == e->ContextRecord->Rip && cz.rec[r].caller == c1 && cz.rec[r].phase == cz.phase &&
                    cz.rec[r].other_thread == other)
                    break;
            if (r == cz.nrec && cz.nrec < (int)(sizeof cz.rec / sizeof cz.rec[0])) {
                CzRec *n = &cz.rec[cz.nrec++];
                memset(n, 0, sizeof *n);
                n->pc = e->ContextRecord->Rip;
                n->caller = c1;
                n->caller2 = c2;
                n->phase = cz.phase;
                n->other_thread = other;
                n->first_addr = a;
                n->first_frame = gdl_clock_frame();
                /* GDL_WT_CENSUS=1: the tracker as built so far (armed for
                 * the logic, code/game instrumented); 2: armed all frame,
                 * every game source instrumented. */
                n->tracked = (cz.model >= 2 || (cz.phase >= CZ_LOGIC && cz.phase <= CZ_GAME)) && !other &&
                             cz_tracked_pc(n->pc, n->caller, n->caller2);
            }
            if (r < cz.nrec) {
                cz.rec[r].count++;
                if (cz.rec[r].tracked) {
                    cz.wr[p] = 2;
                    if (cz.model >= 3)
                        for (int w = 0; w < 2; w++)
                            if (wt.bits[w] && a >= wt.lo[w] && a < wt.hi[w])
                                wt.bits[w][(a - wt.lo[w]) >> 12] = 1;
                } else if (!cz.wr[p]) {
                    cz.wr[p] = 1;
                    cz.who[p] = r;
                }
            } else {
                cz.dropped++;
            }
        }
        LeaveCriticalSection(&cz.lock);
        /* This one store runs; the page goes back to read-only after it
         * while it still covers a cold page not written yet. */
        cz_pending = pgaddr;
        e->ContextRecord->EFlags |= 0x100u;
        return EXCEPTION_CONTINUE_EXECUTION;
    }
}

static void cz_unprotect_all(void)
{
    DWORD old;
    for (int k = 0; k < 2; k++)
        for (size_t i = 0; cz.prot[k] && i < cz.npg[k];) {
            size_t j = i;
            if (!cz.prot[k][i]) {
                i++;
                continue;
            }
            while (j < cz.npg[k] && cz.prot[k][j])
                cz.prot[k][j++] = 0;
            VirtualProtect((void *)(cz.lo[k] + i * 4096u), (j - i) * 4096u, PAGE_READWRITE, &old);
            i = j;
        }
}

static void cz_pause(void)
{
    if (!cz.on)
        return;
    EnterCriticalSection(&cz.lock);
    cz_unprotect_all();
    LeaveCriticalSection(&cz.lock);
}

/* file.c, before a disc read into the game's memory: the kernel's write
 * into a read-only page would fail the read, not fault. The tracker marks
 * these itself (fread_mark). */
extern void (*gdl_disc_fread_pre_hook)(void *buf, size_t n);

static void cz_before_read(void *buf, size_t n)
{
    DWORD old;
    if (!cz.on || !n)
        return;
    EnterCriticalSection(&cz.lock);
    for (uintptr_t a = (uintptr_t)buf & ~(uintptr_t)4095; a < (uintptr_t)buf + n; a += 4096) {
        size_t pg;
        int k = cz_span_of(a, &pg);
        int64_t p;
        if (k >= 0 && cz.prot[k][pg]) {
            VirtualProtect((void *)a, 4096, PAGE_READWRITE, &old);
            cz.prot[k][pg] = 0;
        }
        p = cz.model >= 4 ? -1 : cz_dz_page(a);
        if (p >= 0 && cz.wr)
            cz.wr[p] = 2; /* the tracker's fread_mark */
        for (int w = 0; cz.model >= 3 && w < 2; w++)
            if (wt.bits[w] && a >= wt.lo[w] && a < wt.hi[w])
                wt.bits[w][(a - wt.lo[w]) >> 12] = 1;
        if (cz.model >= 4) {
            gdl_wt_mark((void *)(a > (uintptr_t)buf ? a : (uintptr_t)buf), 1);
            cz_set_logged(a);
        }
    }
    LeaveCriticalSection(&cz.lock);
}

/* GDL_WT_CENSUS=4, after an undo save or restore (a new interval): every
 * OS page of the game's data, bss and pool, read-only, none logged. */
static void cz_undo_protect(void)
{
    DWORD old;
    if (!cz.on || cz.model < 4)
        return;
    EnterCriticalSection(&cz.lock);
    cz_unprotect_all();
    for (int k = 0; k < 2; k++) {
        uintptr_t lo = wt.lo[k] & ~(uintptr_t)4095, hi = (wt.hi[k] + 4095) & ~(uintptr_t)4095;
        if (!wt.bits[k] || hi <= lo)
            continue;
        if (cz.lo[k] != lo || cz.npg[k] != (hi - lo) >> 12) {
            free(cz.prot[k]);
            cz.lo[k] = lo;
            cz.npg[k] = (hi - lo) >> 12;
            cz.prot[k] = (unsigned char *)calloc(cz.npg[k], 1);
        }
        if (cz.npg[k] > cz_lg_cap[k]) {
            free(cz_lg[k]);
            cz_lg[k] = (unsigned char *)calloc(cz.npg[k], 1);
            cz_lg_cap[k] = cz_lg[k] ? cz.npg[k] : 0;
        }
        if (cz_lg[k])
            memset(cz_lg[k], 0, cz_lg_cap[k]);
    }
    for (int i = 0; i < dz.nreg; i++) {
        uintptr_t a, e;
        size_t pa, pe;
        int k;
        if (dz.reg[i].kind == GDL_NET_REGION_HOST)
            continue;
        a = (uintptr_t)dz.reg[i].addr & ~(uintptr_t)4095;
        e = ((uintptr_t)dz.reg[i].addr + dz.reg[i].len + 4095) & ~(uintptr_t)4095;
        if ((k = cz_span_of(a, &pa)) < 0 || cz_span_of(e - 1, &pe) != k)
            continue;
        if (VirtualProtect((void *)a, e - a, PAGE_READONLY, &old))
            memset(cz.prot[k] + pa, 1, pe - pa + 1);
    }
    cz.phase = CZ_FRAME_END;
    LeaveCriticalSection(&cz.lock);
}

/* After a dirty save: every OS page under a cold page of the spans, read-only. */
static void cz_protect(void)
{
    DWORD old;
    if (!cz.on || !dz.ok)
        return;
    EnterCriticalSection(&cz.lock);
    cz_unprotect_all();
    for (int k = 0; k < 2; k++) {
        /* The tracker's spans (wt_setup): the image's data and bss; the pool. */
        uintptr_t lo = UINTPTR_MAX, hi = 0;
        for (int i = 0; i < dz.nreg; i++) {
            int img = dz.reg[i].kind == GDL_NET_REGION_DATA || dz.reg[i].kind == GDL_NET_REGION_BSS;
            int pool = dz.reg[i].kind == GDL_NET_REGION_POOL || dz.reg[i].kind == GDL_NET_REGION_POOL_HI;
            if (k == 0 ? !img : !pool)
                continue;
            if ((uintptr_t)dz.reg[i].addr < lo)
                lo = (uintptr_t)dz.reg[i].addr;
            if ((uintptr_t)dz.reg[i].addr + dz.reg[i].len > hi)
                hi = (uintptr_t)dz.reg[i].addr + dz.reg[i].len;
        }
        lo &= ~(uintptr_t)4095;
        hi = (hi + 4095) & ~(uintptr_t)4095;
        if (hi <= lo)
            continue;
        if (cz.lo[k] != lo || cz.npg[k] != (hi - lo) >> 12) {
            free(cz.prot[k]);
            cz.lo[k] = lo;
            cz.npg[k] = (hi - lo) >> 12;
            cz.prot[k] = (unsigned char *)calloc(cz.npg[k], 1);
        }
    }
    if (dz.npages > cz.wr_cap) {
        free(cz.wr);
        free(cz.who);
        cz.wr_cap = dz.npages + 1024;
        cz.wr = (unsigned char *)calloc(cz.wr_cap, 1);
        cz.who = (int *)calloc(cz.wr_cap, sizeof(int));
    }
    if (!cz.wr || !cz.who) {
        LeaveCriticalSection(&cz.lock);
        return;
    }
    memset(cz.wr, 0, dz.npages);
    for (uint32_t p = 0; p < dz.npages; p++) {
        uintptr_t a, e;
        if (dz.hot[p])
            continue;
        a = dz.addr[p] & ~(uintptr_t)4095;
        e = dz.addr[p] + dz.len[p];
        for (; a < e; a += 4096) {
            size_t pg;
            int k = cz_span_of(a, &pg);
            if (k < 0 || cz.prot[k][pg])
                continue;
            if (VirtualProtect((void *)a, 4096, PAGE_READONLY, &old))
                cz.prot[k][pg] = 1;
        }
    }
    cz.phase = CZ_FRAME_END;
    LeaveCriticalSection(&cz.lock);
}

/* GDL_WT_CENSUS=3: the draw's own files (src/game/CMakeLists.txt's
 * GDL_WRITE_TRACK_DRAW list), left out of the tracker. */
static int gdl_wt_draw_file(const char *f)
{
    static const char *const draw[] = {"pb_objregs", "pb_objects.c", "mb_blit_draw.cpp", "pb_texture", "pb_dma.c", "pb_render.c", "pb_geom.c", "pb_blit.c", "pb_text.c", "pb_frame", "pb_screen.c"};
    const char *b = strrchr(f, '\\');
    b = b ? b + 1 : f;
    for (size_t i = 0; i < sizeof draw / sizeof draw[0]; i++)
        if (strncmp(b, draw[i], strlen(draw[i])) == 0)
            return 1;
    return 0;
}

/* What the Switch's tracker instruments (src/game/CMakeLists.txt). */
static int cz_tracked_file(const char *f)
{
    static const char *const units[] = {"\\code\\game\\", "/code/game/", "fakelib_folded.c", "fakelib_files.c",
                                        "fatal_log.c", "g3d_pads.c", "model_expand.c", "netstate_mark.c",
                                        "player_watch.c", "gfx_menu.c", "buttons_menu.c", "game_wide.c",
                                        "wide_hold.c", "\\xdk\\xapi\\", "/xdk/xapi/"};
    for (size_t i = 0; i < sizeof units / sizeof units[0]; i++)
        if (strstr(f, units[i]))
            return 1;
    /* the decomp's headers: what they define is compiled into game sources */
    if (cz.model >= 2 && (strstr(f, "\\decomp\\include\\") || strstr(f, "\\gen\\include\\")))
        return 1;
    if (cz.model >= 2 && (strstr(f, "\\gen\\src\\") || strstr(f, "/gen/src/")))
        return cz.model == 2 || !gdl_wt_draw_file(f);
    return 0;
}

static void cz_where(uint64_t pc, char *out, size_t n, char *file, size_t fn)
{
    union {
        SYMBOL_INFO s;
        char b[sizeof(SYMBOL_INFO) + 256];
    } u;
    DWORD64 disp = 0;
    DWORD d32 = 0;
    IMAGEHLP_LINE64 line;
    char tmp[8];

    sym_at(0, tmp, sizeof tmp); /* SymInitialize */
    out[0] = 0;
    file[0] = 0;
    memset(&u, 0, sizeof u);
    u.s.SizeOfStruct = sizeof(SYMBOL_INFO);
    u.s.MaxNameLen = 255;
    if (SymFromAddr(GetCurrentProcess(), pc, &disp, &u.s))
        snprintf(out, n, "%s+0x%llX", u.s.Name, (unsigned long long)disp);
    else
        snprintf(out, n, "0x%llX", (unsigned long long)pc);
    memset(&line, 0, sizeof line);
    line.SizeOfStruct = sizeof line;
    if (SymGetLineFromAddr64(GetCurrentProcess(), pc, &d32, &line))
        snprintf(file, fn, "%s:%lu", line.FileName, (unsigned long)line.LineNumber);
}

static int cz_by_count(const void *a, const void *b)
{
    const CzRec *x = (const CzRec *)a, *y = (const CzRec *)b;
    return x->misses < y->misses ? 1 : x->misses > y->misses ? -1 : 0;
}

static void cz_summary(void)
{
    unsigned long long miss = 0;
    EnterCriticalSection(&cz.lock);
    cz_unprotect_all();
    cz.on = 0;
    LeaveCriticalSection(&cz.lock);
    qsort(cz.rec, cz.nrec, sizeof cz.rec[0], cz_by_count);
    {
        unsigned long long untracked = 0;
        int writers = 0;
        for (int r = 0; r < cz.nrec; r++) {
            untracked += cz.rec[r].tracked ? 0 : cz.rec[r].count;
            miss += cz.rec[r].misses;
            writers += cz.rec[r].misses > 0;
        }
        printf("gdl: wt census: %llu stores to cold pages seen (%llu faults, %d store sites%s), %llu untracked; "
               "%llu pages the tracker would miss, from %d store sites:\n",
               cz.events, cz.faults, cz.nrec, cz.dropped ? ", some dropped" : "", untracked, miss, writers);
    }
    for (int r = 0; r < cz.nrec; r++) {
        CzRec *c = &cz.rec[r];
        char w[300], wf[400], c1[300], c1f[400], c2[300], c2f[400], at[300];
        if (cz.model >= 4 ? c->tracked : !c->misses)
            continue; /* model 4: every untracked store site, with its first address */
        if (cz.model >= 4) {
            cz_where(c->pc, w, sizeof w, wf, sizeof wf);
            cz_where(c->caller, c1, sizeof c1, c1f, sizeof c1f);
            printf("gdl: wt census: untracked %6llu %-10s%s %s <- %s; first at frame %llu, %p\n", c->count,
                   cz_phase_name[c->phase], c->other_thread ? " (other thread)" : "", w, c1, c->first_frame,
                   (void *)c->first_addr);
            continue;
        }
        cz_where(c->pc, w, sizeof w, wf, sizeof wf);
        cz_where(c->caller, c1, sizeof c1, c1f, sizeof c1f);
        cz_where(c->caller2, c2, sizeof c2, c2f, sizeof c2f);
        printf("gdl: wt census: MISS %5llu %-10s%s %s [%s] <- %s [%s] <- %s [%s]; first at frame %llu,%s\n", c->misses,
               cz_phase_name[c->phase], c->other_thread ? " (other thread)" : "", w, wf, c1, c1f, c2, c2f,
               c->miss_frame, sym_at(c->miss_addr, at, sizeof at));
    }
    fflush(stdout);
}

static void cz_setup(void)
{
    const char *e = getenv("GDL_WT_CENSUS");
    if (!e || atoi(e) <= 0)
        return;
    InitializeCriticalSection(&cz.lock);
    cz.main_thread = GetCurrentThreadId();
    cz.model = atoi(e);
    wt_emulated = cz.model >= 3;
    undo_force_off = cz.model == 3; /* model 3: the dirty slots trust the marks */
    AddVectoredExceptionHandler(1, cz_handler);
    gdl_disc_fread_pre_hook = cz_before_read;
    cz.on = 1;
    atexit(cz_summary);
    printf("gdl: wt census: on (first writes to cold pages, by writer)\n");
    fflush(stdout);
}

static void cz_mark(int where)
{
    if (cz.on)
        cz.phase = where == 3 ? CZ_DRAW : where + 1;
}
#else
static void cz_protect(void) {}
static void cz_pause(void) {}
static void cz_undo_protect(void) {}
static void cz_check_misses(void) {}
static void cz_setup(void) {}
static void cz_mark(int where) { (void)where; }
#endif

/* GDL_WT_VERIFY=1 (a GDL_WRITE_TRACK build): the cold pages the tracker
 * didn't mark are compared with the base as well, the exact check as the
 * referee; each that differs is a page the tracker missed, listed with what
 * lies there. */
static int wt_verify = -1;
static unsigned long long wt_misses, wt_miss_pages_seen;

static void wt_verify_summary(void)
{
    printf("gdl: wt verify: %llu pages the tracker missed (of %llu cold pages compared)\n", wt_misses,
           wt_miss_pages_seen);
    fflush(stdout);
}


/* ---- Undo slots (a write tracker's undo log, netstate_track.c) ----------- *
 *
 * With the write tracker (a GDL_WRITE_TRACK build, or the census's
 * emulation of one) and GDL_WT_UNDO (on unless 0), the dirty-page slots
 * become undo slots: the tracker copies each page of the game's data, bss
 * and pool aside before its first store in an interval, a save only closes
 * the interval (and copies the host heap blocks and the platform part),
 * and a restore puts back every page logged since, newest first. Nothing
 * is compared and no page stays hot. GDL_WT_UNDO_MB sizes the log (64). */
int gdl_wt_undo_start(size_t cap_bytes);
void gdl_wt_undo_stop(void);
uint32_t gdl_wt_undo_cut(void);
int gdl_wt_undo_back(uint32_t id, void (*put)(uintptr_t page, const void *data));
int gdl_wt_undo_has(uint32_t id);
void gdl_wt_undo_stats(unsigned long long *logged, unsigned long long *lost);

static struct {
    int want;          /* -1 not read yet */
    int ok;
    unsigned gen;
    void *pool;
    size_t himem;
    unsigned setups;
    char *data, *bss;
    unsigned long long saves, restores, refused;
} ud = {-1};

int gdl_wp_on(void);
int gdl_wp_set_regions(const GdlNetRegion *r, int n);
void gdl_wp_interval(void);
void gdl_wp_interval_held(void);
void gdl_wp_open_all_held(void);
void gdl_wp_open_range_held(uintptr_t a, size_t n);
/* GDL_WT_OPEN_ALL=1: a restore opens every page first, as before (A/B). */
static int wp_open_all = -1;
void gdl_wp_lock(void);
void gdl_wp_unlock(void);

static int undo_mode(void)
{
    if (ud.want < 0) {
        const char *e = getenv("GDL_WT_UNDO");
        ud.want = !(e && atoi(e) == 0);
    }
    return ud.want && !undo_force_off && gdl_netstate_tracked();
}

/* The layout the log was started for still holds: the same pool, no model
 * set up since (a load), the same top part. */
static int undo_fits(void)
{
    return ud.ok && ud.pool == (void *)lbl_00B89168 && ud.himem == (size_t)himem_alloced &&
           ud.setups == gdl_model_setups;
}

static void cz_undo_protect(void);

static int undo_begin(void)
{
    const char *mb = getenv("GDL_WT_UNDO_MB");
    size_t cap = (size_t)(mb && atoi(mb) > 0 ? atoi(mb) : 64) << 20;
    ud.ok = 0;
    dz.nreg = dirty_regions(dz.reg); /* the regions put() clips to */
    wt_setup();
    if (!wt.bits[0] || !wt.bits[1] || gdl_wt_undo_start(cap) != 0) {
        printf("gdl: netstate: no undo log (%u MB)\n", (unsigned)(cap >> 20));
        return 0;
    }
    if (gdl_wp_wanted()) {
        /* Page protection (netstate_wp.c): the regions read-only from now. */
        GdlNetRegion pr[GDL_NET_MAX_REGIONS];
        int np = dz.nreg;
        memcpy(pr, dz.reg, sizeof(GdlNetRegion) * np);
        for (int i = 0; i < np; i++)
            if (pr[i].kind == GDL_NET_REGION_POOL)
                pr[i].len = (size_t)MEM_BYTES; /* the whole pool: its used part grows */
        if (gdl_wp_set_regions(pr, np) != 0) {
            printf("gdl: netstate: page protection couldn't start\n");
            return 0;
        }
        gdl_wp_interval();
    }
    ud.pool = (void *)lbl_00B89168;
    ud.himem = (size_t)himem_alloced;
    ud.setups = gdl_model_setups;
    ud.gen++;
    ud.ok = 1;
    for (int i = 0; i < GDL_NET_RING; i++)
        ring[i].valid = 0;
    return 1;
}

/* A page from the log, back into the game's regions around the holes. */
static void undo_put(uintptr_t page, const void *data)
{
    for (int i = 0; i < dz.nreg; i++) {
        uintptr_t lo = (uintptr_t)dz.reg[i].addr, hi = lo + dz.reg[i].len, a, b;
        if (dz.reg[i].kind == GDL_NET_REGION_HOST)
            continue;
        a = page > lo ? page : lo;
        b = page + 4096 < hi ? page + 4096 : hi;
        if (a < b && !wp_open_all)
            gdl_wp_open_range_held(a, b - a);
        if (a < b)
            copy_around_holes((void *)a, (const unsigned char *)data + (a - page), a, b - a);
    }
}

/* GDL_WT_VERIFY with undo slots (pc64): each save also takes a full
 * snapshot, and each restore is compared with it (the referee). */
static unsigned char *uv_buf[GDL_NET_RING], *uv_tmp;
static size_t uv_len[GDL_NET_RING], uv_cap[GDL_NET_RING], uv_tmp_cap;
static unsigned long long uv_checked, uv_bad;

static void uv_summary(void)
{
    printf("gdl: wt verify: %llu undo restores compared with full snapshots, %llu differ\n", uv_checked, uv_bad);
    fflush(stdout);
}

static int uv_on(void)
{
    static int on = -1;
    if (on < 0) {
        const char *v = getenv("GDL_WT_VERIFY");
        on = v && atoi(v) > 0;
        if (on)
            atexit(uv_summary);
    }
    return on;
}

static void uv_save(int slot)
{
    size_t need = gdl_netstate_size();
    if (need > uv_cap[slot]) {
        free(uv_buf[slot]);
        uv_buf[slot] = (unsigned char *)malloc(need);
        uv_cap[slot] = uv_buf[slot] ? need : 0;
    }
    uv_len[slot] = uv_buf[slot] ? gdl_netstate_save(uv_buf[slot], uv_cap[slot]) : 0;
}

static void uv_check(int slot)
{
    size_t need = gdl_netstate_size(), n;
    char why[400];
    if (!uv_len[slot])
        return;
    if (need > uv_tmp_cap) {
        free(uv_tmp);
        uv_tmp = (unsigned char *)malloc(need);
        uv_tmp_cap = uv_tmp ? need : 0;
    }
    if (!uv_tmp || !(n = gdl_netstate_save(uv_tmp, uv_tmp_cap)))
        return;
    uv_checked++;
    snap_len_ok = 1;
    n = snap_diff(uv_buf[slot], uv_tmp, why, sizeof why);
    snap_len_ok = 0;
    if (n) {
        if (uv_bad++ < 40)
            printf("gdl: wt verify: frame %llu: the undo restore differs from the full snapshot:%s\n",
                   (unsigned long long)gdl_clock_frame(), why);
    }
}

/* GDL_WT_STATS=1: where the undo slots' saves and restores spend their
 * time, every 300 saves. */
static uint64_t ticks(void);
static double tick_us(uint64_t t);
static int wts_on = -1;
static uint64_t wts_t[8], wts_n[3], wts_host;
enum { WTS_HOST, WTS_CUT, WTS_SAVE, WTS_OPEN, WTS_BACK, WTS_RHOST, WTS_RIV, WTS_RESTORE };

static uint64_t wts_now(void)
{
    if (wts_on < 0) {
        const char *e = getenv("GDL_WT_STATS");
        wts_on = e && atoi(e) > 0;
    }
    return wts_on ? ticks() : 0;
}

static void wts_report(void)
{
    double f = tick_us(1000000) / 1000.0 / 1000000.0;
    unsigned long long logged = 0, lost = 0, faults = 0, foreign = 0;
    static unsigned long long logged0, faults0;
    void gdl_wp_stats(unsigned long long *faults, unsigned long long *foreign);
    gdl_wt_undo_stats(&logged, &lost);
    gdl_wp_stats(&faults, &foreign);
    printf("gdl: wt stats: %llu saves: %.3f ms each (host blocks %.3f, %.0f KB; cut and protection %.3f); "
           "%llu restores: %.3f ms each (opening %.3f, pages back %.3f, host blocks %.3f, new interval %.3f); "
           "%.1f pages logged and %.1f faults a save\n",
           (unsigned long long)wts_n[0], wts_t[WTS_SAVE] * f / (wts_n[0] ? wts_n[0] : 1),
           wts_t[WTS_HOST] * f / (wts_n[0] ? wts_n[0] : 1), wts_host / 1024.0 / (wts_n[0] ? wts_n[0] : 1),
           wts_t[WTS_CUT] * f / (wts_n[0] ? wts_n[0] : 1), (unsigned long long)wts_n[1],
           wts_t[WTS_RESTORE] * f / (wts_n[1] ? wts_n[1] : 1), wts_t[WTS_OPEN] * f / (wts_n[1] ? wts_n[1] : 1),
           wts_t[WTS_BACK] * f / (wts_n[1] ? wts_n[1] : 1), wts_t[WTS_RHOST] * f / (wts_n[1] ? wts_n[1] : 1),
           wts_t[WTS_RIV] * f / (wts_n[1] ? wts_n[1] : 1), (double)(logged - logged0) / (wts_n[0] ? wts_n[0] : 1),
           (double)(faults - faults0) / (wts_n[0] ? wts_n[0] : 1));
    logged0 = logged;
    faults0 = faults;
    memset(wts_t, 0, sizeof wts_t);
    memset(wts_n, 0, sizeof wts_n);
    wts_host = 0;
    fflush(stdout);
}

static int undo_save(int slot, int flags)
{
    uint64_t w0 = wts_now(), w1;
    Slot *s = &ring[slot];
    size_t host = 0;
    (void)flags;
    cz_pause();
    if (!undo_fits() && !undo_begin())
        return -1;
    dz.nreg = dirty_regions(dz.reg); /* the pool's used part grows */
    s->valid = 0;
    for (int i = 0; i < dz.nreg; i++)
        if (dz.reg[i].kind == GDL_NET_REGION_HOST)
            host += dz.reg[i].len;
    if (!slot_room(s, (uint32_t)(host / PAGE + 1)))
        return -1;
    w1 = wts_now();
    {
        size_t at = 0;
        for (int i = 0; i < dz.nreg; i++)
            if (dz.reg[i].kind == GDL_NET_REGION_HOST) {
                memcpy(s->data + at, dz.reg[i].addr, dz.reg[i].len);
                at += dz.reg[i].len;
            }
    }
    if (wts_on > 0) {
        uint64_t w2 = wts_now();
        wts_t[WTS_HOST] += w2 - w1;
        wts_host += host;
        w1 = w2;
    }
    if (gdl_wp_on()) {
        /* The cut and the new interval's protection at once: no store
         * between them goes unlogged. */
        gdl_wp_lock();
        s->seq = gdl_wt_undo_cut();
        gdl_wp_interval_held();
        gdl_wp_unlock();
    } else {
        s->seq = gdl_wt_undo_cut();
    }
    if (wts_on > 0)
        wts_t[WTS_CUT] += wts_now() - w1;
    s->gen = ud.gen;
    s->npages = 0;
    s->port_len = (uint32_t)port_save(s->port);
    s->frame = gdl_clock_frame();
    s->valid = 1;
    ud.saves++;
    if (uv_on())
        uv_save(slot);
    cz_undo_protect();
    if (wts_on > 0) {
        wts_t[WTS_SAVE] += wts_now() - w0;
        if (++wts_n[0] >= 300)
            wts_report();
    }
    return 0;
}

static int undo_restore(int slot, int flags)
{
    uint64_t w0, w1;
    Slot *s = &ring[slot];
    cz_pause();
    if (!s->valid || s->gen != ud.gen || !undo_fits() || !gdl_wt_undo_has(s->seq)) {
        dz.why = !s->valid ? "slot dropped" : s->gen != ud.gen || !undo_fits() ? "a new layout since" : "the undo log is gone";
        ud.refused++;
        cz_undo_protect();
        return GDL_NET_REFUSED;
    }
    keep_take();
    w0 = wts_now();
    if (wp_open_all < 0) {
        const char *e = getenv("GDL_WT_OPEN_ALL");
        wp_open_all = e && atoi(e) > 0;
    }
    if (gdl_wp_on()) {
        gdl_wp_lock();
        /* The pages go back by plain copies: undo_put opens each it puts
         * back (and keep_put's fields below), or all of them at once. */
        if (wp_open_all)
            gdl_wp_open_all_held();
        if (wts_on > 0) {
            w1 = wts_now();
            wts_t[WTS_OPEN] += w1 - w0;
        }
        gdl_wt_undo_back(s->seq, undo_put);
        gdl_wp_unlock();
    } else {
        w1 = w0;
        gdl_wt_undo_back(s->seq, undo_put);
    }
    if (wts_on > 0) {
        uint64_t w2 = wts_now();
        wts_t[WTS_BACK] += w2 - w1;
        w1 = w2;
    }
    {
        size_t at = 0;
        for (int i = 0; i < dz.nreg; i++)
            if (dz.reg[i].kind == GDL_NET_REGION_HOST) {
                copy_around_holes(dz.reg[i].addr, s->data + at, (uintptr_t)dz.reg[i].addr, dz.reg[i].len);
                at += dz.reg[i].len;
            }
    }
    if (gdl_wp_on() && !wp_open_all) {
        gdl_wp_lock();
        for (int i = 0; i < keep.n; i++)
            gdl_wp_open_range_held((uintptr_t)keep.f[i], sizeof *keep.f[i]);
        gdl_wp_unlock();
    }
    keep_put();
    if (!(flags & GDL_NET_MEMORY_ONLY)) {
        port_restore(s->port, s->port_len, 1);
        gdl_clock_set_frame(s->frame);
    }
    ud.restores++;
    if (wts_on > 0) {
        uint64_t w2 = wts_now();
        wts_t[WTS_RHOST] += w2 - w1;
        w1 = w2;
    }
    gdl_wp_interval(); /* the new interval, from the restored state */
    if (wts_on > 0) {
        uint64_t w2 = wts_now();
        wts_t[WTS_RIV] += w2 - w1;
        wts_t[WTS_RESTORE] += w2 - w0;
        wts_n[1]++;
    }
    if (uv_on())
        uv_check(slot);
    cz_undo_protect();
    return 0;
}

int gdl_netstate_dsave(int slot, int flags)
{
    Slot *s;
    uint32_t todo;

    if (slot < 0 || slot >= GDL_NET_RING)
        return -1;
    gdl_owner_keep(slot);
    if (undo_mode())
        return undo_save(slot, flags);
    cz_pause();
    if (layout_fits())
        cz_check_misses();
    if (!layout_fits() && !dirty_rebuild())
        return -1;
    s = &ring[slot];
    s->valid = 0;
    dz.seq++;
    /* The cold pages' share, before the copy, so pages found written now
     * go into this slot too. */
    /* With the write tracker every cold page's mark is read: exact, and no
     * slot is in doubt (a page first written after a slot was saved was the
     * base's until then). */
    if (wt.bits[0] && wt.bits[1]) {
        if (wt_verify < 0) {
            const char *v = getenv("GDL_WT_VERIFY");
            wt_verify = v && atoi(v) > 0;
            if (wt_verify)
                atexit(wt_verify_summary);
        }
        for (uint32_t p = 0; p < dz.npages; p++) {
            if (dz.hot[p])
                continue;
            if (wt_marked(dz.addr[p]) || wt_marked(dz.addr[p] + dz.len[p] - 1)) {
                promote(p, slot, 1);
            } else if (wt_verify) {
                wt_miss_pages_seen++;
                if (page_differs(p)) {
                    char sym[300];
                    size_t at = 0;
                    const unsigned char *x = (const unsigned char *)dz.addr[p], *y = dz.base + dz.off[p];
                    while (at < dz.len[p] && (x[at] == y[at] || in_hole(dz.addr[p] + at)))
                        at++;
                    wt_misses++;
                    printf("gdl: wt verify: frame %llu: a page the tracker missed, first change at %p%s\n",
                           (unsigned long long)gdl_clock_frame(), (void *)(dz.addr[p] + at),
                           sym_at(dz.addr[p] + at, sym, sizeof sym));
                    promote(p, slot, 0);
                }
            }
        }
        flags |= GDL_NET_NO_CHECK;
    }
    todo = (flags & GDL_NET_NO_CHECK) ? 0 : dz.check <= 1 ? dz.npages : (dz.npages + dz.check - 1) / dz.check;
    for (uint32_t k = 0; k < todo && k < dz.npages; k++) {
        uint32_t p = dz.cursor;
        dz.cursor = dz.cursor + 1 < dz.npages ? dz.cursor + 1 : 0;
        if (dz.hot[p])
            continue;
        if (memcmp((const void *)dz.addr[p], dz.base + dz.off[p], dz.len[p]) != 0)
            promote(p, slot, 0);
        else
            dz.seen[p] = dz.seq;
    }
    if (!slot_room(s, dz.nhot))
        return -1;
    for (uint32_t i = 0; i < dz.nhot; i++) {
        uint32_t p = dz.hot_list[i];
        s->idx[i] = p;
        memcpy(s->data + (size_t)i * PAGE, (const void *)dz.addr[p], dz.len[p]);
    }
    s->npages = dz.nhot;
    s->port_len = (uint32_t)port_save(s->port);
    s->frame = gdl_clock_frame();
    s->gen = dz.gen;
    s->seq = dz.seq;
    s->valid = 1;
    cz_protect();
    return 0;
}

/* Drops a slot (rollback.c: a frame of a timeline gone back from). */
void gdl_netstate_ddrop(int slot)
{
    if (slot >= 0 && slot < GDL_NET_RING)
        ring[slot].valid = 0;
}

/* The frame (gdl_clock_frame) a slot was saved at; 0 when it holds none. */
uint64_t gdl_netstate_dslot_frame(int slot)
{
    if (slot < 0 || slot >= GDL_NET_RING || !ring[slot].valid)
        return 0;
    return ring[slot].frame;
}

int gdl_netstate_drestore(int slot, int flags)
{
    Slot *s;

    if (slot < 0 || slot >= GDL_NET_RING)
        return -1;
    if (undo_mode()) {
        int why = undo_restore(slot, flags);
        if (!why)
            gdl_owner_back(slot);
        return why;
    }
    s = &ring[slot];
    if (!s->valid || s->gen != dz.gen || !layout_fits()) {
        dz.why = !s->valid ? "slot dropped" : s->gen != dz.gen ? "a new base since" : dz.loads != gdl_model_setups ? "a model set up since" : "the pool outgrew its room";
        return GDL_NET_REFUSED;
    }
    cz_pause();
    if (++dz.stamp_now == 0) {
        memset(dz.stamp, 0, dz.npages * sizeof *dz.stamp);
        dz.stamp_now = 1;
    }
    keep_take();
    for (uint32_t i = 0; i < s->npages; i++) {
        uint32_t p = s->idx[i];
        dz.stamp[p] = dz.stamp_now;
        copy_around_holes((void *)dz.addr[p], s->data + (size_t)i * PAGE, dz.addr[p], dz.len[p]);
    }
    /* Hot since the slot was saved: the base's bytes then. */
    for (uint32_t i = 0; i < dz.nhot; i++) {
        uint32_t p = dz.hot_list[i];
        if (dz.stamp[p] != dz.stamp_now)
            copy_around_holes((void *)dz.addr[p], dz.base + dz.off[p], dz.addr[p], dz.len[p]);
    }
    keep_put();
    if (!(flags & GDL_NET_MEMORY_ONLY)) {
        port_restore(s->port, s->port_len, 1);
        gdl_clock_set_frame(s->frame);
    }
    gdl_owner_back(slot);
    cz_protect();
    return 0;
}

const char *gdl_netstate_dwhy(void)
{
    return dz.why ? dz.why : "";
}

void gdl_netstate_dpages(unsigned *hot, unsigned *tracked)
{
    unsigned t = 0;
    for (uint32_t p = 0; p < dz.npages; p++)
        t += dz.hot[p] != 2;
    *hot = dz.nhot;
    *tracked = t;
}

/* ---- Into another process --------------------------------------------- *
 *
 * A snapshot from another run of the same build: the image and the pool
 * sit elsewhere (ASLR, malloc), so each 8-byte word that pointed into the
 * saver's image or pool is moved by the same distance. A word that looks
 * like a pointer to the saver's other heap blocks (within 64 GB of its
 * pool, outside the image and the pool) can't be moved; it takes this
 * process's own value there, which is right when this process has the same
 * blocks in the same places of the game's data: the same level loaded, as
 * the cross-process test has (docs/netstate.md). */
int gdl_netstate_load(const void *buf, size_t len)
{
    const Header *h = (const Header *)buf;
    const unsigned char *p = (const unsigned char *)buf + sizeof(Header);
    GdlNetRegion live[GDL_NET_MAX_REGIONS];
    int n;
    uintptr_t lo, hi, clo, chi;
    int64_t dimg, dpool;
    size_t total = sizeof(Header);
    int hosts = 0;

    if (len < sizeof(Header) || h->magic != MAGIC || h->version != 2 || h->nregions > GDL_NET_MAX_REGIONS)
        return -1;
    for (uint32_t i = 0; i < h->nregions; i++)
        total += (size_t)h->r[i].len;
    if (total + h->port_len > len)
        return -1;
    n = gdl_netstate_regions(live, GDL_NET_MAX_REGIONS);
    if (!n || !lbl_00B89168 || (uint64_t)MEM_BYTES + himem_alloced != h->pool_len)
        return -3; /* another build, or the pool isn't set up */
    image_range(&lo, &hi, &clo, &chi);
    if ((uint64_t)(hi - lo) != h->img_hi - h->img_lo)
        return -3;
    dimg = (int64_t)(lo - (uintptr_t)h->img_lo);
    dpool = (int64_t)((uintptr_t)lbl_00B89168 - (uintptr_t)h->pool);
    keep_take();
    for (uint32_t i = 0; i < h->nregions; i++) {
        size_t rl = (size_t)h->r[i].len;
        unsigned char *dst = NULL, *tmp;
        uint64_t a = h->r[i].addr;
        const uint64_t *src = (const uint64_t *)p;
        if (h->r[i].kind == GDL_NET_REGION_DATA || h->r[i].kind == GDL_NET_REGION_BSS) {
            for (int j = 0; j < n; j++)
                if (live[j].kind == (int)h->r[i].kind && live[j].len == rl)
                    dst = (unsigned char *)live[j].addr;
        } else if (h->r[i].kind == GDL_NET_REGION_HOST) {
            /* The same block in this process: the same place in the list. */
            int seen = 0;
            for (int j = 0; j < n && !dst; j++)
                if (live[j].kind == GDL_NET_REGION_HOST && seen++ == hosts && live[j].len == rl)
                    dst = (unsigned char *)live[j].addr;
            hosts++;
        } else {
            dst = (unsigned char *)lbl_00B89168 + (a - h->pool);
        }
        if (!dst)
            return -3;
        tmp = (unsigned char *)malloc(rl + 8);
        if (!tmp)
            return -4;
        memcpy(tmp, p, rl);
        for (size_t k = 0; k + 8 <= rl; k += 8) {
            uint64_t v = src[k / 8], w;
            if (v >= h->img_lo && v < h->img_hi)
                v += (uint64_t)dimg;
            else if (v >= h->pool && v < h->pool + h->pool_len)
                v += (uint64_t)dpool;
            else if (!(v & 7) && v > 0xFFFFFFFFull && (v > h->pool ? v - h->pool : h->pool - v) < (1ull << 36)) {
                memcpy(&w, dst + k, 8); /* the saver's heap: this process's own */
                v = w;
            }
            memcpy(tmp + k, &v, 8);
        }
        copy_around_holes(dst, tmp, (uintptr_t)dst, rl);
        free(tmp);
        p += rl;
    }
    keep_put();
    port_restore(p, h->port_len, 0);
    gdl_clock_set_frame(h->frame);
    dz.ok = 0; /* the dirty-page slots start again */
    gdl_owner_forget();
    return 0;
}

/* ---- The bench ------------------------------------------------------- */

static uint64_t ticks(void)
{
#ifdef _WIN32
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return (uint64_t)t.QuadPart;
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
#endif
}

static double tick_us(uint64_t t)
{
#ifdef _WIN32
    static double per_us;
    if (!per_us) {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        per_us = (double)f.QuadPart / 1e6;
    }
    return (double)t / per_us;
#else
    return (double)t / 1000.0;
#endif
}

static void test_setup(const char *e);
static void test_frame(uint64_t frame, int gameplay);
static void test_frame_body(uint64_t frame, int gameplay);
static int test_mode; /* 0 off, 1 sync, 2 rollback */

static int bench = -1;
static unsigned every = 300;
static uint64_t marks[4];
static unsigned marks_seen;
static uint64_t dump_frame, load_frame;
static const char *load_path; /* GDL_NETSTATE_LOAD=F:<file> */
static const char *dump_path;

enum { LOGIC, AUDIO, DRAW, SAVE, RESTORE, DRAWCPU, CPU, WALL, DSAVE, DRESTORE, RSAVE, WITHRB, NSERIES };
static const char *series_name[NSERIES] = {"logic", "sound", "MBEndFrame", "save", "restore",
                                           "MBEndFrame less waits", "frame CPU", "frame wall", "dirty save",
                                           "dirty restore", "replay save", "frame CPU with a k rollback"};
/* GDL_NETSTATE_BENCH=2: the frame as it runs in play, without the full
 * copies. MBEndFrame's interval (mark 3 to the frame end hook) holds the
 * game's 34-tick wait (it spins on GetTickCount), the scene's draw calls,
 * the glFinish of a vblank-paced frame and the swap; "less waits" takes
 * out the spin (timer.c), the GPU wait and the swap (platform.c). Each
 * frame a dirty-page save, and a dirty-page restore of the slot saved
 * GDL_NETSTATE_BENCH_K (4) frames before (then back). */
extern uint64_t gdl_swap_ticks[4]; /* platform.c, SDL performance counter ticks */
extern uint64_t gdl_gpu_wait_us;   /* platform.c */
uint64_t gdl_tick_spin_take(void); /* timer.c */
extern uint64_t SDL_GetPerformanceFrequency(void);
extern uint64_t SDL_GetPerformanceCounter(void);
static uint64_t wait_swap0, wait_gpu0, wait_rt0, last_end;
static double wait_sum[4]; /* spin, GPU, swap, render thread: ms over the report's frames */
static unsigned bench_k = 4;
static unsigned long long d_refused;
static float *series[NSERIES];
static float *hot_us; /* the save of the pages written in play (measure_ever) */
static unsigned nsamples;

static unsigned char *snap[2];
static size_t snap_cap;
static int cur;

/* Delta against the previous frame's snapshot and two cheap size counts:
 * zero 8-byte words run-length coded (for the whole snapshot and for its
 * XOR with the previous one). Not a real compressor; docs/netstate.md has
 * zlib and others on dumped snapshots. */
static struct {
    uint64_t pages_changed, pages, bytes_changed, rle_raw, rle_delta;
    double compare_us;
    unsigned n;
} delta;

static uint64_t rle_size(const uint64_t *w, size_t n, const uint64_t *prev)
{
    uint64_t out = 0;
    size_t i = 0;
    while (i < n) {
        uint64_t v = prev ? w[i] ^ prev[i] : w[i];
        if (v == 0) {
            size_t j = i;
            while (j < n && (prev ? (w[j] ^ prev[j]) : w[j]) == 0)
                j++;
            out += 2; /* a run's length */
            i = j;
        } else {
            out += 8;
            i++;
        }
    }
    return out;
}

/* Pages that ever differed from the first gameplay frame's snapshot (taken
 * again when the snapshot's layout changes, a new level): how much of the
 * state a snapshot of only the pages the game writes in play would hold. */
static unsigned char *baseline, *ever;
static size_t baseline_len;
static uint64_t ever_since;

static void measure_ever(const unsigned char *a, size_t len, uint64_t frame)
{
    size_t page = 4096, pages = (len + page - 1) / page;

    if (!baseline || len != baseline_len) {
        free(baseline);
        free(ever);
        baseline = (unsigned char *)malloc(len);
        ever = (unsigned char *)calloc(pages, 1);
        if (!baseline || !ever) {
            free(baseline);
            free(ever);
            baseline = ever = NULL;
            return;
        }
        memcpy(baseline, a, len);
        baseline_len = len;
        ever_since = frame;
        return;
    }
    for (size_t i = 0; i < pages; i++)
        if (!ever[i]) {
            size_t off = i * page, n = len - off < page ? len - off : page;
            ever[i] = memcmp(a + off, baseline + off, n) != 0;
        }
}

static size_t ever_pages(size_t *pages)
{
    size_t n = 0;
    *pages = (baseline_len + 4095) / 4096;
    for (size_t i = 0; ever && i < *pages; i++)
        n += ever[i];
    return n;
}

static void measure_delta(const unsigned char *a, const unsigned char *b, size_t len)
{
    uint64_t t0 = ticks();
    size_t page = 4096;
    for (size_t off = 0; off < len; off += page) {
        size_t n = len - off < page ? len - off : page;
        delta.pages++;
        if (memcmp(a + off, b + off, n) != 0) {
            delta.pages_changed++;
            for (size_t k = 0; k < n; k++)
                delta.bytes_changed += a[off + k] != b[off + k];
        }
    }
    delta.compare_us += tick_us(ticks() - t0);
    delta.rle_raw += rle_size((const uint64_t *)a, len / 8, NULL);
    delta.rle_delta += rle_size((const uint64_t *)a, len / 8, (const uint64_t *)b);
    delta.n++;
}

/* GDL_NETSTATE_DUMP's pointer census (docs/netstate.md, "Across
 * processes"): every aligned 8-byte word of the snapshot whose value lies
 * in the game's data or bss, the pool, the executable's code or read-only
 * data, or elsewhere in the image, by the region it sits in. Words that
 * look like other addresses (heap blocks, other modules) are a guess. */
static void image_range(uintptr_t *lo, uintptr_t *hi, uintptr_t *code_lo, uintptr_t *code_hi)
{
#ifdef _WIN32
    unsigned char *base = (unsigned char *)GetModuleHandleA(NULL);
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    IMAGE_SECTION_HEADER *s = IMAGE_FIRST_SECTION(nt);
    *lo = (uintptr_t)base;
    *hi = (uintptr_t)base + nt->OptionalHeader.SizeOfImage;
    *code_lo = *code_hi = 0;
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; i++, s++)
        if (s->Characteristics & IMAGE_SCN_MEM_EXECUTE) {
            *code_lo = (uintptr_t)base + s->VirtualAddress;
            *code_hi = *code_lo + s->Misc.VirtualSize;
            break;
        }
#elif defined(__APPLE__)
    /* The executable's segments from __TEXT up (not __PAGEZERO, not
     * __LINKEDIT), and its __TEXT,__text. */
    const struct mach_header_64 *mh = (const struct mach_header_64 *)_dyld_get_image_header(0);
    intptr_t slide = _dyld_get_image_vmaddr_slide(0);
    const struct load_command *lc = (const struct load_command *)(mh + 1);
    unsigned long n = 0;

    *lo = *hi = 0;
    for (uint32_t i = 0; i < mh->ncmds; i++, lc = (const struct load_command *)((const char *)lc + lc->cmdsize)) {
        const struct segment_command_64 *sg = (const struct segment_command_64 *)lc;
        if (lc->cmd != LC_SEGMENT_64 || !sg->initprot || strcmp(sg->segname, "__LINKEDIT") == 0)
            continue;
        if (!*lo || sg->vmaddr + slide < *lo)
            *lo = sg->vmaddr + slide;
        if (sg->vmaddr + slide + sg->vmsize > *hi)
            *hi = sg->vmaddr + slide + sg->vmsize;
    }
    *code_lo = (uintptr_t)getsectiondata(mh, "__TEXT", "__text", &n);
    *code_hi = *code_lo ? *code_lo + n : 0;
#else
    extern char __start__[] __attribute__((weak));
    extern char __end__[] __attribute__((weak));
    extern char __rodata_start[] __attribute__((weak));
    *lo = (uintptr_t)__start__;
    *hi = (uintptr_t)__end__;
    *code_lo = (uintptr_t)__start__;
    *code_hi = (uintptr_t)__rodata_start;
#endif
}

/* GDL_NETSTATE_DUMP's list of pointers to the host heap (docs/netstate.md):
 * words in the snapshot whose value lies near the pool but in no region of
 * it, with where they are held (a symbol for data and bss, an offset for the
 * pool). Game state the snapshot misses shows up here: a block the game
 * allocated with the C library and writes in play. */
static void host_pointers(const unsigned char *snapshot)
{
    const Header *h = (const Header *)snapshot;
    const unsigned char *p = snapshot + sizeof(Header);
    uintptr_t lo, hi, clo, chi, pool = (uintptr_t)lbl_00B89168;
    unsigned shown = 0, total = 0;

    image_range(&lo, &hi, &clo, &chi);
    for (uint32_t i = 0; i < h->nregions; i++) {
        const uint64_t *w = (const uint64_t *)p;
        size_t words = (size_t)h->r[i].len / 8;
        for (size_t k = 0; k < words; k++) {
            uint64_t v = w[k];
            int inside = 0;
            if ((v & 7) || v < 0x100000000ull || (v >= lo && v < hi))
                continue;
            if ((v > pool ? v - pool : pool - v) >= (1ull << 40))
                continue;
            for (uint32_t j = 0; j < h->nregions && !inside; j++)
                inside = v >= h->r[j].addr && v < h->r[j].addr + h->r[j].len;
            if (inside)
                continue;
            total++;
            if (shown < 200) {
                char sym[300];
                uint64_t at = h->r[i].addr + k * 8;
                shown++;
                printf("gdl: netstate host pointer: %s +0x%zX%s -> %016llX\n",
                       h->r[i].kind == GDL_NET_REGION_DATA  ? "data"
                       : h->r[i].kind == GDL_NET_REGION_BSS ? "bss"
                       : h->r[i].kind == GDL_NET_REGION_HOST ? "host"
                                                             : "pool",
                       k * 8, sym_at(at, sym, sizeof sym), (unsigned long long)v);
            }
        }
        p += h->r[i].len;
    }
    printf("gdl: netstate host pointers: %u in all\n", total);
    fflush(stdout);
}

#ifdef _WIN32
/* GDL_NETSTATE_HEAPCHECK=F (Windows, a debugging aid, docs/netstate.md):
 * at gameplay frame F, every C-library heap block a word of the game's
 * state points into, and its hash; 60 frames on, those whose bytes changed:
 * game state a snapshot misses, with the first word that holds it. */
typedef struct {
    uintptr_t at, len, holder;
    int holder_kind;
    uint64_t hash;
} HeapRef;
static HeapRef *heap_refs;
static size_t heap_nrefs;
static uint64_t heapcheck_frame;

static uint64_t fnv64(const unsigned char *p, size_t n)
{
    uint64_t h = 1469598103934665603ull;
    for (size_t i = 0; i < n; i++)
        h = (h ^ p[i]) * 1099511628211ull;
    return h;
}

static int cmp_ref(const void *a, const void *b)
{
    uintptr_t x = ((const HeapRef *)a)->at, y = ((const HeapRef *)b)->at;
    return x < y ? -1 : x > y;
}

static void heapcheck(uint64_t frame)
{
    GdlNetRegion r[GDL_NET_MAX_REGIONS];
    int n = gdl_netstate_regions(r, GDL_NET_MAX_REGIONS);
    if (frame == heapcheck_frame) {
        /* The heap's busy blocks, then which ones the game's words point into. */
        PROCESS_HEAP_ENTRY e;
        HANDLE heap = GetProcessHeap();
        size_t cap = 1 << 16, nb = 0;
        HeapRef *blocks = (HeapRef *)malloc(cap * sizeof *blocks);
        memset(&e, 0, sizeof e);
        HeapLock(heap);
        while (blocks && HeapWalk(heap, &e)) {
            if (!(e.wFlags & PROCESS_HEAP_ENTRY_BUSY))
                continue;
            if (nb == cap) {
                HeapRef *nbk = (HeapRef *)realloc(blocks, (cap *= 2) * sizeof *blocks);
                if (!nbk)
                    break;
                blocks = nbk;
            }
            blocks[nb].at = (uintptr_t)e.lpData;
            blocks[nb].len = e.cbData;
            blocks[nb].holder = 0;
            nb++;
        }
        HeapUnlock(heap);
        qsort(blocks, nb, sizeof *blocks, cmp_ref);
        for (int i = 0; i < n; i++) {
            const uint64_t *w = (const uint64_t *)r[i].addr;
            for (size_t k = 0; k < r[i].len / 8; k++) {
                uintptr_t v = (uintptr_t)w[k];
                size_t lo = 0, hi = nb;
                int inside = 0;
                if (v & 7)
                    continue;
                for (int j = 0; j < n && !inside; j++)
                    inside = v >= (uintptr_t)r[j].addr && v < (uintptr_t)r[j].addr + r[j].len;
                if (inside)
                    continue;
                while (lo < hi) {
                    size_t m = (lo + hi) / 2;
                    if (blocks[m].at + blocks[m].len <= v)
                        lo = m + 1;
                    else
                        hi = m;
                }
                if (lo < nb && v >= blocks[lo].at && v < blocks[lo].at + blocks[lo].len && !blocks[lo].holder) {
                    blocks[lo].holder = (uintptr_t)&w[k];
                    blocks[lo].holder_kind = r[i].kind;
                }
            }
        }
        heap_nrefs = 0;
        for (size_t b = 0; b < nb; b++)
            if (blocks[b].holder) {
                blocks[b].hash = fnv64((const unsigned char *)blocks[b].at, blocks[b].len);
                blocks[heap_nrefs++] = blocks[b];
            }
        heap_refs = blocks;
        printf("gdl: netstate heapcheck at %llu: %zu heap blocks, %zu of them pointed to by the game's state\n",
               (unsigned long long)frame, nb, heap_nrefs);
        fflush(stdout);
    } else if (heap_refs && heap_nrefs != (size_t)-1 && frame >= heapcheck_frame + 60) {
        size_t changed = 0, bytes = 0;
        for (size_t b = 0; b < heap_nrefs; b++)
            if (fnv64((const unsigned char *)heap_refs[b].at, heap_refs[b].len) != heap_refs[b].hash) {
                char sym[300];
                uintptr_t off = 0;
                for (int i = 0; i < n; i++)
                    if (heap_refs[b].holder >= (uintptr_t)r[i].addr &&
                        heap_refs[b].holder < (uintptr_t)r[i].addr + r[i].len)
                        off = heap_refs[b].holder - (uintptr_t)r[i].addr;
                changed++;
                bytes += heap_refs[b].len;
                printf("gdl: netstate heapcheck: a %zu-byte block changed in play, held from %s +0x%zX%s\n",
                       (size_t)heap_refs[b].len,
                       heap_refs[b].holder_kind == GDL_NET_REGION_DATA  ? "data"
                       : heap_refs[b].holder_kind == GDL_NET_REGION_BSS ? "bss"
                       : heap_refs[b].holder_kind == GDL_NET_REGION_HOST ? "host"
                                                                         : "pool",
                       (size_t)off, sym_at(heap_refs[b].holder, sym, sizeof sym));
            }
        printf("gdl: netstate heapcheck: %zu blocks (%zu bytes) the game points to changed by frame %llu\n", changed,
               bytes, (unsigned long long)frame);
        heap_nrefs = (size_t)-1;
        fflush(stdout);
    }
}
#endif

static void pointer_census(const unsigned char *snapshot)
{
    host_pointers(snapshot);
    const Header *h = (const Header *)snapshot;
    const unsigned char *p = snapshot + sizeof(Header);
    static const char *where[] = {"?", "data", "bss", "pool", "pool top", "host"};
    enum { TO_DATA, TO_BSS, TO_POOL, TO_CODE, TO_IMAGE, TO_OTHER, NTO };
    static const char *to[NTO] = {"game data", "game bss", "pool", "code", "image (rodata, other)", "elsewhere?"};
    uintptr_t lo, hi, clo, chi;

    image_range(&lo, &hi, &clo, &chi);
    printf("gdl: netstate pointers (8-byte words whose value points into ...):\n");
    for (uint32_t i = 0; i < h->nregions; i++) {
        unsigned long long n[NTO] = {0};
        struct {
            uint32_t hi;
            unsigned long long n;
        } tops[64] = {{0}};
        const uint64_t *w = (const uint64_t *)p;
        size_t words = (size_t)h->r[i].len / 8;
        for (size_t k = 0; k < words; k++) {
            uint64_t v = w[k];
            int c = -1;
            for (uint32_t j = 0; j < h->nregions && c < 0; j++)
                if (v >= h->r[j].addr && v < h->r[j].addr + h->r[j].len)
                    c = h->r[j].kind == GDL_NET_REGION_DATA  ? TO_DATA
                        : h->r[j].kind == GDL_NET_REGION_BSS ? TO_BSS
                                                             : TO_POOL;
            if (c < 0 && v >= clo && v < chi)
                c = TO_CODE;
            if (c < 0 && v >= lo && v < hi)
                c = TO_IMAGE;
            /* A user-space address above 4 GB, 8-aligned: the low 4 GB is
             * reserved on pc64 (win_crash.c) and the Switch's heap is high. */
            if (c < 0 && v > 0xFFFFFFFFull && v < 0x0000800000000000ull && !(v & 7))
                c = TO_OTHER;
            if (c >= 0)
                n[c]++;
            /* The commonest high halves of the "elsewhere" words: heap
             * pointers cluster, int pairs scatter. */
            if (c == TO_OTHER) {
                uint32_t hi32 = (uint32_t)(v >> 32);
                int s;
                for (s = 0; s < 64 && tops[s].n && tops[s].hi != hi32; s++)
                    ;
                if (s < 64) {
                    tops[s].hi = hi32;
                    tops[s].n++;
                }
            }
        }
        printf("gdl: netstate pointers in %s (%zu words):", where[h->r[i].kind < 6 ? h->r[i].kind : 0], words);
        for (int c = 0; c < NTO; c++)
            printf(" %s %llu%s", to[c], n[c], c + 1 < NTO ? "," : "\n");
        for (int a = 0; a < 64; a++) /* the six largest first */
            for (int b = a + 1; b < 64; b++)
                if (tops[b].n > tops[a].n) {
                    uint32_t th = tops[a].hi;
                    unsigned long long tn = tops[a].n;
                    tops[a] = tops[b];
                    tops[b].hi = th;
                    tops[b].n = tn;
                }
        printf("gdl: netstate pointers elsewhere, by high half:");
        for (int s = 0; s < 6 && tops[s].n; s++)
            printf(" %08X:%llu", tops[s].hi, tops[s].n);
        printf(" (pool at %016llX)\n", (unsigned long long)(uintptr_t)lbl_00B89168);
        p += h->r[i].len;
    }
    fflush(stdout);
}

static int cmpf(const void *a, const void *b)
{
    float x = *(const float *)a, y = *(const float *)b;
    return x < y ? -1 : x > y;
}

static double mean_of(int s)
{
    double sum = 0;
    for (unsigned i = 0; i < nsamples; i++)
        sum += series[s][i];
    return nsamples ? sum / nsamples / 1000.0 : 0;
}

/* Sorts the series: the p99 and max after mean_of. */
static double p99_of(int s)
{
    qsort(series[s], nsamples, sizeof(float), cmpf);
    return series[s][(nsamples * 99) / 100] / 1000.0;
}

static void report2(uint64_t frame, size_t total, const int *ps)
{
    static const int show[] = {LOGIC, AUDIO, DRAW, DRAWCPU, CPU, WALL, DSAVE, DRESTORE, RSAVE, WITHRB};
    double mean[NSERIES], p99[NSERIES], mx[NSERIES];
    unsigned hot, tracked;
    char line[1024];
    int len = 0;

    for (int s = 0; s < NSERIES; s++) {
        mean[s] = mean_of(s);
        p99[s] = p99_of(s);
        mx[s] = nsamples ? series[s][nsamples - 1] / 1000.0 : 0;
    }
    gdl_netstate_dpages(&hot, &tracked);
    printf("gdl: netstate bench to frame %llu: %u frames, players %d%d%d%d, %d enemies, %d items; state %.2f MB\n",
           (unsigned long long)frame, nsamples, ps[0], ps[1], ps[2], ps[3], NumEnemies, NumItems, total / 1048576.0);
    for (size_t i = 0; i < sizeof show / sizeof show[0]; i++)
        len += snprintf(line + len, sizeof(line) - len, "%s%s %.3f/%.3f/%.3f", i ? ", " : "", series_name[show[i]],
                        mean[show[i]], p99[show[i]], mx[show[i]]);
    printf("gdl: netstate ms mean/p99/max: %s\n", line);
    printf("gdl: netstate waits in MBEndFrame, ms a frame: tick-count spin %.3f, GPU %.3f, swap %.3f, "
           "render thread %.3f\n",
           wait_sum[0] / nsamples, wait_sum[1] / nsamples, wait_sum[2] / nsamples, wait_sum[3] / nsamples);
    /* The game steps once a frame (34 ticks); GDL_INTERPOLATE draws one
     * more picture between each two, so 60 pictures a second are 29.4
     * steps. The in-between picture's work is in MBEndFrame's interval. */
    printf("gdl: netstate rate: %.1f game steps a second (wall), %.1f pictures a second (interpolate %s), vsync %s, "
           "fixed clock %s\n",
           mean[WALL] > 0 ? 1000.0 / mean[WALL] : 0.0,
           (mean[WALL] > 0 ? 1000.0 / mean[WALL] : 0.0) * (gdl_config.interpolate ? 2 : 1),
           gdl_config.interpolate ? "on" : "off", gdl_config.vsync ? "on" : "off",
           gdl_config.fixed_clock ? "on" : "off");
    printf("gdl: netstate dirty pages: %u hot of %u tracked (%.2f MB a save); since the last report %llu found "
           "written, %llu slots dropped, %llu restores refused, %llu bases taken\n",
           hot, tracked, hot * 4096 / 1048576.0, dz.promoted, dz.invalidated, d_refused, dz.rebuilds);
    /* A rollback of k frames: one restore, then k logic steps each with a
     * replay save (no cold pages checked; sounds fired once, no drawing). */
    for (unsigned k = 2; k <= 8; k *= 2)
        printf("gdl: netstate rollback k=%u: %.2f ms mean (restore + k x (logic + replay save)), %.2f ms from the "
               "p99s; frame CPU %.2f + that = %.2f ms of the 33.3 ms step\n",
               k, mean[DRESTORE] + k * (mean[LOGIC] + mean[RSAVE]), p99[DRESTORE] + k * (p99[LOGIC] + p99[RSAVE]),
               mean[CPU], mean[CPU] + mean[DRESTORE] + k * (mean[LOGIC] + mean[RSAVE]));
    printf("gdl: netstate frame CPU with a k=%u rollback each frame (this frame's own times): %.2f mean, %.2f p99, "
           "%.2f max ms\n",
           bench_k, mean[WITHRB], p99[WITHRB], mx[WITHRB]);
    fflush(stdout);
    memset(wait_sum, 0, sizeof wait_sum);
    dz.promoted = dz.invalidated = dz.rebuilds = 0;
    d_refused = 0;
    nsamples = 0;
}

static void report(uint64_t frame)
{
    GdlNetRegion r[GDL_NET_MAX_REGIONS];
    int n = gdl_netstate_regions(r, GDL_NET_MAX_REGIONS);
    size_t total = 0;
    int ps[4] = {0};
    char line[512];
    int len = 0;

    for (int i = 0; i < n; i++)
        total += r[i].len;
    gdl_statehash_player_states(ps);
    if (bench == 2) {
        report2(frame, total, ps);
        return;
    }
    printf("gdl: netstate bench to frame %llu: %u frames, players %d%d%d%d, %d enemies, %d items\n",
           (unsigned long long)frame, nsamples, ps[0], ps[1], ps[2], ps[3], NumEnemies, NumItems);
    printf("gdl: netstate size %.2f MB: data %.2f, bss %.2f, pool %.2f, pool top %.2f\n", total / 1048576.0,
           n > 0 ? r[0].len / 1048576.0 : 0, n > 1 ? r[1].len / 1048576.0 : 0, n > 2 ? r[2].len / 1048576.0 : 0,
           n > 3 ? r[3].len / 1048576.0 : 0);
    for (int s = 0; s <= RESTORE; s++) {
        double sum = 0;
        for (unsigned i = 0; i < nsamples; i++)
            sum += series[s][i];
        qsort(series[s], nsamples, sizeof(float), cmpf);
        len += snprintf(line + len, sizeof(line) - len, "%s%s %.3f/%.3f/%.3f", s ? ", " : "", series_name[s],
                        sum / nsamples / 1000.0, series[s][(nsamples * 99) / 100] / 1000.0,
                        series[s][nsamples - 1] / 1000.0);
    }
    printf("gdl: netstate ms mean/p99/max: %s\n", line);
    {
        double m[3] = {mean_of(DRAWCPU), mean_of(CPU), mean_of(WALL)};
        printf("gdl: netstate frame ms mean/p99: MBEndFrame less waits %.3f/%.3f, frame CPU %.3f/%.3f, wall "
               "%.3f/%.3f\n",
               m[0], p99_of(DRAWCPU), m[1], p99_of(CPU), m[2], p99_of(WALL));
        memset(wait_sum, 0, sizeof wait_sum);
    }
    if (delta.n)
        printf("gdl: netstate delta per frame: %.1f%% of %llu pages changed, %.1f KB of bytes differ, compare %.3f ms; "
               "zero-run coded %.2f MB whole, %.1f KB as XOR to the previous frame\n",
               100.0 * delta.pages_changed / delta.pages, (unsigned long long)(delta.pages / delta.n),
               delta.bytes_changed / 1024.0 / delta.n, delta.compare_us / delta.n / 1000.0,
               delta.rle_raw / 1048576.0 / delta.n, delta.rle_delta / 1024.0 / delta.n);
    if (ever) {
        size_t pages, n = ever_pages(&pages);
        double sum = 0;
        for (unsigned i = 0; i < nsamples; i++)
            sum += hot_us[i];
        qsort(hot_us, nsamples, sizeof(float), cmpf);
        printf("gdl: netstate pages written since frame %llu: %zu of %zu (%.2f MB); saving only those: "
               "%.3f/%.3f ms mean/p99\n",
               (unsigned long long)ever_since, n, pages, n * 4096 / 1048576.0, sum / nsamples / 1000.0,
               hot_us[(nsamples * 99) / 100] / 1000.0);
    }
    fflush(stdout);
    memset(&delta, 0, sizeof(delta));
    nsamples = 0;
}

static void bench_setup(void)
{
    const char *e = getenv("GDL_NETSTATE_BENCH");
    const char *d = getenv("GDL_NETSTATE_DUMP");

    bench = e && *e ? atoi(e) : 0;
    if (bench < 0 || bench > 3)
        bench = 1;
    {
        const char *t = getenv("GDL_NETSTATE_TEST");
        if (t && *t)
            test_setup(t);
    }
    {
        const char *l = getenv("GDL_NETSTATE_LOAD");
        char *colon;
        if (l && *l) {
            load_frame = strtoull(l, &colon, 0);
            if (*colon == ':')
                load_path = colon + 1;
        }
    }
    if (d && *d) {
        char *colon;
        dump_frame = strtoull(d, &colon, 0);
        if (*colon == ':')
            dump_path = colon + 1;
        bench = 1;
    }
    if (!bench)
        return;
    e = getenv("GDL_NETSTATE_BENCH_K");
    if (e && atoi(e) > 0 && atoi(e) < GDL_NET_RING - 1)
        bench_k = (unsigned)atoi(e);
    e = getenv("GDL_NETSTATE_BENCH_EVERY");
    if (e && atoi(e) > 0)
        every = (unsigned)atoi(e);
    for (int s = 0; s < NSERIES; s++)
        series[s] = (float *)calloc(every, sizeof(float));
    hot_us = (float *)calloc(every, sizeof(float));
    printf("gdl: netstate bench on: a report every %u gameplay frames; write tracking %s\n", every,
           gdl_wt_on() ? "on (GDL_WRITE_TRACK build)" : "off");
    fflush(stdout);
}

extern void (*gdl_netstate_mark_hook)(int where); /* netstate_mark.c */

/* pb_utils: the CPU time the main loop seeds rand() from each frame
 * (srand(pbGetCPUTime() >> 3) after pbPulseTime), as mark 0 sees it. */
extern unsigned int sCPUTime;
static unsigned int mark0_cpu;
static int cpulog; /* GDL_NETSTATE_CPULOG: each frame's seed time (a debugging aid) */

/* GDL_NETSTATE_BENCH=3: which pages the logic changes (mark 0 to mark 3)
 * and which the draw changes (mark 3 to the frame end), per frame and ever
 * since the layout last changed, and how many of the draw's the logic
 * never touches. Full snapshots three times a frame: a measure, not a
 * bench of speed. */
static unsigned char *split[3], *split_logic, *split_draw;
static size_t split_cap, split_len[3];
static uint64_t split_frames, split_logic_pf, split_draw_pf;

static void split_snap(int i)
{
    size_t need = gdl_netstate_size();
    if (need > split_cap) {
        for (int k = 0; k < 3; k++) {
            free(split[k]);
            split[k] = (unsigned char *)malloc(need + (need >> 3));
        }
        free(split_logic);
        free(split_draw);
        split_cap = need + (need >> 3);
        split_logic = (unsigned char *)calloc(split_cap / 4096 + 1, 1);
        split_draw = (unsigned char *)calloc(split_cap / 4096 + 1, 1);
        split_len[0] = split_len[1] = split_len[2] = 0;
    }
    split_len[i] = gdl_netstate_save(split[i], split_cap);
}

static void split_frame(uint64_t frame)
{
    size_t len = split_len[0], pages;
    if (!len || split_len[1] != len)
        return;
    split_snap(2);
    if (split_len[2] != len)
        return;
    pages = (len + 4095) / 4096;
    {
        static size_t last_len;
        if (len != last_len) { /* a new layout: start the counts again */
            memset(split_logic, 0, split_cap / 4096 + 1);
            memset(split_draw, 0, split_cap / 4096 + 1);
            split_frames = split_logic_pf = split_draw_pf = 0;
            last_len = len;
        }
    }
    for (size_t p = 0; p < pages; p++) {
        size_t off = p * 4096, n = len - off < 4096 ? len - off : 4096;
        if (memcmp(split[0] + off, split[1] + off, n)) {
            split_logic[p] = 1;
            split_logic_pf++;
        }
        if (memcmp(split[1] + off, split[2] + off, n)) {
            split_draw[p] = 1;
            split_draw_pf++;
        }
    }
    if (++split_frames % 300 == 0) {
        size_t nl = 0, nd = 0, only_draw = 0;
        for (size_t p = 0; p < pages; p++) {
            nl += split_logic[p];
            nd += split_draw[p];
            only_draw += split_draw[p] && !split_logic[p];
        }
        printf("gdl: netstate split to frame %llu: a frame's logic changes %.1f pages, its draw %.1f; over %llu frames "
               "logic changed %zu pages (%.2f MB), the draw %zu, %zu of them pages logic never changed\n",
               (unsigned long long)frame, (double)split_logic_pf / 300, (double)split_draw_pf / 300,
               (unsigned long long)split_frames, nl, nl * 4096 / 1048576.0, nd, only_draw);
        fflush(stdout);
        split_logic_pf = split_draw_pf = 0;
    }
}

/* The marks the main loop passed since the last frame end: 0xF when this
 * frame end is the main loop's own (rollback.c). */
static unsigned main_marks;

unsigned gdl_netstate_take_marks(void)
{
    unsigned m = main_marks;
    main_marks = 0;
    return m;
}

static void mark(int where)
{
    if (where < 0 || where > 3)
        return;
    main_marks |= 1u << where;
    if (where == 0)
        mark0_cpu = sCPUTime;
    if (where == 0 && cpulog)
        printf("gdl: cpu %llu %08X\n", (unsigned long long)gdl_clock_frame(), sCPUTime);
    cz_mark(where);
    if (bench == 3 && (where == 0 || where == 3))
        split_snap(where == 0 ? 0 : 1);
    marks[where] = ticks();
    marks_seen |= 1u << where;
    if (where == 3) {
        wait_swap0 = gdl_swap_ticks[0] + gdl_swap_ticks[1];
        wait_gpu0 = gdl_gpu_wait_us;
        wait_rt0 = gdl_rt_wait_us();
        gdl_tick_spin_take();
    }
}

void gdl_netstate_init(void)
{
    if (bench < 0)
        bench_setup();
    cpulog = getenv("GDL_NETSTATE_CPULOG") != NULL;
    cz_setup();
    /* The main loop's marks: rollback needs them in any session (always on;
     * a session may start from the start screen, with no setting), so
     * they're on unless the test setting GDL_ROLLBACK=0 turns rollback off
     * and nothing else wants them. A mark is a few stores. */
    {
        const char *rb = getenv("GDL_ROLLBACK");
        int rollback = !(rb && *rb && atoi(rb) <= 0);
        if (bench || test_mode || gdl_wt_on() || cpulog || rollback || getenv("GDL_ROLLBACK_SIM"))
            gdl_netstate_mark_hook = mark;
    }
}

/* ---- The rollback test ---------------------------------------------- *
 *
 * GDL_NETSTATE_TEST=sync          every gameplay frame: save, run a frame,
 *                                 go back, run it again, compare (GGRS's
 *                                 sync test with a check distance of 1)
 * GDL_NETSTATE_TEST=rollback[:P]  every P (20) gameplay frames: save at F,
 *                                 run to F+k, go back to F, run to F+k
 *                                 again and compare, k going 1..8
 *
 * The comparison is of the whole snapshot (every byte of the game's data,
 * bss and pool, and the platform part) and of the state hash. The same
 * inputs come back because pad scripts are read by frame number; the bot
 * keeps state of its own, so record its runs (GDL_PAD_RECORD) and replay
 * those. */
uint64_t gdl_statehash_now(void); /* statehash.c */

static unsigned test_period = 20;
static enum { T_IDLE, T_FIRST, T_AGAIN } tstate;
static uint64_t t_start, t_end, t_hash;
static unsigned t_k, t_kn;
static unsigned char *t_save, *t_first, *t_again;
static size_t t_cap;
static unsigned long long t_pass, t_fail, t_aborted, t_hashfail, t_seedfail;
static unsigned int t_cpu;
static unsigned t_frames_seen;
static int t_dirty; /* GDL_NETSTATE_DIRTY=1: save and restore with the dirty-page slots */
static int t_skipdraw; /* GDL_NETSTATE_SKIPDRAW=1: the re-run frames leave out the model tree's traversal */

static void test_summary(void)
{
    printf("gdl: netstate test: %llu passed, %llu failed (%llu of them in the state hash, %llu in the seed time), %llu not finished (a load "
           "or menu in the way)\n",
           t_pass, t_fail, t_hashfail, t_seedfail, t_aborted);
    fflush(stdout);
}

static void test_setup(const char *e)
{
    if (strncmp(e, "sync", 4) == 0) {
        test_mode = 1;
        test_period = 1;
    } else if (strncmp(e, "rollback", 8) == 0) {
        test_mode = 2;
        if (e[8] == ':' && atoi(e + 9) > 0)
            test_period = (unsigned)atoi(e + 9);
    } else {
        printf("gdl: netstate: GDL_NETSTATE_TEST=%s: sync or rollback[:P]\n", e);
        return;
    }
    {
        const char *d = getenv("GDL_NETSTATE_DIRTY");
        t_dirty = d && atoi(d) > 0;
        d = getenv("GDL_NETSTATE_SKIPDRAW");
        t_skipdraw = d && atoi(d) > 0;
    }
    printf("gdl: netstate test: %s, every %u gameplay frames%s\n", test_mode == 1 ? "sync" : "rollback", test_period,
           t_dirty ? ", dirty-page slots" : "");
    fflush(stdout);
    atexit(test_summary);
}

static int test_buffers(size_t need)
{
    if (need <= t_cap)
        return 1;
    free(t_save);
    free(t_first);
    free(t_again);
    t_cap = need + (need >> 2);
    t_save = (unsigned char *)malloc(t_cap);
    t_first = (unsigned char *)malloc(t_cap);
    t_again = (unsigned char *)malloc(t_cap);
    if (!t_save || !t_first || !t_again) {
        printf("gdl: netstate test: no memory for three snapshots\n");
        test_mode = 0;
        return 0;
    }
    return 1;
}

extern int gdl_netstate_skip_draw_now; /* netstate_mark.c */

static void test_frame(uint64_t frame, int gameplay)
{
    test_frame_body(frame, gameplay);
    gdl_netstate_skip_draw_now = t_skipdraw && tstate == T_AGAIN;
}

static void test_frame_body(uint64_t frame, int gameplay)
{
    size_t got;
    char why[2048];

    if (tstate != T_IDLE && !gameplay) {
        if (tstate == T_AGAIN)
            printf("gdl: netstate test: frame %llu k=%u: a non-gameplay frame end in the re-run\n",
                   (unsigned long long)t_start, t_k);
        t_aborted++;
        tstate = T_IDLE;
        return;
    }
    if (!gameplay)
        return;
    if (tstate == T_IDLE) {
        if (t_frames_seen++ % test_period)
            return;
        if (!test_buffers(gdl_netstate_size()))
            return;
        if (t_dirty ? gdl_netstate_dsave(0, 0) != 0 : !gdl_netstate_save(t_save, t_cap))
            return;
        t_k = test_mode == 1 ? 1 : 1 + (t_kn++ % 8);
        t_start = frame;
        t_end = frame + t_k;
        tstate = T_FIRST;
        return;
    }
    if (frame != t_end) {
        if (frame > t_end) { /* frames skipped */
            t_aborted++;
            tstate = T_IDLE;
        }
        return;
    }
    if (tstate == T_FIRST) {
        test_buffers(gdl_netstate_size());
        got = gdl_netstate_save(t_first, t_cap);
        if (!got) {
            tstate = T_IDLE;
            return;
        }
        t_hash = gdl_statehash_now();
        t_cpu = mark0_cpu;
        /* Dirty: a save now (it checks the cold pages, as a rollback's
         * save of the current frame would), then back to the slot. */
        if (t_dirty)
            gdl_netstate_dsave(1, 0);
        if (t_dirty ? gdl_netstate_drestore(0, 0) != 0 : gdl_netstate_restore(t_save, t_cap) != 0) {
            t_aborted++; /* a load in between */
            tstate = T_IDLE;
            return;
        }
        tstate = T_AGAIN;
        return;
    }
    /* T_AGAIN: frame t_end reached the second time. */
    test_buffers(gdl_netstate_size());
    gdl_netstate_save(t_again, t_cap);
    {
        uint64_t h = gdl_statehash_now();
        size_t d = snap_diff(t_first, t_again, why, sizeof why);
        /* The last re-run frame must start from the seed the first run's did. */
        if (mark0_cpu != t_cpu) {
            size_t n = strlen(why);
            snprintf(why + n, sizeof why - n, " the frame's seed time %08X, then %08X;", t_cpu, mark0_cpu);
            t_seedfail++;
        }
        if (d || h != t_hash || mark0_cpu != t_cpu) {
            t_fail++;
            t_hashfail += h != t_hash;
            if (t_fail <= 20)
                printf("gdl: netstate test: frame %llu k=%u DIFFERS: hash %016llX then %016llX;%s\n",
                       (unsigned long long)t_start, t_k, (unsigned long long)t_hash, (unsigned long long)h, why);
        } else {
            t_pass++;
        }
    }
    tstate = T_IDLE;
    if ((t_pass + t_fail) % 500 == 0) {
        printf("gdl: netstate test to frame %llu: %llu passed, %llu failed\n", (unsigned long long)frame, t_pass,
               t_fail);
        fflush(stdout);
    }
    /* sync: this frame starts the next check at once. */
    if (test_mode == 1) {
        t_frames_seen = 0;
        test_frame(frame, gameplay);
    }
}

void gdl_netstate_frame(uint64_t frame)
{
    uint64_t now, t;
    size_t need, got;
    unsigned seen = marks_seen;

    if (bench < 0)
        bench_setup();
    /* GDL_NETSTATE_SKIPDRAW_EVERY=N: only every Nth gameplay frame draws its
     * model tree. Compared by state hash with a run that draws them all, it
     * shows whether the game's logic reads anything the draw writes. */
    {
        static int every_n = -1;
        if (every_n < 0) {
            const char *e = getenv("GDL_NETSTATE_SKIPDRAW_EVERY");
            every_n = e && atoi(e) > 1 ? atoi(e) : 0;
        }
        if (every_n)
            gdl_netstate_skip_draw_now = lbl_00BCDF8C == 9 && (frame + 1) % (unsigned)every_n != 0;
    }
    /* A netplay console catching up (net.c, docs/netplay.md "Catching up")
     * runs the session's gameplay frames without drawing them, silent. */
    {
        extern int gdl_net_catching_up;
        extern volatile int gdl_audio_mute;
        extern int gdl_frame_unshown; /* platform.c */
        static int was;
        static uint64_t shown;
        gdl_audio_mute = gdl_net_catching_up;
        gdl_frame_unshown = 0;
        if (gdl_net_catching_up) {
            gdl_netstate_skip_draw_now = lbl_00BCDF8C == 9;
            /* Four pictures a second, for the notice; the rest aren't
             * drawn or swapped at all. */
            if (lbl_00BCDF8C == 9) {
                uint64_t t = SDL_GetPerformanceCounter();
                if (t - shown < SDL_GetPerformanceFrequency() / 4)
                    gdl_frame_unshown = 1;
                else
                    shown = t;
            }
        } else if (was)
            gdl_netstate_skip_draw_now = 0;
        was = gdl_net_catching_up;
    }
    if (test_mode)
        test_frame(frame, lbl_00BCDF8C == 9);
#ifdef _WIN32
    {
        static int hc = -1;
        if (hc < 0) {
            const char *e = getenv("GDL_NETSTATE_HEAPCHECK");
            hc = e && *e;
            if (hc)
                heapcheck_frame = strtoull(e, NULL, 0);
        }
        if (hc && lbl_00BCDF8C == 9)
            heapcheck(frame);
    }
#endif
    /* GDL_NETSTATE_LOAD: another run's snapshot, at the first gameplay
     * frame end from F on (the cross-process test). */
    if (load_path && frame >= load_frame && lbl_00BCDF8C == 9) {
        FILE *f = fopen(load_path, "rb");
        int r = -5;
        if (f) {
            long n;
            void *b;
            fseek(f, 0, SEEK_END);
            n = ftell(f);
            fseek(f, 0, SEEK_SET);
            b = n > 0 ? malloc((size_t)n) : NULL;
            if (b && fread(b, 1, (size_t)n, f) == (size_t)n)
                r = gdl_netstate_load(b, (size_t)n);
            free(b);
            fclose(f);
        }
        printf("gdl: netstate: frame %llu: loaded %s: %s (the clock is at frame %llu)\n", (unsigned long long)frame,
               load_path, r == 0 ? "ok" : "refused", (unsigned long long)gdl_clock_frame());
        fflush(stdout);
        load_path = NULL;
        marks_seen = 0;
        return;
    }
    if (!bench)
        return;
    now = ticks();
    marks_seen = 0;
    /* Only the main loop's frame ends in gameplay (main_state 9, every
     * mark passed in order): menus, loads and nested frame ends are not
     * what rollback re-runs. */
    if (seen != 0xF || lbl_00BCDF8C != 9)
        return;
    need = gdl_netstate_size();
    if (!need)
        return;
    if (need > snap_cap) {
        free(snap[0]);
        free(snap[1]);
        snap_cap = need + (need >> 3);
        snap[0] = (unsigned char *)malloc(snap_cap);
        snap[1] = (unsigned char *)malloc(snap_cap);
        if (!snap[0] || !snap[1]) {
            printf("gdl: netstate: no memory for two %.1f MB snapshots\n", snap_cap / 1048576.0);
            bench = 0;
            return;
        }
        memset(snap[0], 0, snap_cap);
        memset(snap[1], 0, snap_cap);
    }
    series[LOGIC][nsamples] = (float)(tick_us(marks[1] - marks[0]) + tick_us(marks[3] - marks[2]));
    series[AUDIO][nsamples] = (float)tick_us(marks[2] - marks[1]);
    series[DRAW][nsamples] = (float)tick_us(now - marks[3]);
    {
        double spin = (double)gdl_tick_spin_take();
        uint64_t sw = gdl_swap_ticks[0] + gdl_swap_ticks[1];
        double gpu = gdl_gpu_wait_us >= wait_gpu0 ? (double)(gdl_gpu_wait_us - wait_gpu0) : 0.0;
        /* GDL_FRAME_STATS=2 clears the swap counts every 600 frames. */
        double swap = sw >= wait_swap0 ? (double)(sw - wait_swap0) * 1e6 / (double)SDL_GetPerformanceFrequency() : 0.0;
        /* GDL_RENDER_THREAD: the swap and the GPU wait are on the render
         * thread, alongside this one; the waits for it are this thread's. */
        double rt = (double)(gdl_rt_wait_us() - wait_rt0);
        double cpu;
        if (gdl_rt_engaged())
            gpu = swap = 0.0;
        cpu = series[DRAW][nsamples] - spin - gpu - swap - rt;
        wait_sum[0] += spin / 1000.0;
        wait_sum[1] += gpu / 1000.0;
        wait_sum[2] += swap / 1000.0;
        wait_sum[3] += rt / 1000.0;
        series[DRAWCPU][nsamples] = (float)(cpu > 0 ? cpu : 0);
        series[CPU][nsamples] = series[LOGIC][nsamples] + series[AUDIO][nsamples] + series[DRAWCPU][nsamples];
        series[WALL][nsamples] = last_end ? (float)tick_us(now - last_end) : 0;
        last_end = now;
    }
    if (bench == 3) {
        split_frame(frame);
        if (++nsamples >= every)
            nsamples = 0;
        return;
    }
    if (bench == 2) {
        unsigned slot = (unsigned)(frame % (GDL_NET_RING - 1)), back;
        t = ticks();
        gdl_netstate_dsave((int)slot, 0);
        series[DSAVE][nsamples] = (float)tick_us(ticks() - t);
        back = (unsigned)((frame + (GDL_NET_RING - 1) - bench_k % (GDL_NET_RING - 1)) % (GDL_NET_RING - 1));
        series[DRESTORE][nsamples] = 0;
        /* The live state into the spare slot, the slot k frames back in
         * (timed), then the spare back: the game runs on unchanged. */
        t = ticks();
        series[RSAVE][nsamples] = 0;
        if (gdl_netstate_dsave(GDL_NET_RING - 1, GDL_NET_NO_CHECK) == 0) {
            int r;
            series[RSAVE][nsamples] = (float)tick_us(ticks() - t);
            t = ticks();
            r = gdl_netstate_drestore((int)back, GDL_NET_MEMORY_ONLY);
            series[DRESTORE][nsamples] = (float)tick_us(ticks() - t);
            if (r != 0)
                d_refused++;
            if (gdl_netstate_drestore(GDL_NET_RING - 1, GDL_NET_MEMORY_ONLY) != 0) {
                printf("gdl: netstate bench: the spare slot didn't restore; bench off\n");
                bench = 0;
            }
        }
        series[WITHRB][nsamples] = series[CPU][nsamples] + series[DSAVE][nsamples] + series[DRESTORE][nsamples] +
                                   bench_k * (series[LOGIC][nsamples] + series[RSAVE][nsamples]);
        if (++nsamples >= every)
            report(frame);
        return;
    }

    cur ^= 1;
    t = ticks();
    got = gdl_netstate_save(snap[cur], snap_cap);
    series[SAVE][nsamples] = (float)tick_us(ticks() - t);
    /* The same bytes back: the cost of a restore, with nothing changed. */
    t = ticks();
    gdl_netstate_restore(snap[cur], got);
    series[RESTORE][nsamples] = (float)tick_us(ticks() - t);

    if (dump_path && frame == dump_frame) {
        FILE *f = fopen(dump_path, "wb");
        if (f) {
            fwrite(snap[cur], 1, got, f);
            fclose(f);
            printf("gdl: netstate: frame %llu's snapshot (%zu bytes) written to %s\n", (unsigned long long)frame,
                   got, dump_path);
        }
        pointer_census(snap[cur]);
    }
    if (nsamples % 30 == 29) {
        measure_delta(snap[cur], snap[cur ^ 1], got);
        measure_ever(snap[cur], got, frame);
    }
    /* A save of only the pages written in play so far: the same number of
     * 4 KB copies, scattered as they are, from the snapshot to the other
     * buffer (the live pages are the same bytes). */
    hot_us[nsamples] = 0;
    if (ever && baseline_len == got) {
        size_t pages = (got + 4095) / 4096;
        t = ticks();
        for (size_t i = 0; i < pages; i++)
            if (ever[i]) {
                size_t off = i * 4096, n = got - off < 4096 ? got - off : 4096;
                memcpy(snap[cur ^ 1] + off, snap[cur] + off, n);
            }
        hot_us[nsamples] = (float)tick_us(ticks() - t);
    }
    if (++nsamples >= every)
        report(frame);
}
