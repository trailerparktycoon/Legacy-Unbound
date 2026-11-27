/* code\game\sounds.c: AudioWelcome, AudioWelcomeBack and AudioNeedFood
 * (0x82C20-0x82D50), from sounds_whole.c (cc.py drops the functions outside
 * this unit's range), as they call the register-argument static
 * AudioWithName. */
#include "sounds_whole.c"

/* Greet the player by name when they join, or play the welcome alone. */
void AudioWelcome(int player, int named)
{
    int pan = pantab[player];

    if (named) {
        AudioWithName(10.0f, 0xC0083, player, -1, -1);
        return;
    }
    if (lbl_00BED368 <= 2)
        AudioAnyQueAdd4(1, 0xC0083, 224, pan, 2, -1.0f, 10.0f);
}

void AudioWelcomeBack(int player, int named)
{
    int pan = pantab[player];

    if (named) {
        AudioWithName(10.0f, 0xC0084, player, -1, -1);
        return;
    }
    if (lbl_00BED368 <= 2)
        AudioAnyQueAdd4(1, 0xC0084, 224, pan, 2, -1.0f, 10.0f);
}

/* "<name> needs food" and its escalations, by how hungry the player is. */
void AudioNeedFood(int level, int player)
{
    switch (level) {
    case 1:
        AudioWithName(1.0f, -1, player, 0x10005, -1);
        break;
    case 2:
        AudioWithName(1.0f, -1, player, 0x10003, -1);
        break;
    case 3:
        AudioWithName(0.5f, -1, player, 0x20000, -1);
        break;
    default:
        AudioWithName(2.0f, -1, player, 0x10004, -1);
        break;
    }
}
