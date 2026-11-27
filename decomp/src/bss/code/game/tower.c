/* Uninitialised data of code/game/tower.c, at the sizes shell3D.pdb gives.
 * Explicit zero initialisers keep them in this object's .bss (docs/build.md,
 * "Data units"). They were file statics; they stay external while
 * the code that uses them is asm. */

float tower_garg_mtime[0x3] = {0};
int sumner_plyr_newlevel[0x4] = {0};
float tower_haveall_mtime = 0;
float tower_door_mtime[0x8] = {0};
char tbuf_00137BBC[0x20] = {0};
unsigned int TowerCounter = 0; /* a global; type not in the PDB, size from the next symbol */
struct mbnode *SumnerNode = 0; /* not in the PDB; a pointer where C uses it */
unsigned int SumnerAnimNow = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int SumnerHintTime = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int CrystalActiveTime = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int TowerNewPlayer = 0; /* a global; type not in the PDB, size from the next symbol */
struct mbnode *SumnerGhostNode = 0; /* not in the PDB; a pointer where C uses it */
float sumner_speech_time = 0;
int sumner_speech_idx = 0;
int sumner_speech_frame = 0;
int sumner_cam_active = 0;
int sumner_delay = 0;
int sumner_event_flag = 0;
int sumner_event_timer = 0;
struct mbnode *sumner_event_shownode = 0; /* PDB type */
struct item *sumner_event_showitem = 0; /* PDB type */
