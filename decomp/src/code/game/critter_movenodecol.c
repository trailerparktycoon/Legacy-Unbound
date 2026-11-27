/* code\game\critter.c: CritterMoveNodeCol (0x35240), dpos and tgtpos in
 * edi and ebx on the Xbox. Not a unit itself: critter_34_whole.c includes
 * it for its unit (critter.34b.c), and critter_ai_whole.c includes it so
 * cl gives its callers there the same register arguments; cc.py drops the
 * copies outside critter.34b.c. Needs LineCylinderCollide and fqdist
 * declared. */
GDL_STATIC int CritterMoveNodeCol(struct crit_inst *critter, float *dpos, float *tgtpos,
                                  float *colp, float tgtrad, float tgthht, int any)
{
    float tpos[4];
    float rad;
    float tcol[4];
    float nodenpos[4];
    float hht;
    float mindist = -1.0f;
    int mini = -1;
    float d;
    float *npos;
    int i;

    for (i = 0; i < critter->type->ncolnodes; i++) {
        if (critter->colnodes[i].mbnode
            && !(critter->colnodes[i].damage >= critter->colnodes[i].maxdamage)
            && (critter->colnodes[i].colnode->flags & 8)) {
            npos = critter->colnodes[i].worldmat[3];
            rad = tgtrad + critter->colnodes[i].colnode->rad;
            hht = tgthht + critter->colnodes[i].colnode->rad;
            nodenpos[0] = npos[0] + dpos[0];
            nodenpos[1] = npos[1] + dpos[1];
            nodenpos[2] = dpos[2] + npos[2];
            if (LineCylinderCollide(tgtpos, npos, nodenpos, tcol, rad, hht, 1)) {
                if (any) {
                    colp[0] = tcol[0];
                    colp[1] = tcol[1];
                    colp[2] = tcol[2];
                    return i + 1;
                }
                tpos[0] = tgtpos[0] - nodenpos[0];
                tpos[2] = tgtpos[2] - nodenpos[2];
                d = fqdist(tpos[0], tpos[2]);
                if (mini < 0 || d < mindist) {
                    mindist = d;
                    mini = i;
                    colp[0] = tcol[0];
                    colp[1] = tcol[1];
                    colp[2] = tcol[2];
                }
            }
        }
    }
    if (mini >= 0)
        return mini + 1;
    return 0;
}
