/* code\game\controls.c: the per-player control block (PDB type
 * PLAYERCONTROL, 0x3C bytes). */
#ifndef SHARED_PLAYERCONTROL_H
#define SHARED_PLAYERCONTROL_H

typedef struct PLAYERCONTROL {
    unsigned int inactive;  /* 0x00 */
    int levels;             /* 0x04 */
    int edges;              /* 0x08 */
    int repedges;           /* 0x0C */
    int specialdelay;       /* 0x10 */
    int special;            /* 0x14 */
    int lastspecial;        /* 0x18 */
    float joyang;           /* 0x1C */
    float joymag;           /* 0x20 */
    float fireang;          /* 0x24 */
    float firemag;          /* 0x28 */
    int scheme;             /* 0x2C enum CTRL_SCHEME */
    int rumble;             /* 0x30 */
    int autoaim;            /* 0x34 */
    int autoattack;         /* 0x38 */
} PLAYERCONTROL; /* 0x3C */

extern PLAYERCONTROL PlayerControl[4];

#endif
