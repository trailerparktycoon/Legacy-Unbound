/* code\game\stats.c: session and game statistics flags. The retail link
 * kept only StatInitFlags and StatCloseAll; the rest were unreferenced. */

/* File statics in the original (PDB), defined in the asm data unit. */
extern unsigned char StartSessionFlag;
extern unsigned char StartGameFlag[4];

void StatInitFlags(void)
{
    StartSessionFlag = 0;
    *(int *)StartGameFlag = 0;
}

void StatCloseAll(void)
{
    if (StartSessionFlag)
        StartSessionFlag = 0;
}
