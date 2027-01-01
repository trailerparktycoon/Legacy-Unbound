/* Reviewing the HD textures (texpack_review.h, docs/hd-textures.md). */
#include "texpack_review.h"

#include "gdl_texpack.h"
#include "texpack_build.h"
#include "texpack_disc.h"

#include "launcher_core.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern const unsigned char hd_choices_shipped[];
extern const size_t hd_choices_shipped_size;

/* ---- choices ---- */

typedef struct {
    char text[256]; /* the line as it was, for comments and blank lines */
    char what[96], model[64];
    int parsed;
    int base; /* from the shipped picks: counted, never saved */
    int part; /* the line before it goes on: that was too long for one text */
} Line;

static Line *lines;
static int nlines, cap_lines;
static int unread; /* the file is there but couldn't be read: its lines aren't here */

const char *tr_shipped(void)
{
    static char *text;

    if (!text && (text = (char *)malloc(hd_choices_shipped_size + 1)) != NULL) {
        memcpy(text, hd_choices_shipped, hd_choices_shipped_size);
        text[hd_choices_shipped_size] = 0;
    }
    return text ? text : "";
}

const char *tr_choices_target(int dev, int *is_shipped)
{
    static char path[1100];
    FILE *f;

    if (dev) {
        snprintf(path, sizeof path, "%s/launcher/hd-textures-choices.txt", lc_root());
        if ((f = fopen(path, "r")) != NULL) {
            fclose(f);
            *is_shipped = 1;
            return path;
        }
    }
    *is_shipped = 0;
    snprintf(path, sizeof path, "%s/hd-textures-choices.txt", lc_user_dir());
    return path;
}

static void add_line(const char *buf, int base, int part)
{
    Line *l;

    if (nlines == cap_lines) {
        int nc = cap_lines ? cap_lines * 2 : 64;
        Line *nl = (Line *)realloc(lines, sizeof(Line) * (size_t)nc);
        if (!nl)
            return;
        lines = nl;
        cap_lines = nc;
    }
    l = &lines[nlines++];
    memset(l, 0, sizeof *l);
    snprintf(l->text, sizeof l->text, "%s", buf);
    l->parsed = !part && buf[0] != '#' && sscanf(buf, "%95s %63s", l->what, l->model) == 2;
    l->base = base;
    l->part = part;
    if (base && !l->parsed)
        nlines--; /* the shipped file's comments aren't ours to keep */
}

/* Adds the file's lines after those there are. 0, also when there is no
 * file, or -1 when it can't be read, as while another program holds it. */
static int read_lines(const char *path)
{
    FILE *f = tp_open_choices(path);
    char buf[256];
    int n = nlines, ok, part = 0, ended;

    if (!f)
        return errno == ENOENT ? 0 : -1;
    while (fgets(buf, sizeof buf, f)) {
        ended = strchr(buf, '\n') != NULL;
        buf[strcspn(buf, "\r\n")] = 0;
        add_line(buf, 0, part);
        part = !ended;
    }
    ok = !ferror(f);
    fclose(f);
    if (!ok)
        nlines = n;
    return ok ? 0 : -1;
}

/* Reads the file that couldn't be read before. The picks made since go
 * after its lines, so they count over them. 0 on success. */
static int read_again(const char *path)
{
    int first = 0, n = nlines, got;
    Line *made;

    while (first < n && lines[first].base)
        first++;
    made = (Line *)malloc(sizeof(Line) * (size_t)(n - first + 1));
    if (!made || read_lines(path) != 0) {
        free(made);
        return -1;
    }
    got = nlines - n;
    if (n > first && got > 0) {
        memcpy(made, lines + first, sizeof(Line) * (size_t)(n - first));
        memmove(lines + first, lines + n, sizeof(Line) * (size_t)got);
        memcpy(lines + first + got, made, sizeof(Line) * (size_t)(n - first));
    }
    free(made);
    unread = 0;
    return 0;
}

void tr_choices_load(const char *path, const char *base)
{
    char buf[256];

    nlines = 0;
    while (base && *base) {
        size_t n = strcspn(base, "\r\n");
        snprintf(buf, sizeof buf, "%.*s", (int)(n < sizeof buf - 1 ? n : sizeof buf - 1), base);
        add_line(buf, 1, 0);
        base += n;
        while (*base == '\r' || *base == '\n')
            base++;
    }
    unread = read_lines(path) != 0;
}

int tr_choices_save(const char *path)
{
    char tmp[1100];
    FILE *f;
    int i, ok;

    if (unread && read_again(path) != 0)
        return -1; /* saving now would lose what is in it */
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    if (!(f = fopen(tmp, "w")))
        return -1;
    for (i = 0; i < nlines && lines[i].base; i++) {
    }
    if (i == nlines)
        fprintf(f, "# HD texture choices (docs/hd-textures.md): \"* <model>\" for every texture,\n"
                   "# \"<FOLDER>/ <model>\" or \"<16-digit key> <model>\" for some; \"original\" keeps the game's own.\n");
    for (i = 0; i < nlines; i++) {
        if (lines[i].base)
            continue;
        if (lines[i].parsed) {
            int n = 0; /* where a note after the model starts */
            sscanf(lines[i].text, "%*95s %*63s%n", &n);
            fprintf(f, "%s %s%s", lines[i].what, lines[i].model, lines[i].text + n);
        } else {
            fprintf(f, "%s", lines[i].text);
        }
        if (i + 1 == nlines || !lines[i + 1].part)
            fprintf(f, "\n");
    }
    /* On a full disk the picks from before stay. */
    ok = !ferror(f);
    if (fclose(f) != 0 || !ok) {
        remove(tmp);
        return -1;
    }
    return tp_replace_file(tmp, path);
}

static int prefix_ieq(const char *s, const char *pre)
{
    for (; *pre; pre++, s++) {
        char a = *s == '\\' ? '/' : *s, c = *pre == '\\' ? '/' : *pre;
        if (a >= 'a' && a <= 'z') a = (char)(a - 32);
        if (c >= 'a' && c <= 'z') c = (char)(c - 32);
        if (a != c)
            return 0;
    }
    return 1;
}

/* The same folder or key, in any case and with either slash. */
static int same_line(const char *a, const char *b)
{
    return prefix_ieq(a, b) && strlen(a) == strlen(b);
}

/* The line for what: the file's own (base 0) first, else the shipped one
 * when any is 1. Of several the last, which is the one the build takes. */
static Line *find_line_in(const char *what, int any)
{
    int i, base;
    for (base = 0; base <= any; base++)
        for (i = nlines - 1; i >= 0; i--)
            if (lines[i].parsed && lines[i].base == base && same_line(lines[i].what, what))
                return &lines[i];
    return NULL;
}

static Line *find_line(const char *what)
{
    return find_line_in(what, 1);
}

const char *tr_choice_get(const char *what)
{
    Line *l = find_line(what);
    return l ? l->model : NULL;
}

void tr_choice_set(const char *what, const char *model)
{
    Line *l = find_line_in(what, 0);

    if (!model) {
        /* All of the file's lines for it, or an earlier one would count again. */
        for (; l; l = find_line_in(what, 0)) {
            int n = 1;
            while (l + n < lines + nlines && l[n].part)
                n++;
            memmove(l, l + n, sizeof(Line) * (size_t)(nlines - (l - lines) - n));
            nlines -= n;
        }
        return;
    }
    if (!l) {
        if (nlines == cap_lines) {
            int nc = cap_lines ? cap_lines * 2 : 64;
            Line *nl = (Line *)realloc(lines, sizeof(Line) * (size_t)nc);
            if (!nl)
                return;
            lines = nl;
            cap_lines = nc;
        }
        l = &lines[nlines++];
        memset(l, 0, sizeof *l);
        l->parsed = 1;
        snprintf(l->what, sizeof l->what, "%s", what);
    }
    snprintf(l->model, sizeof l->model, "%s", model);
}

const char *tr_choice_for(uint64_t key, const char *dir, int *from)
{
    char k[24], d[128];
    const char *best = NULL;
    size_t bestlen = 0;
    int i;

    snprintf(k, sizeof k, "%016llx", (unsigned long long)key);
    for (i = 0; i < nlines; i++)
        if (lines[i].parsed && strlen(lines[i].what) == 16 && prefix_ieq(lines[i].what, k)) {
            *from = 1;
            return find_line(lines[i].what)->model; /* the file's over the shipped */
        }
    snprintf(d, sizeof d, "%s/", dir);
    for (i = 0; i < nlines; i++) {
        const char *w = lines[i].what;
        size_t n = strlen(w);
        if (lines[i].parsed && n > bestlen && prefix_ieq(d, w)) {
            best = find_line(w)->model;
            bestlen = n;
        }
    }
    if (best) {
        *from = 2;
        return best;
    }
    *from = 0;
    best = tr_choice_get("*");
    return best ? best : tp_models[0].name;
}

void tr_pick(uint64_t key, const char *dir, const char *model)
{
    char what[24], want[64];
    int from;

    snprintf(want, sizeof want, "%s", model ? model : tr_choice_for(0, dir, &from));
    snprintf(what, sizeof what, "%016llx", (unsigned long long)key);
    tr_choice_set(what, NULL);
    if (strcmp(tr_choice_for(key, dir, &from), want) != 0)
        tr_choice_set(what, want);
}

/* ---- the index ---- */

typedef struct {
    uint64_t key;
    uint16_t w, h;
    int folder;
} Entry;

static Entry *entries;
static int nentries, cap_entries, index_ready;
static TrFolder *folders;
static int nfolders, cap_folders;

static int add_folder(const char *dir)
{
    if (nfolders && !strcmp(folders[nfolders - 1].dir, dir))
        return nfolders - 1;
    if (nfolders == cap_folders) {
        int nc = cap_folders ? cap_folders * 2 : 256;
        TrFolder *nf = (TrFolder *)realloc(folders, sizeof(TrFolder) * (size_t)nc);
        if (!nf)
            return -1;
        folders = nf;
        cap_folders = nc;
    }
    memset(&folders[nfolders], 0, sizeof(TrFolder));
    snprintf(folders[nfolders].dir, sizeof folders[0].dir, "%s", dir);
    return nfolders++;
}

static int add_entry(uint64_t key, int w, int h, const char *dir)
{
    int f = add_folder(dir);
    if (f < 0)
        return -1;
    if (nentries == cap_entries) {
        int nc = cap_entries ? cap_entries * 2 : 32768;
        Entry *ne = (Entry *)realloc(entries, sizeof(Entry) * (size_t)nc);
        if (!ne)
            return -1;
        entries = ne;
        cap_entries = nc;
    }
    entries[nentries].key = key;
    entries[nentries].w = (uint16_t)w;
    entries[nentries].h = (uint16_t)h;
    entries[nentries].folder = f;
    nentries++;
    folders[f].count++;
    return 0;
}

typedef struct {
    FILE *out;
    volatile int *done, *cancel;
} IndexWalk;

static int index_cb(void *u, uint64_t key, int w, int h, const unsigned char *rgba, const char *dir)
{
    IndexWalk *iw = (IndexWalk *)u;
    (void)rgba;
    if (add_entry(key, w, h, dir) != 0)
        return 1;
    if (iw->out)
        fprintf(iw->out, "%016llx %d %d %s\n", (unsigned long long)key, w, h, dir);
    if (iw->done)
        *iw->done = nentries;
    return iw->cancel && *iw->cancel;
}

int tr_index_build(const char *disc, const char *work_dir, volatile int *done, volatile int *cancel)
{
    char path[1100], tmp[1110], line[256];
    FILE *f;
    IndexWalk iw;
    int n, ok = 0;

    nentries = nfolders = 0;
    index_ready = 0;
    snprintf(path, sizeof path, "%s/review", work_dir);
    tp_mkdirs(path);
    snprintf(path, sizeof path, "%s/review/index.txt", work_dir);
    if ((f = fopen(path, "r")) != NULL) {
        while (fgets(line, sizeof line, f)) {
            unsigned long long k;
            int w, h;
            char dir[128];
            if (sscanf(line, "%llx %d %d %127s", &k, &w, &h, dir) == 4)
                add_entry((uint64_t)k, w, h, dir);
            else if (sscanf(line, "%llx %d %d", &k, &w, &h) == 3)
                add_entry((uint64_t)k, w, h, "");
        }
        fclose(f);
        if (nentries > 0) {
            index_ready = 1;
            return 0;
        }
    }
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    iw.out = fopen(tmp, "w");
    iw.done = done;
    iw.cancel = cancel;
    n = tp_disc_walk(disc, index_cb, &iw);
    if (iw.out) {
        ok = !ferror(iw.out);
        ok = fclose(iw.out) == 0 && ok;
    }
    if (n < 0 || (cancel && *cancel)) {
        remove(tmp);
        nentries = nfolders = 0;
        return -1;
    }
    /* Kept for the next time only when all of it was written: the page
     * would list the textures of half a disc from then on. */
    if (!ok || tp_replace_file(tmp, path) != 0)
        remove(tmp);
    index_ready = 1;
    return 0;
}

int tr_index_ready(void)
{
    return index_ready;
}

int tr_folder_count(void)
{
    return index_ready ? nfolders : 0;
}

const TrFolder *tr_folder_at(int i)
{
    return index_ready && i >= 0 && i < nfolders ? &folders[i] : NULL;
}

/* ---- one folder ---- */

static TrTex *texs;
static int ntexs, loaded = -1;

typedef struct {
    int tex;
    char model[64];
    unsigned char *px;
} Preview;
#define NPREVIEWS 24
static Preview previews[NPREVIEWS];
static int next_preview;

static void previews_free(void)
{
    int i;
    for (i = 0; i < NPREVIEWS; i++) {
        free(previews[i].px);
        memset(&previews[i], 0, sizeof previews[i]);
        previews[i].tex = -1;
    }
}

void tr_folder_free(void)
{
    int i;
    previews_free();
    for (i = 0; i < ntexs; i++)
        free(texs[i].orig);
    free(texs);
    texs = NULL;
    ntexs = 0;
    loaded = -1;
}

static void folder_dir(const char *work_dir, int i, char *out, size_t n)
{
    char safe[128];
    size_t k;
    snprintf(safe, sizeof safe, "%s", folders[i].dir[0] ? folders[i].dir : "root");
    for (k = 0; safe[k]; k++)
        if (safe[k] == '/' || safe[k] == '\\' || safe[k] == ':')
            safe[k] = '_';
    snprintf(out, n, "%s/review/%s", work_dir, safe);
}

typedef struct {
    int folder;
    TrTex *t;
    int n, cap;
} Collect;

static int belongs(int folder, uint64_t key)
{
    int i;
    for (i = 0; i < nentries; i++)
        if (entries[i].key == key)
            return entries[i].folder == folder;
    return 0;
}

static int collect_cb(void *u, uint64_t key, int w, int h, const unsigned char *rgba, const char *dir)
{
    Collect *c = (Collect *)u;
    int i, opaque = 1;
    (void)dir;
    for (i = 0; i < c->n; i++)
        if (c->t[i].key == key)
            return 0;
    if (!belongs(c->folder, key))
        return 0;
    if (c->n == c->cap) {
        int nc = c->cap ? c->cap * 2 : 64;
        TrTex *nt = (TrTex *)realloc(c->t, sizeof(TrTex) * (size_t)nc);
        if (!nt)
            return 1;
        c->t = nt;
        c->cap = nc;
    }
    for (i = 0; i < w * h; i++)
        if (rgba[i * 4 + 3] != 255) {
            opaque = 0;
            break;
        }
    c->t[c->n].key = key;
    c->t[c->n].w = w;
    c->t[c->n].h = h;
    c->t[c->n].opaque = opaque;
    c->t[c->n].orig = (unsigned char *)malloc((size_t)w * h * 4);
    if (c->t[c->n].orig)
        memcpy(c->t[c->n].orig, rgba, (size_t)w * h * 4);
    c->n++;
    return 0;
}

int tr_folder_load(int fi, const char *disc, const char *work_dir, const char *upscaler_dir,
                   const char *const *models, int nmodels, volatile int *step, volatile int *steps,
                   volatile int *cancel, char *err, int errsz)
{
    char base[1100], prep[1200], out[1200], done[1300], log[1200];
    Collect c;
    int m, i, need[TR_MAX_CANDIDATES], nneed = 0, r = 0;
    FILE *f;

    tr_folder_free();
    if (fi < 0 || fi >= nfolders) {
        snprintf(err, (size_t)errsz, "No such folder.");
        return -1;
    }
    memset(&c, 0, sizeof c);
    c.folder = fi;
    if (tp_disc_folder(disc, folders[fi].dir, collect_cb, &c) < 0) {
        snprintf(err, (size_t)errsz, "Couldn't read %s in %s.", folders[fi].dir, disc);
        return -1;
    }
    folder_dir(work_dir, fi, base, sizeof base);
    snprintf(log, sizeof log, "%s/upscaler.log", base);
    for (m = 0; m < nmodels && m < TR_MAX_CANDIDATES; m++) {
        snprintf(done, sizeof done, "%s/%s/done", base, models[m]);
        if ((f = fopen(done, "r")) != NULL)
            fclose(f);
        else
            need[nneed++] = m;
    }
    *steps = nneed + 1;
    *step = 1;
    snprintf(prep, sizeof prep, "%s/prep", base);
    if (nneed) {
        tp_dir_delete(prep);
        for (i = 0; i < c.n; i++)
            if (tp_write_prep(prep, c.t[i].key, c.t[i].orig, c.t[i].w, c.t[i].h, c.t[i].opaque) != 0) {
                snprintf(err, (size_t)errsz, "Couldn't write to %s: is the disk full?", base);
                r = -1;
                break;
            }
    }
    for (i = 0; r == 0 && i < nneed; i++) {
        m = need[i];
        snprintf(out, sizeof out, "%s/%s", base, models[m]);
        tp_dir_delete(out);
        r = tp_upscale_dir(upscaler_dir, models[m], prep, out, log, cancel);
        if (r == 0 && tp_count_files(out) < tp_count_files(prep))
            r = -1; /* it ran, but not every image came out */
        if (r < 0)
            snprintf(err, (size_t)errsz, "The upscaler failed on %s with %s (its log: %s).", folders[fi].dir,
                     models[m], log);
        if (r == 0) {
            snprintf(done, sizeof done, "%s/done", out);
            if ((f = fopen(done, "w")) != NULL)
                fclose(f);
        }
        *step = i + 2;
    }
    tp_dir_delete(prep);
    if (r != 0) {
        for (i = 0; i < c.n; i++)
            free(c.t[i].orig);
        free(c.t);
        return r;
    }
    texs = c.t;
    ntexs = c.n;
    loaded = fi;
    previews_free();
    return 0;
}

int tr_loaded_folder(void)
{
    return loaded;
}

int tr_tex_count(void)
{
    return ntexs;
}

const TrTex *tr_tex_at(int i)
{
    return i >= 0 && i < ntexs ? &texs[i] : NULL;
}

const unsigned char *tr_preview(int t, const char *model, const char *work_dir)
{
    char base[1100], dir[1200];
    int i;

    if (t < 0 || t >= ntexs || loaded < 0)
        return NULL;
    for (i = 0; i < NPREVIEWS; i++)
        if (previews[i].px && previews[i].tex == t && !strcmp(previews[i].model, model))
            return previews[i].px;
    folder_dir(work_dir, loaded, base, sizeof base);
    snprintf(dir, sizeof dir, "%s/%s", base, model);
    i = next_preview++ % NPREVIEWS;
    free(previews[i].px);
    previews[i].px = tp_load_upscaled(dir, texs[t].key, texs[t].w, texs[t].h, texs[t].opaque);
    previews[i].tex = t;
    snprintf(previews[i].model, sizeof previews[i].model, "%s", model);
    return previews[i].px;
}
