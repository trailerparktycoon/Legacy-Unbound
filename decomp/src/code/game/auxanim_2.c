/* code\game\auxanim.c, a second run: DoTexScrollSub to DoTexModSeqSub
 * (0x1A9C0-0x1AC60), from auxanim_whole.c. CalcTexScroll takes scalep in
 * esi; auxanim.2.c holds it (statics.txt exports it), cc.py drops the copy
 * here (symbols_manual.txt names it _CalcTexScroll) and the callers call
 * that unit's. DoTexModSub (Parked) follows as a draft. */
#include "auxanim_whole.c"
