/* quick_chat.c: the lines over the game for a message said and for a player
 * who left, lost the connection or came mid-game. A line about a player who
 * is out keeps the hero's name, which the game clears, and the colour. The
 * game's memory, its font and its drawing are stubs: each letter drawn is
 * written down. */
#include "../quick_chat.c"

struct player players[4];
unsigned int player_pal[4] = {0xF0F000, 0x0000F0, 0xF00000, 0x00F000};
int OPTMENU_FONT, font_count = 1, mbfont_space[0x23];
struct Font *fonts[0x23];
static struct PBGLOBAL_BLIT screen = {1, 1, 0, 0, 512, 384};
static PBGLOBAL pb;
PBGLOBAL *pbg = &pb;
void (*gdl_net_chat_hook)(int port, int phrase);
void (*gdl_net_player_hook)(int port, int what);

static uint64_t clock_us = 1000000;
static char drawn[512]; /* the lines, each colour change as {RRGGBB} */
static size_t ndrawn;
static int failed;

uint64_t gdl_clock_us(void)
{
    return clock_us;
}
int gdl_net_active(void)
{
    return 1;
}
const char *gdl_net_chat_phrase(int phrase)
{
    return phrase == 4 ? "Good game" : NULL;
}
void MBBlitScaleSize(struct blitinst *blit, float scalex, float scaley)
{
    (void)blit;
    (void)scalex;
    (void)scaley;
}
void DrawBlit(struct blitinst *blit)
{
    const struct blitinst_letter *l = (const struct blitinst_letter *)blit;
    static unsigned int argb;
    static int y;

    if ((l->argb[0] & 0xFFFFFFu) == 0x10101u)
        return; /* the dark copy under it */
    if (ndrawn && l->y != y)
        ndrawn += (size_t)snprintf(drawn + ndrawn, sizeof(drawn) - ndrawn, "\n");
    if (!ndrawn || l->y != y || l->argb[0] != argb)
        ndrawn += (size_t)snprintf(drawn + ndrawn, sizeof(drawn) - ndrawn, "{%06X}",
                                   ((l->argb[0] & 0xFFFFFFu) - 0x10101u) << 1);
    ndrawn += (size_t)snprintf(drawn + ndrawn, sizeof(drawn) - ndrawn, "%c", (char)l->tex_idx);
    y = l->y;
    argb = l->argb[0];
}

static void shows(const char *what, const char *want)
{
    static struct player before[4];

    ndrawn = 0;
    drawn[0] = 0;
    memcpy(before, players, sizeof(players));
    gdl_quick_chat_draw();
    if (strcmp(drawn, want) != 0 || memcmp(before, players, sizeof(players)) != 0) {
        fprintf(stderr, "%s: drew\n%s\nnot\n%s\n", what, drawn, want);
        failed++;
    }
}

static void hero(int port, const char *name, int color)
{
    memset(&players[port], 0, sizeof(players[port])); /* as clear_player leaves it, near enough */
    memcpy(players[port].save.name, name, strlen(name) < 8 ? strlen(name) : 8);
    players[port].plyr_color = color;
}

int main(void)
{
    static struct blitinst_letter letters[128];
    static struct Font font;

    for (int c = ' '; c < 128; c++) {
        letters[c].tex_idx = (unsigned int)c;
        letters[c].blitw = 8;
    }
    font.Height = 16;
    font.Letters = letters;
    font.NLetters = 128;
    fonts[0] = &font;
    pb.blit_p = &screen;
    gdl_quick_chat_install();
    if (!gdl_net_chat_hook || !gdl_net_player_hook)
        return 1;

    hero(1, "ELF", 1);
    hero(2, "MERLIN", 2);
    shows("nothing yet", "");
    gdl_net_player_hook(2, GDL_NET_LEFT);
    shows("left", "{F00000}MERLIN{FEFEFE}left the game");
    hero(2, "", 0); /* the game takes the hero out */
    shows("left, cleared", "{F00000}MERLIN{FEFEFE}left the game");
    hero(2, "NEW", 3); /* someone else in the place: still who left */
    shows("left, taken", "{F00000}MERLIN{FEFEFE}left the game");
    clock_us += 3600000;
    shows("over", "");

    /* Good game, then gone: both lines keep the name. */
    gdl_net_chat_hook(1, 4);
    gdl_net_player_hook(1, GDL_NET_LOST);
    hero(1, "", 0);
    shows("said and lost", "{0000F0}ELF{FEFEFE}Good game\n{0000F0}ELF{FEFEFE}lost the connection");
    clock_us += 3600000;

    /* One who comes has no hero yet, then has. */
    hero(3, "", 3);
    gdl_net_player_hook(3, GDL_NET_JOINED);
    shows("joined", "{00F000}Player 4{FEFEFE}joined the game");
    hero(3, "SUMNER", 0);
    shows("joined, named", "{F0F000}SUMNER{FEFEFE}joined the game");
    clock_us += 3600000;

    /* Nothing for a port or an event that isn't one. */
    gdl_net_player_hook(4, GDL_NET_LEFT);
    gdl_net_player_hook(-1, GDL_NET_LEFT);
    gdl_net_player_hook(2, 9);
    gdl_net_chat_hook(2, 0);
    shows("no such", "");
    printf("quick_chat: %s\n", failed ? "FAILED" : "ok");
    return failed != 0;
}
