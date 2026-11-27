/* Communal, at the size shell3D.pdb gives; the linker allocated it after
 * every object's own .bss. The explicit zero initialiser keeps it in this
 * object's .bss (docs/build.md, "Data units"). */

unsigned char FirstLevel[0x4] = {0};
char *powerup_desc = 0; /* a pointer where C uses it */
unsigned char SecretWorld[0x4] = {0};
unsigned char PrevWorld[0x4] = {0};
