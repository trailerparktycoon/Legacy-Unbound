/* code\game\pmotion.c (PMOTION.OBJ), 0x6D450-0x6DD90: PlayerDamageEnemy,
 * PlayerDamageItem, PlayerDamagePlayer, PlayerKnockback, PlayerWorldDamage,
 * ModifyPlayerDpos. All parked, nothing here is a unit (not in splits.txt).
 *
 * Every one is a static with register arguments in the original:
 *   PlayerDamageEnemy:  eax, edi, the rest on the stack
 *   PlayerDamageItem:   eax, edi, one on the stack
 *   PlayerDamagePlayer: edi, the rest on the stack
 *   PlayerKnockback:    esi, the rest on the stack
 *   PlayerWorldDamage:  eax, ebx, edi, the rest on the stack
 *   ModifyPlayerDpos:   ecx, edx, ebx, edi
 * cl only gives a static a register convention when its callers are in the same
 * TU, and their callers (PlayerMotion and its helpers) lie after this range, so
 * they cannot be emitted from a unit that ends at 0x6DD90. They wait for a
 * whole-file pmotion unit. */
