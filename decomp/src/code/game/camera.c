/* code\game\camera.c, first part: 0x22DD0-0x22DF0 (del_msgs_at_start).
 * debug_camera_pos before it is camera.19.c (non-matching); the
 * register-argument statics after it (fix_radius, set_camera_mode,
 * ProcCamera) wait for the unit holding their callers. */

struct blitinst;

struct blitinst *MBRemoveBlit(struct blitinst *blit);

/* camera.c file static, still used by the asm */
extern struct blitinst *lbl_0013435C;

void del_msgs_at_start(void)
{
    if (lbl_0013435C) {
        MBRemoveBlit(lbl_0013435C);
        lbl_0013435C = 0;
    }
}
