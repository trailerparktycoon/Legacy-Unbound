/* code\game\gauntworld.c, fourth part, second unit: 0x4A210-0x4A5A0
 * (LoadGauntWorldDone), the world loader's state machine: the world model,
 * the world data and animation, each enemy type's model and animation
 * tree, then the critters.
 *
 * A non-matching unit (nonmatching.txt), from the parked draft (matching
 * gauntworld chain, gauntworld.5.c under #if 0). Cases 1 and 21 break
 * early, which keeps their own state/time tails (cl shares one only for
 * cases 2, 11 and 13, as the original does); FileSize is taken before
 * StartFileRead's other arguments. All but two instructions match: in case
 * 13 the original loads enemy_typeidx before the done = -1 store, ours
 * after. Reading the index into a local first changes the registers, and
 * cl then merges case 13's tail into case 1's. abort is the second
 * parameter, as in the PDB. */
#include "shared/gauntworld.h"

struct atreelist;

/* The file reader's request, as world_2.c has it. */
struct fileinfo {
    void *complete;
    char *destbuf;
    int destbufsize;
    int bytes_read;
    int done;
};

void FinishEnemyLoad(int type);
void GetEnemyDir(char *buf, int type, int n);
void MBOX_BGLoadModelStart(char *dir, int model);
int MBOX_BGLoadModelDone(void);
int FileSize(const char *dir, const char *name);
struct fileinfo *StartFileRead(const char *dir, const char *name, int start, int destbufsize,
                               char *destbuf, void (*complete)(struct fileinfo *));
void CritterBGLoadFile(struct fileinfo *finfo);
void SetupAtreeList(struct atreelist *list, int model, int index);
int CritterLoadStartNext(void);
int CritterLoadDone(int abort);
void WorldLoadModelStart(char *dir);
int WorldLoadModelDone(void);
int StartLoadWorldAnim(char *dir);
int FinishLoadWorldAnim(void);
int LoadWorldDone(int abort);

extern int vb_counter;
extern int load_model_time;
extern int enemy_typeidx;
extern char load_world_dir[];
extern struct fileinfo *atree_finfo;
extern int EnemyType[8];
extern int lbl_00BD4BE0[8];                  /* EnemySubType stays unnamed */
extern int lbl_00BDB1E0[45];                 /* each enemy type's model */
extern struct atreelist *lbl_00BDAF80[45];   /* each enemy type's animation trees */
extern int lbl_0011E170;                     /* load state */
extern char lbl_0011E2B8[], lbl_0011E2C0[];

#define EnemySubType lbl_00BD4BE0
#define load_state lbl_0011E170
int LoadGauntWorldDone(int p, int abort)
{
    char dir[0x100];
    int type;
    int size;

    if (load_state < 0)
        return -1;
    if (abort < 0)
        return load_state == 0;
    switch (load_state) {
    case 0:
        WorldLoadModelStart(load_world_dir);
        load_state = 1;
        break;
    case 1:
        if (!WorldLoadModelDone())
            break;
        load_state = abort ? 0x64 : 2;
        load_model_time = vb_counter;
        break;
    case 2:
        if (LoadWorldDone(abort)) {
            load_state = abort ? 0x64 : 3;
            load_model_time = vb_counter;
        }
        break;
    case 3:
        load_state = StartLoadWorldAnim(load_world_dir) ? 4 : 5;
        break;
    case 4:
        if (FinishLoadWorldAnim()) {
            load_state = 5;
            load_model_time = vb_counter;
        }
        break;
    case 5:
        load_state = 10;
    case 10:
        type = EnemyType[enemy_typeidx];
        if (type >= 0) {
            GetEnemyDir(dir, type, EnemySubType[enemy_typeidx]);
            MBOX_BGLoadModelStart(dir, lbl_00BDB1E0[type]);
            load_state = 11;
        } else
            load_state = 14;
        break;
    case 11:
        if (MBOX_BGLoadModelDone()) {
            load_state = abort ? 0x64 : 12;
            load_model_time = vb_counter;
        }
        break;
    case 12:
        type = EnemyType[enemy_typeidx];
        if (lbl_00BDAF80[type]) {
            GetEnemyDir(dir, type, EnemySubType[enemy_typeidx]);
            size = FileSize(dir, lbl_0011E2B8);
            atree_finfo = StartFileRead(dir, lbl_0011E2C0, 0, size,
                                        (char *)lbl_00BDAF80[type], CritterBGLoadFile);
            load_state = 13;
        } else
            load_state = 14;
        break;
    case 13:
        if (atree_finfo->done) {
            atree_finfo->done = -1;
            SetupAtreeList(lbl_00BDAF80[EnemyType[enemy_typeidx]],
                           lbl_00BDB1E0[EnemyType[enemy_typeidx]], -1);
            load_state = abort ? 0x64 : 14;
            load_model_time = vb_counter;
        }
        break;
    case 14:
        if (EnemyType[enemy_typeidx] >= 0)
            FinishEnemyLoad(EnemyType[enemy_typeidx]);
        enemy_typeidx++;
        load_state = enemy_typeidx >= 8 ? 20 : 10;
        break;
    case 20:
        load_state = CritterLoadStartNext() ? 21 : 30;
        break;
    case 21:
        if (!CritterLoadDone(0))
            break;
        load_state = abort ? 0x64 : 20;
        load_model_time = vb_counter;
        break;
    case 30:
        load_state = 100;
        break;
    default:
        load_state = -1;
        return 1;
    }
    return 0;
}
