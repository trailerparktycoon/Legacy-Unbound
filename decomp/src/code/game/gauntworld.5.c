/* code\game\gauntworld.c, fifth part: 0x4A5A0-0x4A650 (WorldExplosion).
 * LoadGauntWorldStart (0x49F30) and LoadGauntWorldDone (0x4A210) stay
 * parked. From the gauntworld matching chain (gauntworld-03), with
 * EffectHeaders typed. Non-matching (config/xbox/nonmatching.txt): the logic and
 * instructions are the original's, but our cl keeps pos in ebx and the
 * damage type in edi where the original has them the other way round. */

int StartFXMissile(int fx, float *pos, float *vel, float maxlen, int flags,
                   int fxhit, int killsound, int wallsnd);
void SfxSetDamage(int idx, float damage, int type, float radius, float delay,
                  int owner);
void ScaleFX(int idx, float sx, float sy, float sz);
void AudioWorldExplosion(float *pos);

extern int lbl_00BD4C00;                     /* CurWorld */
#define CurWorld lbl_00BD4C00

struct atreeheader;
struct fxhdr {
    struct atreeheader *hdr;
    int zmod;
    int alpha;
};
extern struct fxhdr EffectHeaders[0xda];
/* EffectHeaders[94].hdr (0xBAECA8): whether effect 0x5E is loaded. */
#define effect_word_468 (EffectHeaders[94].hdr)

int WorldExplosion(float *pos)
{
    int type;
    int fx;
    int idx;
    float rad;
    float scale;

    scale = 1.0f;
    switch (CurWorld) {
    case 9:
    case 11:
        fx = 0x5E;
        type = 0x800;
        rad = 6.0f;
        if (!effect_word_468) {
            fx = 0x16;
            type = 0x21;
        }
        break;
    default:
        rad = 5.0f;
        scale = 1.5f;
        fx = 0x16;
        type = 0x21;
        break;
    }
    idx = StartFXMissile(fx, pos, 0, 0.0f, 0x2B, 0, 4, 0);
    SfxSetDamage(idx, 50.0f, type, rad, 0.0f, 0);
    ScaleFX(idx, scale, 1.0f, scale);
    AudioWorldExplosion(pos);
    return idx;
}
