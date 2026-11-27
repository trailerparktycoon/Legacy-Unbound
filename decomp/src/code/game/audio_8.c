/* code\game\audio.c: AudioReset to audio_stop_all (0x19E50-0x1A520), from the whole-object source
 * audio_whole.c. AudioReset calls AudioQueEmpty, which cl drops when it can see the body
 * (audio_whole.c, AUDIO_QUE_EXTERN). */
#define AUDIO_QUE_EXTERN
#include "audio_whole.c"
