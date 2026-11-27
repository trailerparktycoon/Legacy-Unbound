/* code\game\camera.c, sixteenth part: _do_camera. Not a unit: a matching
 * draft. Non-matching C for do_camera and change_camera_mode is in camera.17.c.
 * It calls change_camera_mode, a register-argument static (num in ecx), so it
 * can only land in one unit with it. Apart from that the draft differs in
 * registers: cl keeps the 2000.0f store constant in ebp (the original stores
 * immediates and pushes ebx only around the camera loop), and the two short[2]
 * projection buffers sit at the other stack slots. Same output with the loops
 * written inline in do_camera. */

#if 0

#include <stdlib.h>

void MBWindowProject(float *point, float (*mat)[4], float *body, short *screen);
void MBCameraUpdate(float *pos, float (*uvs)[4]);
int PlayerOnMovingObject(void);

struct cam {
    int active;
    float mat[4][4];
    char pad44[0xEC - 0x44];
    int mode;
    char padF0[0x18C - 0xF0];
};

struct target {
    int type;
    char *obj;
    int w[4];
    float x0, y0, x1, y1;
    float x2, y2, x3, y3;
};

extern struct cam lbl_00BEB5E0[];        /* camera slots */
extern struct target lbl_00BEB260[15];
extern int lbl_00BEC05C;                 /* current camera */
extern int lbl_00BEBFEC;
extern int lbl_00119AAC;                 /* camera lock enabled */
extern int lbl_00134298;
extern int lbl_00134304;
extern int help;
extern int paused;
extern int vb_elapsed;

void __fastcall change_camera_mode(int num);
void move_camera(int num);
void ProcCamera(int arg);
void debug_camera_pos(void);

static __forceinline void project_targets(void)
{
    struct target *t;
    short b[2], a[2];
    float x, y;
    int i;

    for (i = 15, t = lbl_00BEB260; i != 0; i--, t++) {
        if (abs(t->type) == 1) {
            MBWindowProject((float *)(t->obj + 0x40), lbl_00BEB5E0[0].mat, 0, a);
            t->x0 = x = a[0];
            t->y0 = y = a[1];
            if (x < -2000.0) t->x0 = -2000.0f; else if (x > 2000.0) t->x0 = 2000.0f;
            if (y < -2000.0) t->y0 = -2000.0f; else if (y > 2000.0) t->y0 = 2000.0f;
            MBWindowProject((float *)(t->obj + 0x30), lbl_00BEB5E0[0].mat, 0, b);
            t->x1 = x = b[0];
            t->y1 = y = b[1];
            if (x < -2000.0) t->x1 = -2000.0f; else if (x > 2000.0) t->x1 = 2000.0f;
            if (y < -2000.0) t->y1 = -2000.0f; else if (y > 2000.0) t->y1 = 2000.0f;
        }
    }
}

static __forceinline void project_targets2(void)
{
    struct target *t;
    short b[2], a[2];
    float x, y;
    int i;

    for (i = 15, t = lbl_00BEB260; i != 0; i--, t++) {
        if (abs(t->type) == 1) {
            MBWindowProject((float *)(t->obj + 0x40), lbl_00BEB5E0[0].mat, 0, b);
            t->x2 = x = b[0];
            t->y2 = y = b[1];
            if (x < -2000.0) t->x2 = -2000.0f; else if (x > 2000.0) t->x2 = 2000.0f;
            if (y < -2000.0) t->y2 = -2000.0f; else if (y > 2000.0) t->y2 = 2000.0f;
            MBWindowProject((float *)(t->obj + 0x30), lbl_00BEB5E0[0].mat, 0, a);
            t->x3 = x = a[0];
            t->y3 = y = a[1];
            if (x < -2000.0) t->x3 = -2000.0f; else if (x > 2000.0) t->x3 = 2000.0f;
            if (y < -2000.0) t->y3 = -2000.0f; else if (y > 2000.0) t->y3 = 2000.0f;
        }
    }
}

void do_camera(void)
{
    int i;

    lbl_00119AAC = !PlayerOnMovingObject();
    project_targets();

    lbl_00134304 = 0;
    if (!(help | paused) && lbl_00134298 > 0)
        lbl_00134298 -= vb_elapsed;

    for (i = 0; i < 6; i++) {
        if (lbl_00BEB5E0[i].active == 1) {
            if (!(help | paused)) {
                lbl_00134304 = 0;
                change_camera_mode(i);
                move_camera(i);
            }
            if (lbl_00BEB5E0[i].mode)
                ProcCamera(lbl_00BEBFEC);
        }
    }

    project_targets2();
    debug_camera_pos();
    MBCameraUpdate(&lbl_00BEB5E0[lbl_00BEC05C].mat[3][0], lbl_00BEB5E0[lbl_00BEC05C].mat);
}
#endif
