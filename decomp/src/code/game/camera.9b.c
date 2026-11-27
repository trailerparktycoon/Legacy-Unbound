/* code\game\camera.c, ninth part b: _LockCamera, calc_cam_speed. */

extern unsigned int vb_elapsed;

extern int lbl_00119AAC;     /* camera lock enabled */
extern int lbl_00BEBF98;
extern int lbl_00BEC01C;
extern int lbl_00BEC024;
extern float lbl_00BEBFF0;

void LockCamera(int a, int b)
{
    if (lbl_00119AAC == 0)
        return;
    lbl_00BEBF98 = b;
    lbl_00BEC01C = 1;
    if (lbl_00BEC024 < a)
        lbl_00BEC024 = a;
    if (b < 2 && lbl_00BEBFF0 < 0.9)
        lbl_00BEC024 = 0;
}

extern float lbl_001342BC;
extern float lbl_00134350;

void calc_cam_speed(float a, float b)
{
    float t;

    if (lbl_00BEBFF0 < 0.6) {
        lbl_001342BC = vb_elapsed * 0.7;
        lbl_00134350 = a;
    } else if (lbl_00BEBFF0 >= 0.9) {
        lbl_001342BC = vb_elapsed * 0.25;
        lbl_00134350 = b;
    } else {
        t = 0.9 - lbl_00BEBFF0;
        lbl_001342BC = t * 1.4999999999999996 + 0.25;
        lbl_00134350 = b - (b - a) * t * 3.33333333;
    }
}
