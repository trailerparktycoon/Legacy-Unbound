/* code\game\pmotion.c (PMOTION.OBJ), 0x6CA50-0x6D450: PlayerCollideItems,
 * VerifyItemCol, DoExit, DoTransporter, PlayerGetTarget. All parked, nothing
 * here is a unit (not in splits.txt).
 *
 * Every one is a static with register arguments in the original:
 *   PlayerCollideItems: one argument in ebx, the rest on the stack
 *   VerifyItemCol:      eax, ecx, edx
 *   DoExit:             esi
 *   DoTransporter:      esi, edi, ebp
 *   PlayerGetTarget:    esi, edi, ebp, the rest on the stack
 * cl only gives a static a register convention when its callers are in the same
 * TU, and their callers (PlayerMotion and its helpers) lie after this range, so
 * they cannot be emitted from a unit that ends at 0x6D450. They wait for a
 * whole-file pmotion unit. */
