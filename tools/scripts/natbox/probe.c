/* NAT-in-a-box probe: the game's own network code (net.c, net_wire.c) with
 * no game, for Linux network namespaces (tools/scripts/natbox/natbox.sh).
 *
 * It goes through the lobby exactly as the game does (online: the room,
 * the punch, the pings, the saves, the start) and then runs FRAMES frames
 * of lockstep with empty pads, the clock stepped here. The log says which
 * path each link took. Settings come from the environment (GDL_NET,
 * GDL_NET_SERVER, GDL_NET_ROOM or GDL_NET_ROOM_FILE, GDL_NET_PLAYERS, ...).
 * Exit 0 when the session reached FRAMES. */
#include "gdl_net.h"
#include "gdl_platform.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

GdlConfig gdl_config;
static uint64_t frame;
static char user_dir[512];

const char *gdl_setting(const char *env)
{
    return getenv(env);
}

int gdl_platform_poll(void)
{
    return 1;
}

uint64_t gdl_platform_set_vsync(int on)
{
    (void)on;
    return 0;
}

void gdl_clock_init(int fixed)
{
    (void)fixed;
}

void gdl_clock_set_frame_us(uint64_t us)
{
    (void)us;
}

uint64_t gdl_clock_frame(void)
{
    return frame;
}

void gdl_pad_local_state(GdlNetPad *st)
{
    memset(st, 0, sizeof(*st));
}

const char *gdl_xapi_user_dir(void)
{
    const char *d = getenv("GDL_USER_DIR");
    snprintf(user_dir, sizeof(user_dir), "%s", d && *d ? d : "/tmp/natbox-user");
    return user_dir;
}

void gdl_xapi_user_dir_reset(void)
{
}

int gdl_host_mkdirs(const char *path)
{
    char p[512];
    snprintf(p, sizeof(p), "%s", path);
    for (char *s = p + 1; *s; s++)
        if (*s == '/') {
            *s = 0;
            mkdir(p, 0755);
            *s = '/';
        }
    mkdir(p, 0755);
    return 0;
}

int main(void)
{
    const char *m = getenv("GDL_NET");
    unsigned frames = (unsigned)atoi(getenv("FRAMES") ? getenv("FRAMES") : "300");
    const char *room_file = getenv("GDL_NET_ROOM_FILE");

    setvbuf(stdout, NULL, _IOLBF, 0);
    gdl_xapi_user_dir();
    gdl_host_mkdirs(user_dir);
    if (m && room_file && strstr(m, "join")) {
        /* The host's code, from the file the host's log is copied to. */
        char code[16] = "", line[512];
        for (int tries = 0; tries < 200 && !code[0]; tries++) {
            FILE *f = fopen(room_file, "r");
            while (f && fgets(line, sizeof(line), f)) {
                char *c = strstr(line, "room code ");
                if (c)
                    snprintf(code, 7, "%s", c + 10);
            }
            if (f)
                fclose(f);
            if (!code[0])
                usleep(50000);
        }
        setenv("GDL_NET_ROOM", code, 1);
    }
    gdl_config.net = m && strstr(m, "host") ? 1 : m && strstr(m, "join") ? 2 : 0;
    if (gdl_net_start() != 0 || !gdl_net_active()) {
        printf("probe: no session\n");
        return 2;
    }
    for (frame = 1; frame <= frames; frame++)
        gdl_net_frame();
    printf("probe: %u frames\n", frames);
    return 0;
}
