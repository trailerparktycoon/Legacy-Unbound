/* code\mb\mb_stats.c */

/* The counters and timers MBPrintStats shows (MBPrintStats itself was
   dropped by the retail link). */
extern int MboxTimers[12];
extern int MboxCounts[12];

void MBInitStats(void)
{
    MboxCounts[0] = 0;
    MboxCounts[1] = 0;
    MboxCounts[2] = 0;
    MboxCounts[3] = 0;
    MboxCounts[4] = 0;
    MboxCounts[5] = 0;
    MboxCounts[6] = 0;
    MboxCounts[7] = 0;
    MboxCounts[9] = 0;
    MboxCounts[8] = 0;
    MboxCounts[10] = 0;
    MboxCounts[11] = 0;

    MboxTimers[0] = 0;
    MboxTimers[1] = 0;
    MboxTimers[2] = 0;
    MboxTimers[3] = 0;
    MboxTimers[4] = 0;
    MboxTimers[5] = 0;
    MboxTimers[6] = 0;
    MboxTimers[7] = 0;
    MboxTimers[9] = 0;
    MboxTimers[10] = 0;
    MboxTimers[11] = 0;
    MboxTimers[8] = 0;
}
