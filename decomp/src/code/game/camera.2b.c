/* code\game\camera.c, ChangeWindow (0x232A0-0x233F6). Here for the 64-bit
 * builds, where InitCamera calls it. Matches with x1 declared before x0
 * (the other order gives [edi + esi] in the centre sum's lea). */

void MBWindowSetRegion(float left, float right, float top, float bottom, float fudge);

/* camera.c file statics, still used by the asm */
extern int lbl_00134280;
extern int lbl_00134320;
extern int lbl_001342DC;
extern int lbl_00134340;
extern int lbl_001342F4;
extern int lbl_00134364;
extern int lbl_00134310;
extern int lbl_00134274;
extern int lbl_0013432C;
extern float lbl_00BEBFD0;
extern float lbl_00BEBFAC;

void ChangeWindow(void)
{
    int x1 = lbl_00134320;
    int x0 = lbl_00134280;
    int y1;
    int y0;
    int hw = (int)((x1 - x0) * 0.5);
    int cx = (int)((x0 + x1 + 0) * 0.5);
    int hh;
    int cy;

    y1 = lbl_001342DC;
    y0 = lbl_00134340;
    hh = (int)((y1 - y0) * 0.5);
    cy = (int)((y0 + y1) * 0.5);

    lbl_00134364 = (int)(cx - hw * lbl_00BEBFD0);
    lbl_00134310 = (int)(cx + hw * lbl_00BEBFD0);
    lbl_00134274 = (int)(cy + hh * lbl_00BEBFAC);
    lbl_0013432C = (int)(cy - hh * lbl_00BEBFAC);

    if (lbl_00134364 < x0)
        lbl_00134364 = x0;
    if (lbl_00134310 > x1)
        lbl_00134310 = x1;
    if (lbl_00134274 > y1)
        lbl_00134274 = y1;
    if (lbl_0013432C < lbl_00134340)
        lbl_0013432C = lbl_00134340;

    MBWindowSetRegion((float)lbl_00134364, (float)lbl_00134310,
                      (float)lbl_00134274, (float)lbl_0013432C,
                      (float)lbl_001342F4);
}
