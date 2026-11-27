/* code\game\controls.c, a fourth run: DisablePlayerControls and
 * EnablePlayerControls (0x2F0E0-0x2F110). */

extern int disable_player_controls;

void ResetPlayerControls(void);
void ClearAllPlayerControls(int n);

void DisablePlayerControls(void)
{
    ResetPlayerControls();
    ClearAllPlayerControls(4);
    disable_player_controls = 1;
}

void EnablePlayerControls(void)
{
    ResetPlayerControls();
    ClearAllPlayerControls(4);
}