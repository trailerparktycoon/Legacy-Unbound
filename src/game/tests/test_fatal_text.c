/* The game's fatal errors (fatal_log.c): the text is in fatal.txt with the
 * run files, where the start screen looks for it, before the hook that starts
 * the game again is called; without the hook the run ends. */
#include "gdl_run.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void gdl_fatal_text(const char *msg);
extern void (*gdl_fatal_hook)(int code);

static void hook(int code)
{
    char text[200] = "";
    FILE *f = fopen(gdl_run_path("fatal.txt"), "r");

    if (f) {
        if (!fgets(text, sizeof text, f))
            text[0] = 0;
        fclose(f);
        remove(gdl_run_path("fatal.txt"));
    }
    printf("fatal_text: %s, code %d\n", strstr(text, "a made-up error") ? "ok" : "not in fatal.txt", code);
    fflush(stdout);
    exit(0);
}

int main(void)
{
    remove(gdl_run_path("fatal.txt"));
    gdl_fatal_hook = hook;
    gdl_fatal_text("a made-up error");
    printf("fatal_text: went on\n");
    return 1;
}
