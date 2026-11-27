/* code\mb\pb_irqhandle.c: pbResetSeqCnt. The rest of the file is folded or
 * not linked; its .bss is src/bss/code/mb/pb_irqhandle.c. */

extern unsigned short pb_last_geom_seq;

void pbResetSeqCnt(void)
{
    pb_last_geom_seq = 0;
}
