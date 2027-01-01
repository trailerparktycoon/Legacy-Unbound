/* The player's Downloads, Desktop or Documents folder on Linux. Windows and
 * macOS keep the English name on disk in every language; Linux names it in
 * the player's (~/Téléchargements), and xdg-user-dirs says which in
 * ~/.config/user-dirs.dirs: XDG_DOWNLOAD_DIR="$HOME/Téléchargements". */
#ifndef GDL_XDG_FOLDER_H
#define GDL_XDG_FOLDER_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* 1 with leaf's ("Downloads", "Desktop", "Documents") folder in out; 0 when
 * the file doesn't name one, and on every other system: the English name
 * under home then. */
static inline int gdl_xdg_folder(const char *home, const char *leaf, char *out, size_t n)
{
    int found = 0;
#if defined(__linux__) && !defined(__ANDROID__)
    const char *cfg = getenv("XDG_CONFIG_HOME"), *key;
    char path[1100], line[1200], *v, *e;
    FILE *f;

    key = strcmp(leaf, "Downloads") == 0 ? "XDG_DOWNLOAD_DIR=\""
        : strcmp(leaf, "Desktop") == 0   ? "XDG_DESKTOP_DIR=\""
        : strcmp(leaf, "Documents") == 0 ? "XDG_DOCUMENTS_DIR=\""
                                         : NULL;
    snprintf(path, sizeof path, "%s%s/user-dirs.dirs", cfg && *cfg ? cfg : home, cfg && *cfg ? "" : "/.config");
    if (!key || !(f = fopen(path, "r")))
        return 0;
    while (fgets(line, sizeof line, f)) {
        if (strncmp(line, key, strlen(key)) != 0 || !(e = strrchr(v = line + strlen(key), '"')))
            continue;
        *e = 0;
        /* "$HOME/" alone means there is no such folder. */
        if (strncmp(v, "$HOME/", 6) == 0 && v[6])
            found = snprintf(out, n, "%s/%s", home, v + 6) < (int)n;
        else if (*v == '/')
            found = snprintf(out, n, "%s", v) < (int)n;
    }
    fclose(f);
#else
    (void)home, (void)leaf, (void)out, (void)n;
#endif
    return found;
}

#endif
