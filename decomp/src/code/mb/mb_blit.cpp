// code\mb\mb_blit.cpp: pbBlitNewPage and pbBlitSetTexture (corner_hilite
// after them is not matched yet; its draft is in mb_blit_draw.cpp).

extern "C" {
int pbTexLoaded(int model, int index, int mask);
int pbLoadTex(unsigned int texidx);
void pbPageEnd(int wait);
void FatalErrorC(const char *str, unsigned int color);

// The last texture and draw registers sent: unnamed file statics.
extern unsigned int lbl_0012CA18;
extern int blit_lastflags;     // mb_blit.6.cpp's statics (statics.txt)
extern int blit_lastzflags;
extern unsigned char lbl_00150F60;
extern char lbl_0012CA24[];     // "DRAWBLIT COULD NOT LOAD TEX"
}

void pbSetTexture(unsigned int texidx, unsigned char flags);

extern "C" void pbBlitNewPage(void)
{
    lbl_0012CA18 = -1;
    blit_lastflags = -1;
    blit_lastzflags = -1;
}

extern "C" void pbBlitSetTexture(unsigned int texidx)
{
    int model, index;

    if (texidx != lbl_0012CA18) {
        lbl_0012CA18 = texidx;
        lbl_00150F60 = 1;
        model = texidx >> 16;
        index = texidx & 0xffff;
        if (!pbTexLoaded(model, index, -1)) {
            if (!pbLoadTex(texidx)) {
                pbPageEnd(0);
                if (!pbLoadTex(texidx))
                    FatalErrorC(lbl_0012CA24, 0x800000);
            }
            pbTexLoaded(model, index, -1);
        }
        pbSetTexture(texidx, 0);
    }
}
