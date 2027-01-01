/* Who a frame waits for, and who left or came: net_who.h. */
#include "net_who.h"

#include "gdl_net.h"

#include <stdio.h>
#include <string.h>

void netwho_waiting(char *out, size_t n, int host_ok, unsigned in, unsigned late)
{
    int k = 0;

    if (!host_ok || !in) {
        snprintf(out, n, "the host");
        return;
    }
    late &= in;
    if (!late) {
        snprintf(out, n, "another player");
        return;
    }
    snprintf(out, n, late & (late - 1) ? "players " : "player ");
    for (int i = 0; i < 4; i++)
        if (late & (1u << i))
            snprintf(out + strlen(out), n - strlen(out), "%s%d", k++ ? ", " : "", i + 1);
}

int netwho_lost(uint64_t stuck_us, uint64_t quiet_us)
{
    return stuck_us >= NETWHO_LOST_US && quiet_us >= NETWHO_LOST_US;
}

const char *gdl_net_player_words(int what)
{
    return what == GDL_NET_LEFT ? "left the game" : what == GDL_NET_LOST ? "lost the connection"
         : what == GDL_NET_JOINED ? "joined the game" : NULL;
}
