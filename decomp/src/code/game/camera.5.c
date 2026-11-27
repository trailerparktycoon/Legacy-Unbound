/* code\game\camera.c, fifth part: _CameraNewPos (0x24EE0-0x24EF3). */

extern int lbl_00BEC00C;                /* position buffer count */
extern int lbl_00BEB5B0;                /* camera new position */

void CameraNewPos(int pos)
{
    lbl_00BEC00C = 0;
    lbl_00BEB5B0 = pos;
}
