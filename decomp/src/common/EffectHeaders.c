/* Communal, at the size shell3D.pdb gives; the linker allocated it after
 * every object's own .bss. The explicit zero initialiser keeps it in this
 * object's .bss (docs/build.md, "Data units"). */

struct atreeheader;

/* An effect type's tree and draw settings, as sfx.5b.c reads them. */
struct fxhdr {
    struct atreeheader *hdr;    /* 0x0 */
    int zmod;                   /* 0x4 */
    int alpha;                  /* 0x8 */
};

struct fxhdr EffectHeaders[0xDA] = {0}; /* C's type (sfx.5b.c) */
