/* code\game\psfx.c, first unit: LoadPdataFile to PlayerSfxClearData
 * (0x72D90-0x73060). PlayerSfxInit is a register-argument static (pp in
 * edi, sfx in esi). */
#include "shared/player.h"
#include "game/psfx.h"

struct TEXDEF;
struct atreelist;
struct anode;
struct mbnode;


/* One player's model numbers: the first entry (0x00) and a second one
 * (0x24) the texture search falls back to. They are the model and model2
 * fields of the player's struct playermodelinfo (game/player.h's
 * lbl_00BCDA00, from 0x10). cl 13 (the Xbox build) reads them through the
 * name the original's code uses; other compilers through the models, since
 * there the struct holds 8-byte pointers and lbl_00BCDA10 is no name of
 * theirs. */
#if defined(_MSC_VER) && defined(_M_IX86)
struct pmodelidx {
    int first;                  /* 0x00 */
    char pad04[0x20];
    int second;                 /* 0x24 */
    char pad28[0x24];
}; /* 0x4C */
extern struct pmodelidx lbl_00BCDA10[4];
#define PMODEL_FIRST(i) (lbl_00BCDA10[i].first)
#define PMODEL_SECOND(i) (lbl_00BCDA10[i].second)
#else
#include "game/player.h"
#define PMODEL_FIRST(i) (lbl_00BCDA00[i].model)
#define PMODEL_SECOND(i) (lbl_00BCDA00[i].model2)
#endif

extern char player_desc[18][4];
extern int plyr_data_type[4];
extern char tbuf_00136AAC[0x20];
extern void *plyr_data_mem[16];
/* Communal globals (unnamed): each class's data file size, and the four
 * player data buffers and their fill. */
extern int lbl_00BB4EA0[16];
extern void *lbl_00BB4E80[4];
extern struct plyr_data *lbl_00BB4EE0[4]; /* PlayerData: pointers, so 64-bit builds clear each one */
extern int lbl_00B89170;            /* size of the last AllocFile */

extern char lbl_00124FA8[];         /* the data file name format */
extern char lbl_00124FB0[];         /* its directory, for FileExists */
extern char lbl_00124FB8[];         /* for AllocFile */
extern char lbl_00124FC0[];         /* for MLMReadFile */
extern char lbl_00124FC8[];         /* the read failed message */
extern char lbl_00124FFC[];         /* the missing file message */
extern char lbl_0012508C[];         /* a sound node's name format */

int sprintf(char *buf, const char *fmt, ...);
int FileExists(char *dir, char *name);
void *AllocFile(const char *dir, const char *name);
int MLMReadFile(const char *dir, const char *name, int maxsize, void *dest);
void FatalErrorf(char *fmt, ...);
void AudioEndGame(char *fmt, ...);
void *AllocMem(int amount);
int MBOX_FindTexture_Sub(char *name, struct TEXDEF **tex, int mbidx_min,
                         int mbidx_max, int err);
int MBOX_FindObject_Sub(char *string, int model_min, int model_max, int err);
int InitCustomEffect(struct atreelist *anim_list, char *fxdesc, int zmod,
                     int alpha);
void ClearCustomEffect(int idx);
struct anode *AtreeFindMbidxNode(struct anode *anode, int mbidx);
int AudioFindSound(char *name, int len, int warn);

#if !GDL_PTR32
/* psfx.h's sndidx handles: every node an effect has named, each once, at
 * its index. The nodes are a few per player model, and a reloaded model
 * often reuses the addresses, so the table fills slowly; when it is full
 * an effect gets no node (-1) and follows the player, as one without a
 * sound node does. */
#define PSFX_NODES 0x4000
static struct mbnode *psfx_nodes[PSFX_NODES];

int psfx_node_handle(struct mbnode *node)
{
    unsigned int i = (unsigned int)(((uintptr_t)node >> 4) * 2654435761u) % PSFX_NODES;
    unsigned int n;

    for (n = 0; n < PSFX_NODES; n++, i = (i + 1) % PSFX_NODES) {
        if (psfx_nodes[i] == node)
            return (int)i;
        if (!psfx_nodes[i]) {
            psfx_nodes[i] = node;
            return (int)i;
        }
    }
    return -1;
}

struct mbnode *psfx_handle_node(int snd)
{
    return psfx_nodes[snd];
}
#endif

/* Loads class alttype's player data file, or reads it again into the
 * memory it already has; returns its size, 0 when there is none. */
int LoadPdataFile(int alttype)
{
    sprintf(tbuf_00136AAC, lbl_00124FA8, player_desc[alttype]);
    if (FileExists(lbl_00124FB0, tbuf_00136AAC)) {
        if (!plyr_data_mem[alttype]) {
            plyr_data_mem[alttype] = AllocFile(lbl_00124FB8, tbuf_00136AAC);
            lbl_00BB4EA0[alttype] = lbl_00B89170;
        } else if (!MLMReadFile(lbl_00124FC0, tbuf_00136AAC, lbl_00BB4EA0[alttype],
                         plyr_data_mem[alttype]))
            FatalErrorf(lbl_00124FC8, tbuf_00136AAC);
    } else {
        AudioEndGame(lbl_00124FFC, tbuf_00136AAC);
        plyr_data_mem[alttype] = 0;
        lbl_00BB4EA0[alttype] = 0;
    }
    return lbl_00BB4EA0[alttype];
}

/* Loads every class's data file, then gives each player a buffer the
 * size of the largest. */
void InitPlyrData(void)
{
    int i;
    int size;
    int maxsize;

    maxsize = 0;
    for (i = 0; i < 16; i++) {
        plyr_data_mem[i] = 0;
        size = LoadPdataFile(i);
        if (size > maxsize)
            maxsize = size;
    }
    for (i = 0; i < 4; i++) {
        plyr_data_type[i] = -1;
        lbl_00BB4E80[i] = AllocMem(maxsize);
        lbl_00BB4EE0[i] = 0;
    }
}

/* Finds slot sfx's effect (a texture for texture-mod slots, else a custom
 * effect from list) and its sound (a node of the player's model for node
 * slots, else a sound by name). */
static void PlayerSfxInit(struct player *pp, struct plyr_sfx *sfx,
                          struct atreelist *list)
{
    struct anode *node;

    if (sfx->sfxidx == -1) {
        if (sfx->flags & 0xF000100) {
            int second;
            sfx->sfxidx = MBOX_FindTexture_Sub(sfx->fxdesc, 0,
                                               PMODEL_FIRST(pp->index),
                                               PMODEL_FIRST(pp->index), 0);
            second = PMODEL_SECOND(pp->index);
            if (!sfx->sfxidx)
                sfx->sfxidx = MBOX_FindTexture_Sub(sfx->fxdesc, 0,
                                                   second, second, 0);
            if (!sfx->sfxidx)
                sfx->sfxidx = MBOX_FindTexture_Sub(sfx->fxdesc, 0, -1, -1, 0);
        } else {
            sfx->sfxidx = InitCustomEffect(list, sfx->fxdesc, sfx->zmod,
                                           sfx->alphamod);
        }
    }
    if (sfx->sndidx == -1) {
        if (sfx->flags & 0xF000000) {
            if (sfx->snddesc[0]) {
                sprintf(tbuf_00136AAC, lbl_0012508C, pp->prefix, sfx->snddesc);
                node = AtreeFindMbidxNode(pp->atree.root,
                                          MBOX_FindObject_Sub(tbuf_00136AAC,
                                                              pp->model,
                                                              pp->model, 1));
                if (node)
                    sfx->sndidx = PSFX_NODE_TO_SND(*(struct mbnode **)node);
                else
                    sfx->sndidx = -1;
            } else
                sfx->sndidx = -1;
        } else if (sfx->snddesc[0])
            sfx->sndidx = AudioFindSound(sfx->snddesc, 0, 1);
        else
            sfx->sndidx = -1;
    }
}

/* Clears num slots from sfx, then sets each one up for player pp. */
void PlayerSfxInitData(struct player *pp, struct plyr_sfx *sfx, int num,
                       struct atreelist *atreelist)
{
    int i;

    for (i = 0; i < num; i++) {
        sfx[i].sfxidx = -1;
        sfx[i].sndidx = -1;
    }
    for (i = 0; i < num; i++)
        PlayerSfxInit(pp, &sfx[i], atreelist);
}

/* Frees the custom effects of num slots from sfx. */
void PlayerSfxClearData(struct plyr_sfx *sfx, int num)
{
    int i;

    for (i = 0; i < num; i++, sfx++) {
        if (!(sfx->flags & 0xF000100) && sfx->sfxidx >= 0) {
            ClearCustomEffect(sfx->sfxidx);
            sfx->sfxidx = -1;
        }
    }
}
