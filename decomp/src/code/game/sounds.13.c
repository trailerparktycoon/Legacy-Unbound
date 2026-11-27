/* code\game\sounds.c: AudioWithName (0x829E0-0x82BE0), from
 * sounds_whole.c (cc.py drops the functions outside this unit's
 * range). Not matching: cl adds the players base into a register where
 * the original folds it into each field's displacement, and the name and
 * colour variables swap registers (ebx/edi). Indexing players[player]
 * directly folds the base but moves the register argument to ecx, which
 * breaks every caller (matching sounds-10). AudioHasItem, which matches, is sounds.13b.c. The register-argument static AudioWithName is
 * GDL_STATIC, so other compilers link one global copy. */
#include "sounds_whole.c"
