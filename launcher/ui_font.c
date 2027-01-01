/* Text (ui_font.h) over stb_truetype (public domain / MIT,
 * launcher/third_party). */
#include "ui_font.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "third_party/stb_truetype.h"

/* launcher/fonts, as byte arrays (cmake/embed_fonts.cmake). */
extern const unsigned char font_regular[], font_bold[], font_display[];

static stbtt_fontinfo faces[UI_NFACES];

typedef struct Glyph {
    int used, face, cp, size4; /* size in quarter pixels */
    int w, h, xoff, yoff;
    float advance; /* pixels */
    uint8_t *mask;
} Glyph;

#define CACHE_SIZE 4096
static Glyph cache[CACHE_SIZE];
static int cached;

int ui_font_init(void)
{
    const unsigned char *data[UI_NFACES] = {font_regular, font_bold, font_display};
    const char *alt = getenv("GDL_LAUNCHER_DISPLAY_FONT");
    int i;

    /* A .ttf to try as the display face, for comparing title fonts. */
    if (alt && *alt) {
        static unsigned char *buf;
        FILE *f = fopen(alt, "rb");
        long n;
        if (f && fseek(f, 0, SEEK_END) == 0 && (n = ftell(f)) > 0 && fseek(f, 0, SEEK_SET) == 0 &&
            (buf = (unsigned char *)malloc((size_t)n)) && fread(buf, 1, (size_t)n, f) == (size_t)n)
            data[UI_DISPLAY] = buf;
        if (f)
            fclose(f);
    }
    for (i = 0; i < UI_NFACES; i++)
        if (!stbtt_InitFont(&faces[i], data[i], stbtt_GetFontOffsetForIndex(data[i], 0)))
            return -1;
    return 0;
}

void ui_font_flush(void)
{
    int i;

    for (i = 0; i < CACHE_SIZE; i++)
        if (cache[i].used)
            free(cache[i].mask);
    memset(cache, 0, sizeof cache);
    cached = 0;
}

static float px_scale(int face, float px)
{
    return stbtt_ScaleForMappingEmToPixels(&faces[face], px);
}

static const Glyph *glyph(int face, int cp, float px)
{
    int size4 = (int)(px * 4.0f + 0.5f);
    unsigned hsh = ((unsigned)cp * 2654435761u) ^ ((unsigned)size4 * 40503u) ^ ((unsigned)face * 97u);
    Glyph *g;
    float s;
    int adv, lsb;

    if (cached >= CACHE_SIZE * 3 / 4)
        ui_font_flush();
    for (hsh %= CACHE_SIZE;; hsh = (hsh + 1) % CACHE_SIZE) {
        g = &cache[hsh];
        if (!g->used)
            break;
        if (g->face == face && g->cp == cp && g->size4 == size4)
            return g;
    }
    s = px_scale(face, size4 / 4.0f);
    g->used = 1;
    g->face = face;
    g->cp = cp;
    g->size4 = size4;
    stbtt_GetCodepointHMetrics(&faces[face], cp, &adv, &lsb);
    g->advance = adv * s;
    g->mask = stbtt_GetCodepointBitmap(&faces[face], s, s, cp, &g->w, &g->h, &g->xoff, &g->yoff);
    cached++;
    return g;
}

/* The next code point of a UTF-8 string, advancing *s. */
static int next_cp(const char **s)
{
    const unsigned char *p = (const unsigned char *)*s;
    int cp, n, i;

    if (p[0] < 0x80) cp = p[0], n = 1;
    else if ((p[0] & 0xE0) == 0xC0) cp = p[0] & 0x1F, n = 2;
    else if ((p[0] & 0xF0) == 0xE0) cp = p[0] & 0x0F, n = 3;
    else cp = p[0] & 0x07, n = 4;
    for (i = 1; i < n; i++) {
        if ((p[i] & 0xC0) != 0x80) {
            *s += i;
            return 0xFFFD;
        }
        cp = (cp << 6) | (p[i] & 0x3F);
    }
    *s += n;
    return cp;
}

float ui_text_width_tracked(UiCanvas *c, int face, float size, float track, const char *s)
{
    float px = size * c->scale, w = 0.0f;
    int n = 0;

    while (*s) {
        w += glyph(face, next_cp(&s), px)->advance;
        n++;
    }
    return w / c->scale + (n > 1 ? (n - 1) * track : 0.0f);
}

float ui_text_width(UiCanvas *c, int face, float size, const char *s)
{
    return ui_text_width_tracked(c, face, size, 0.0f, s);
}

float ui_font_ascent(UiCanvas *c, int face, float size)
{
    int asc, desc, gap;

    (void)c;
    stbtt_GetFontVMetrics(&faces[face], &asc, &desc, &gap);
    return asc * px_scale(face, size);
}

static FILE *text_log(void)
{
    static FILE *f;
    static int tried;

    if (!tried) {
        const char *path = getenv("GDL_UI_TEXTLOG");
        tried = 1;
        f = path && *path ? fopen(path, "wb") : NULL;
    }
    return f;
}

void ui_text_log_page(const char *name)
{
    FILE *f = text_log();

    if (f) {
        fprintf(f, "page %s\n", name);
        fflush(f);
    }
}

float ui_text_tracked(UiCanvas *c, int face, float size, float track, float x, float y, uint32_t color,
                      const char *s)
{
    float px = size * c->scale;
    float pen = (x + c->ox) * c->scale;
    int base = (int)floorf((y + c->oy) * c->scale + 0.5f);
    FILE *log = text_log();

    if (log && *s) {
        fprintf(log, "text %s\n", s);
        fflush(log);
    }
    while (*s) {
        const Glyph *g = glyph(face, next_cp(&s), px);
        if (g->mask)
            ui_blit_mask(c, g->mask, g->w, g->h, (int)floorf(pen + 0.5f) + g->xoff, base + g->yoff, color);
        pen += g->advance + track * c->scale;
    }
    return pen / c->scale - c->ox;
}

float ui_text(UiCanvas *c, int face, float size, float x, float y, uint32_t color, const char *s)
{
    return ui_text_tracked(c, face, size, 0.0f, x, y, color, s);
}

float ui_text_wrap(UiCanvas *c, int face, float size, float x, float y, float w, float lh, uint32_t color,
                   const char *s)
{
    char line[512];
    float used = 0.0f;

    while (*s) {
        int len = 0, fit = 0;
        /* The longest run of whole words that fits, or one word. */
        for (;;) {
            int end = len;
            while (s[end] && s[end] != ' ' && s[end] != '\n')
                end++;
            if (end >= (int)sizeof line)
                end = (int)sizeof line - 1;
            memcpy(line, s, (size_t)end);
            line[end] = 0;
            if (fit && ui_text_width(c, face, size, line) > w)
                break;
            fit = end;
            len = end;
            if (!s[end] || s[end] == '\n')
                break;
            len = end + 1;
        }
        memcpy(line, s, (size_t)fit);
        line[fit] = 0;
        ui_text(c, face, size, x, y + used, color, line);
        used += lh;
        s += fit;
        if (*s == ' ' || *s == '\n')
            s++;
    }
    return used;
}

const char *ui_fit_end(UiCanvas *c, int face, float size, float w, const char *s, char *out, int outsz)
{
    int n = (int)strlen(s);

    if (ui_text_width(c, face, size, s) <= w || outsz < 5)
        return s;
    if (n > outsz - 3)
        n = outsz - 3; /* what out has room for, less the letter below */
    while (n > 0) {
        do
            n--;
        while (n > 0 && ((unsigned char)s[n] & 0xC0) == 0x80);
        memcpy(out, s, (size_t)n);
        strcpy(out + n, "...");
        if (ui_text_width(c, face, size, out) <= w)
            break;
    }
    return out;
}

const char *ui_fit_mid(UiCanvas *c, int face, float size, float w, const char *s, char *out, int outsz)
{
    int n = (int)strlen(s), cut = 0;

    if (ui_text_width(c, face, size, s) <= w || outsz < 5)
        return s;
    for (cut = n + 4 > outsz ? n + 4 - outsz : 1; cut < n; cut++) { /* from what out has room for */
        int a = (n - cut) / 2, b = a + cut;
        while (a > 0 && ((unsigned char)s[a] & 0xC0) == 0x80)
            a--;
        while (b < n && ((unsigned char)s[b] & 0xC0) == 0x80)
            b++;
        memcpy(out, s, (size_t)a);
        memcpy(out + a, "...", 3);
        strcpy(out + a + 3, s + b);
        if (ui_text_width(c, face, size, out) <= w)
            break;
    }
    return out;
}

void ui_center_text(UiCanvas *c, int face, float size, float x, float y, float w, float h, uint32_t color,
                    const char *s)
{
    float tw = ui_text_width(c, face, size, s);
    ui_text(c, face, size, x + (w - tw) / 2, y + h / 2 + ui_font_ascent(c, face, size) * 0.36f, color, s);
}
