/* Communal, at the size shell3D.pdb gives; the linker allocated it after
 * every object's own .bss. The explicit zero initialiser keeps it in this
 * object's .bss (docs/build.md, "Data units"). */

unsigned char EmergencyMessageFlag[0x1] = {0};
unsigned char EmergencyMessageTempFlag[0x1] = {0};
