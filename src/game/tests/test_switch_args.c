/* The settings a Switch's next run gets (net_title.c's switch_args): all
 * that next_env put, whatever their names, none of the last session's, and
 * short enough for the loader. */
#define GDL_TEST_SWITCH_ARGS
#include "../net_title.c"

static int fails;
static char args[2048]; /* as gdl_title_restart's, and the loader's */
static char *av[8];
int gdl_main_argc;
char **gdl_main_argv = av;
GdlConfig gdl_config;
static const char *room = "";

const char *gdl_net_room_code(void)
{
    return room;
}

const char *gdl_setting(const char *env)
{
    return getenv(env);
}

void gdl_platform_shutdown(void)
{
}

void gdl_net_close(int keep_room)
{
    (void)keep_room;
}

/* Restart now's (test_game_restart.c). */
void gdl_video_options_next_run(void (*fn)(const char *env, const char *value))
{
    (void)fn;
}

/* The value the next run gets for a setting, or NULL: the arguments split
 * at spaces, but for one that starts with a quote, as the loader's are. */
static const char *next_has(const char *name)
{
    static char one[2048];
    size_t n = strlen(name);
    int self = 1;

    for (const char *p = args; *p;) {
        const char *end;
        int q;
        if (*p == ' ') {
            p++;
            continue;
        }
        q = *p == '"';
        p += q;
        end = strchr(p, q ? '"' : ' ');
        if (!end)
            end = p + strlen(p);
        snprintf(one, sizeof one, "%.*s", (int)(end - p), p);
        if (!self && strncmp(one, name, n) == 0 && one[n] == '=')
            return one + n + 1;
        self = 0;
        p = end + (*end != 0);
    }
    return NULL;
}

static void want(const char *what, const char *name, const char *value)
{
    const char *v = next_has(name);

    if (!v == !value && (!v || strcmp(v, value) == 0))
        return;
    printf("FAIL %s: %s is %s, not %s\n", what, name, v ? v : "missing", value ? value : "missing");
    fails++;
}

/* A run started with these arguments, which ends with net.c's `next`. */
static void run(const char *what, const char *a1, const char *a2, const char *next, const char *then)
{
    static char self[] = "sdmc:/switch/Legacy Unbound/gdl.nro", b1[512], b2[512];

    for (int i = 0; i < ngiven; i++)
        put(given[i], NULL);
    snprintf(b1, sizeof b1, "%s", a1);
    snprintf(b2, sizeof b2, "%s", a2);
    av[0] = self;
    av[1] = b1;
    av[2] = b2;
    gdl_main_argc = 1 + (*a1 != 0) + (*a2 != 0);
    for (int i = 1; i < gdl_main_argc; i++) {
        char *eq = strchr(av[i], '='); /* as main.c does at start */
        *eq = 0;
        put(av[i], eq + 1);
        *eq = '=';
    }
    ngiven = 0; /* as at a run's start */
    next_env(next, then);
    args[0] = 0;
    if (switch_args(args, sizeof args) != 0) {
        printf("FAIL %s: the arguments don't fit\n", what);
        fails++;
    }
}

int main(void)
{
    char next[512], removed[300] = "";

    /* The host's own way back to its lobby, at its longest (net.c's
     * rejoin_handoff): sixteen players removed, every number at its widest. */
    for (int i = 0; i < 16; i++)
        strcat(removed, i ? ",255.255.255.255" : "255.255.255.255");
    snprintf(next, sizeof next,
             "host-online;GDL_NET_KEEP_ROOM=ABCDEF:65535:ffffffffffffffff:3;"
             "GDL_NET_ROOM_SET=1,1,4,2,2,65535,65535,255,1;GDL_NET_REMOVED=%s",
             removed);
    room = "ABCDEF";
    run("host", "GDL_NET_ROOM_SET=0,0,4,1,1,1,1,1,0", "GDL_LOG=sdmc:/a folder/gdl.log", next, NULL);
    want("host", "GDL_NET", "host-online");
    want("host", "GDL_NET_KEEP_ROOM", "ABCDEF:65535:ffffffffffffffff:3");
    want("host", "GDL_NET_ROOM_SET", "1,1,4,2,2,65535,65535,255,1");
    want("host", "GDL_NET_REMOVED", removed);
    want("host", "GDL_NET_LAST_ROOM", "ABCDEF");
    want("host", "GDL_RESTARTED", "1");
    want("host", "GDL_LOG", "sdmc:/a folder/gdl.log");
    printf("the longest: %u of %u characters\n", (unsigned)strlen(args), (unsigned)sizeof args);

    /* A joiner back to the lobby after a desync, online and on a LAN. */
    run("joiner", "", "", "join-online;GDL_NET_ROOM=ABCDEF;GDL_NET_BACK=1", NULL);
    want("joiner", "GDL_NET", "join-online");
    want("joiner", "GDL_NET_ROOM", "ABCDEF");
    want("joiner", "GDL_NET_BACK", "1");
    run("LAN joiner", "", "", "join;GDL_NET_ADDRESS=203.0.113.100:47474", NULL);
    want("LAN joiner", "GDL_NET", "join");
    want("LAN joiner", "GDL_NET_ADDRESS", "203.0.113.100:47474");

    /* A setting nothing here knows of. */
    run("new", "", "", "join;GDL_NET_SOMETHING_NEW=a b", "-;GDL_ANOTHER=2|off");
    want("new", "GDL_NET_SOMETHING_NEW", "a b");
    want("new", "GDL_ANOTHER", "2");
    want("new", "GDL_NET_THEN", "off");

    /* Back to the start screen: the last session's are gone, the player's
     * own stay. */
    run("start screen", "GDL_NET_ROOM_SET=0,1,4,1,1,1,1,1,0", "GDL_USER_DIR=sdmc:/my saves", NULL, NULL);
    want("start screen", "GDL_NET", "off");
    want("start screen", "GDL_NET_ROOM_SET", NULL);
    want("start screen", "GDL_NET_KEEP_ROOM", NULL);
    want("start screen", "GDL_USER_DIR", "sdmc:/my saves");

    printf("%s\n", fails ? "FAIL" : "PASS");
    return fails != 0;
}
