/* gamescope and the Steam Deck's screen from the environment
 * (gdl_gamescope.h). */
#include "gdl_gamescope.h"

#include <stdlib.h>
#include <string.h>

static int has_word(const char *list, const char *word)
{
    /* XDG_CURRENT_DESKTOP is a colon-separated list. */
    size_t n = strlen(word);
    const char *p = list;

    while (p && *p) {
        const char *end = strchr(p, ':');
        size_t len = end ? (size_t)(end - p) : strlen(p);
        if (len == n && strncmp(p, word, n) == 0)
            return 1;
        p = end ? end + 1 : NULL;
    }
    return 0;
}

const char *gdl_gamescope_from(const char *xdg_current_desktop, const char *steamdeck)
{
    if (xdg_current_desktop && has_word(xdg_current_desktop, "gamescope"))
        return "gamescope";
    if (steamdeck && strcmp(steamdeck, "1") == 0)
        return "Steam Deck";
    return NULL;
}

const char *gdl_gamescope(void)
{
    return gdl_gamescope_from(getenv("XDG_CURRENT_DESKTOP"), getenv("SteamDeck"));
}
