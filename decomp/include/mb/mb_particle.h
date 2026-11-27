/* Types of code\mb\mb_particle.cpp (layouts from shell3D.pdb). */
#ifndef MB_MB_PARTICLE_H
#define MB_MB_PARTICLE_H

struct mbnode;
struct ROMTEX;

typedef struct PSYSIPARM {
    float life_start;               /* 0x00 */
    float life_end;                 /* 0x04 */
    float fade_start;               /* 0x08 */
    float fade_end;                 /* 0x0C */
} PSYSIPARM;

typedef struct PSYSOPARM {
    float life_start;
    float life_slope;
    float fade_start;
    float fade_slope;
} PSYSOPARM;

typedef struct PSYSKPARM {
    float life_value;
    int life_anim;
    float fade_value;
    int fade_anim;
} PSYSKPARM;

typedef union PSYSPARM {
    PSYSIPARM i;
    PSYSOPARM o;
    PSYSKPARM k;
} PSYSPARM;

typedef enum PSYSPPARMS {
    MB_PSYSPPARM_blue = 0,
    MB_PSYSPPARM_green = 1,
    MB_PSYSPPARM_red = 2,
    MB_PSYSPPARM_intensity = 3,
    MB_PSYSPPARM_width = 4,
    MB_PSYSPPARM_END = 5
} PSYSPPARMS;

typedef struct PSYS {
    int id;                         /* 0x00 */
    char *worldname;                /* 0x04 */
    unsigned short *p_lst;          /* 0x08 */
    float (*init_dir_lst)[3];       /* 0x0C */
    float (*init_pos_lst)[3];       /* 0x10 */
    unsigned char *dir_use_lst;     /* 0x14 */
    unsigned char *pos_use_lst;     /* 0x18 */
    unsigned short dir_next;        /* 0x1C */
    unsigned short dir_last;        /* 0x1E */
    unsigned short pos_next;        /* 0x20 */
    unsigned short pos_last;        /* 0x22 */
    struct PSYS *next;              /* 0x24 */
    struct mbnode *node;            /* 0x28 */
    unsigned short flags;           /* 0x2C */
    unsigned short p_max;           /* 0x2E */
    unsigned short dir_max;         /* 0x30 */
    unsigned short pos_max;         /* 0x32 */
    unsigned char age_bits;         /* 0x34 */
    unsigned char dir_bits;         /* 0x35 */
    unsigned char pos_bits;         /* 0x36 */
    unsigned char e_phase;          /* 0x37 */
    unsigned short e_delay;         /* 0x38 */
    unsigned short e_life;          /* 0x3A */
    unsigned short e_fade;          /* 0x3C */
    float e_angle;                  /* 0x40 */
    float e_dir[3];                 /* 0x44 */
    float e_vol[3];                 /* 0x50 */
    int texcnt;                     /* 0x5C */
    unsigned char p_life;           /* 0x60 */
    unsigned char p_fade;           /* 0x61 */
    void (*dir_func)();             /* 0x64 */
    void (*pos_func)();             /* 0x68 */
    void (*ppos_func)();            /* 0x6C */
    unsigned short *p_oldest_ptr;   /* 0x70 */
    unsigned short *p_newest_ptr;   /* 0x74 */
    unsigned short p_oldest_age;    /* 0x78 */
    unsigned short p_newest_age;    /* 0x7A */
    float p_save_cnt;               /* 0x7C */
    short p_nactive;                /* 0x80 */
    short e_isvis;                  /* 0x82 */
    float p_speed;                  /* 0x84 */
    unsigned int p_texidx;          /* 0x88 */
    struct ROMTEX *p_tex;           /* 0x8C */
    unsigned int e_last_time;       /* 0x90 */
    unsigned int e_age;             /* 0x94 */
    float p_gravity;                /* 0x98 */
    float p_drag;                   /* 0x9C */
    float nearest_z;                /* 0xA0 */
    float max_dist;                 /* 0xA4 */
    float max_width;                /* 0xA8 */
    float vol_radius;               /* 0xAC */
    float pos_start[3];             /* 0xB0 */
    float pos_far[3];               /* 0xBC */
    float distsq;                   /* 0xC8 */
    float e_rate_rand;              /* 0xCC */
    PSYSPARM e_rate;                /* 0xD0 */
    PSYSPARM p_parms[5];            /* 0xE0 */
} PSYS;

typedef struct PSYSLIST {
    int cnt;                        /* 0x00 */
    PSYS *list;                     /* 0x04 */
} PSYSLIST;

typedef struct PSYSMEMBLOCK {
    int bytes;                      /* 0x00 */
    struct PSYSMEMBLOCK *next;      /* 0x04 */
    struct PSYSMEMBLOCK *prev;      /* 0x08 */
    int id;                         /* 0x0C */
} PSYSMEMBLOCK;

typedef struct PSYSMEMPOOL {
    unsigned int world_bytes;       /* 0x00 */
    unsigned int pool_bytes;        /* 0x04 */
    unsigned int free_bytes;        /* 0x08 */
    unsigned int free_cnt;          /* 0x0C */
    unsigned int alloc_cnt;         /* 0x10 */
    void *addr;                     /* 0x14 */
    PSYSMEMBLOCK *frst;             /* 0x18 */
    PSYSMEMBLOCK *last;             /* 0x1C */
    PSYSMEMBLOCK *next;             /* 0x20 */
} PSYSMEMPOOL;

typedef struct PSYSINFO {
    PSYSLIST active;                /* 0x00 */
    PSYSLIST removeq;               /* 0x08 */
    int max_id;                     /* 0x10 */
    unsigned int current_time;      /* 0x14 */
    float time_frac;                /* 0x18 */
    struct ROMTEX *default_tex_a;   /* 0x1C */
    struct ROMTEX *default_tex_xp;  /* 0x20 */
    PSYSMEMPOOL mempool;            /* 0x24 */
    int global_dir_max;             /* 0x48 */
    float (*global_dir_lst)[3];     /* 0x4C */
    unsigned char *global_dir_use_lst; /* 0x50 */
    short dir_idx;                  /* 0x54 */
    short pos_idx;                  /* 0x56 */
    int debug;                      /* 0x58 */
    int pdebug;                     /* 0x5C */
    int mdebug;                     /* 0x60 */
    struct PSYSDESCRIP *ddebug;     /* 0x64 */
    struct mbnode *ndebug;          /* 0x68 */
    struct mbnode *debug_node;      /* 0x6C */
    int cdebug;                     /* 0x70 */
    int wait[10];                   /* 0x74, enum PSYSWAIT */
} PSYSINFO;

typedef struct WORLDPSYS {
    unsigned int version;           /* 0x00 */
    short preset;                   /* 0x04 */
    char id;                        /* 0x06 */
    char dummy;                     /* 0x07 */
    int flags;                      /* 0x08, enum WORLDPSYS_FLAGS */
    int flag_enables;               /* 0x0C */
    int enables;                    /* 0x10, enum WORLDPSYS_ENABLES */
    int maxp;                       /* 0x14 */
    unsigned int maxdir;            /* 0x18 */
    unsigned int maxpos;            /* 0x1C */
    float e_lifefade[2];            /* 0x20 */
    float p_lifefade[2];            /* 0x28 */
    unsigned int reserved1;         /* 0x30 */
    unsigned int reserved2;         /* 0x34 */
    float e_angle;                  /* 0x38 */
    int p_texcnt;                   /* 0x3C */
    char p_texname[0x20];           /* 0x40 */
    float e_dir[3];                 /* 0x60 */
    float e_vol[3];                 /* 0x6C */
    float e_rate[4];                /* 0x78 */
    float e_rate_rand;              /* 0x88 */
    float p_gravity;                /* 0x8C */
    float p_drag;                   /* 0x90 */
    float p_speed;                  /* 0x94 */
    unsigned int p_rgba[4];         /* 0x98 */
    float p_width[4];               /* 0xA8 */
    float e_delay;                  /* 0xB8 */
    float p_reserved1b;             /* 0xBC */
    float p_reserved1c;             /* 0xC0 */
    float p_reserved1d;             /* 0xC4 */
    float p_reserved2[4];           /* 0xC8 */
    float p_reserved3[4];           /* 0xD8 */
    float p_reserved4[4];           /* 0xE8 */
    float p_reserved5[4];           /* 0xF8 */
    float p_reserved6[4];           /* 0x108 */
    float p_reserved7[4];           /* 0x118 */
    float p_reserved8a;             /* 0x128 */
    float p_reserved8b;             /* 0x12C */
    float p_reserved8c;             /* 0x130 */
    unsigned int checksum;          /* 0x134 */
} WORLDPSYS;

typedef struct PSYSDESCRIP {
    unsigned int pversion;          /* 0x00 */
    signed char dynamic;            /* 0x04 */
    signed char oneshot;            /* 0x05 */
    signed char forever;            /* 0x06 */
    signed char gravity;            /* 0x07 */
    signed char drag;               /* 0x08 */
    signed char notex_rgb;          /* 0x09 */
    signed char notex_a;            /* 0x0A */
    signed char fbadd;              /* 0x0B */
    signed char fbmul;              /* 0x0C */
    signed char sort;               /* 0x0D */
    signed char nozcompare;         /* 0x0E */
    signed char nozwrite;           /* 0x0F */
    signed char reserved[0x14];     /* 0x10 */
    unsigned int fields_used;       /* 0x24 */
    int max_particles;              /* 0x28 */
    int max_directions;             /* 0x2C */
    int max_positions;              /* 0x30 */
    struct mbnode *parent;          /* 0x34 */
    int preset_idx;                 /* 0x38 */
    float e_lifefade[2];            /* 0x3C */
    float p_lifefade[2];            /* 0x44 */
    float e_pos[3];                 /* 0x4C */
    float e_dir[3];                 /* 0x58 */
    float e_angle;                  /* 0x64 */
    float e_vol[3];                 /* 0x68 */
    float e_rate[4];                /* 0x74 */
    float e_rate_rand;              /* 0x84 */
    float p_gravity;                /* 0x88 */
    float p_drag;                   /* 0x8C */
    float p_speed;                  /* 0x90 */
    char p_texname1[0x28];          /* 0x94 */
    char *p_texname2;               /* 0xBC */
    unsigned int p_texidx;          /* 0xC0 */
    struct ROMTEX *p_romtex;        /* 0xC4 */
    unsigned int p_rgba[4];         /* 0xC8 */
    float p_width[4];               /* 0xD8 */
} PSYSDESCRIP;

#endif
