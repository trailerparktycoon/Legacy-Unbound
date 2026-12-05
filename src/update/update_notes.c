/* A release's notes (its GitHub "body", Markdown) as the plain lines the
 * update pages show (gdl_update.h, gdl_release_notes). No network, no
 * allocation: gdl_ui_shots and the tests link it on its own. */
#include "gdl_update.h"

#include <ctype.h>
#include <string.h>

typedef struct Out {
    char *p;
    size_t n, cap;
    int full;
} Out;

static void put(Out *o, const char *s, size_t n)
{
    if (o->full)
        return;
    if (o->n + n + 1 > o->cap) {
        o->full = 1;
        return;
    }
    memcpy(o->p + o->n, s, n);
    o->n += n;
    o->p[o->n] = 0;
}

static void putc_(Out *o, char c)
{
    put(o, &c, 1);
}

static int word_char(int c)
{
    return isalnum(c) || (c & 0x80);
}

/* One line's inline Markdown: links and code to their text, images and
 * tags dropped, emphasis dropped but **bold** kept (the pages draw it),
 * escapes and the common entities undone. */
static void inline_md(Out *o, const char *s, size_t n)
{
    static const struct {
        const char *name, *text;
    } ents[] = {{"&amp;", "&"}, {"&lt;", "<"}, {"&gt;", ">"}, {"&quot;", "\""}, {"&#39;", "'"}, {"&nbsp;", " "}};
    size_t i = 0, k;

    while (i < n) {
        char c = s[i];
        if (c == '\\' && i + 1 < n && ispunct((unsigned char)s[i + 1])) {
            putc_(o, s[i + 1]);
            i += 2;
        } else if (c == '!' && i + 1 < n && s[i + 1] == '[') {
            /* An image: nothing to show. */
            const char *close = memchr(s + i, ']', n - i);
            if (close && close + 1 < s + n && close[1] == '(') {
                const char *end = memchr(close, ')', (size_t)(s + n - close));
                i = end ? (size_t)(end - s) + 1 : n;
            } else {
                i++;
            }
        } else if (c == '[') {
            /* A link: its text, without the address. */
            const char *close = memchr(s + i, ']', n - i);
            if (close && close + 1 < s + n && close[1] == '(' && memchr(close, ')', (size_t)(s + n - close))) {
                const char *end = memchr(close, ')', (size_t)(s + n - close));
                inline_md(o, s + i + 1, (size_t)(close - s) - i - 1);
                i = (size_t)(end - s) + 1;
            } else {
                putc_(o, c);
                i++;
            }
        } else if (c == '<') {
            /* An autolink's address, or a tag dropped. */
            const char *end = memchr(s + i, '>', n - i);
            if (end && i + 1 < n && (isalpha((unsigned char)s[i + 1]) || s[i + 1] == '/' || s[i + 1] == '!')) {
                if (!strncmp(s + i + 1, "http", 4))
                    put(o, s + i + 1, (size_t)(end - s) - i - 1);
                i = (size_t)(end - s) + 1;
            } else {
                putc_(o, c);
                i++;
            }
        } else if (c == '`') {
            i++;
        } else if ((c == '*' || c == '_') && i + 1 < n && s[i + 1] == c) {
            put(o, "**", 2);
            i += 2;
        } else if (c == '*') {
            i++;
        } else if (c == '_' && !(i > 0 && word_char((unsigned char)s[i - 1]) && i + 1 < n &&
                                 word_char((unsigned char)s[i + 1]))) {
            i++; /* emphasis; a_name keeps its underscore */
        } else if (c == '&') {
            for (k = 0; k < sizeof ents / sizeof ents[0]; k++)
                if (!strncmp(s + i, ents[k].name, strlen(ents[k].name)) &&
                    strlen(ents[k].name) <= n - i)
                    break;
            if (k < sizeof ents / sizeof ents[0]) {
                put(o, ents[k].text, strlen(ents[k].text));
                i += strlen(ents[k].name);
            } else {
                putc_(o, c);
                i++;
            }
        } else {
            putc_(o, c);
            i++;
        }
    }
}

static int has_bold(const char *s, size_t n)
{
    size_t i;

    for (i = 0; i + 1 < n; i++)
        if (s[i] == '*' && s[i + 1] == '*')
            return 1;
    return 0;
}

static size_t list_item(const char *s, size_t n, char *num, size_t numsz);
static const char *next_line(const char *p, size_t *n);

/* Whether a bold line is a heading by what follows it: nothing, a gap or
 * a list. */
static int bold_alone(const char *p)
{
    char num[8];
    size_t n;
    const char *s = next_line(p, &n);

    return !s || !n || list_item(s, n, num, sizeof num);
}

/* A list item's marker and where its text starts, or 0. */
static size_t list_item(const char *s, size_t n, char *num, size_t numsz)
{
    size_t i = 0;

    num[0] = 0;
    if (n >= 2 && (s[0] == '-' || s[0] == '*' || s[0] == '+') && s[1] == ' ')
        return 2;
    while (i < n && i < 4 && isdigit((unsigned char)s[i]))
        i++;
    if (i > 0 && i + 1 < n && (s[i] == '.' || s[i] == ')') && s[i + 1] == ' ' && i + 2 < numsz) {
        memcpy(num, s, i + 1);
        num[i] = '.';
        num[i + 1] = 0;
        return i + 2;
    }
    return 0;
}

/* Whether a table row is the line under its header (| --- | :-: |). */
static int table_rule(const char *s, size_t n)
{
    size_t i;

    for (i = 0; i < n; i++)
        if (!strchr("|-: \t", s[i]))
            return 0;
    return memchr(s, '-', n) != NULL;
}

/* The line after p's: where it starts and its length, without indent. */
static const char *next_line(const char *p, size_t *n)
{
    const char *eol;

    if (!p)
        return NULL;
    while (*p == ' ' || *p == '\t')
        p++;
    eol = strchr(p, '\n');
    *n = eol ? (size_t)(eol - p) : strlen(p);
    if (*n && p[*n - 1] == '\r')
        (*n)--;
    return p;
}

/* Whether a line is a thematic break (---, ***, ___). */
static int rule(const char *s, size_t n)
{
    size_t i, marks = 0;

    for (i = 0; i < n; i++) {
        if (s[i] == '-' || s[i] == '*' || s[i] == '_')
            marks++;
        else if (s[i] != ' ')
            return 0;
    }
    return marks >= 3;
}

size_t gdl_release_notes(const char *md, char *out, size_t cap)
{
    Out o = {out, 0, cap, 0};
    const char *p = md;
    int fence = 0, comment = 0;
    /* What the last line put out: 0 nothing yet or a gap, 1 a paragraph,
     * 2 a list item (both take a following plain line), 3 a heading. */
    int last = 0;

    if (!cap)
        return 0;
    out[0] = 0;
    while (p && *p) {
        const char *eol = strchr(p, '\n');
        size_t n = eol ? (size_t)(eol - p) : strlen(p), indent = 0, at;
        const char *s = p;
        char num[8];

        p = eol ? eol + 1 : NULL;
        if (n && s[n - 1] == '\r')
            n--;
        while (indent < n && (s[indent] == ' ' || s[indent] == '\t'))
            indent++;
        s += indent;
        n -= indent;
        if (comment) {
            const char *end = n >= 3 ? strstr(s, "-->") : NULL;
            if (end && end < s + n)
                comment = 0;
            continue;
        }
        if (n >= 4 && !strncmp(s, "<!--", 4)) {
            const char *end = strstr(s, "-->");
            comment = !end || end >= s + n;
            continue;
        }
        if (n >= 3 && (!strncmp(s, "```", 3) || !strncmp(s, "~~~", 3))) {
            fence = !fence;
            continue;
        }
        if (fence) {
            if (last)
                putc_(&o, '\n');
            put(&o, s, n);
            last = 3;
            continue;
        }
        if (!n || rule(s, n)) {
            if (last)
                putc_(&o, '\n');
            last = 0;
            continue;
        }
        while (n && s[0] == '>') {
            s++;
            n--;
            while (n && s[0] == ' ')
                s++, n--;
        }
        if (s[0] == '#') {
            size_t h = 0;
            while (h < n && s[h] == '#')
                h++;
            if (h <= 6 && (h == n || s[h] == ' ')) {
                while (h < n && s[h] == ' ')
                    h++;
                while (n > h && (s[n - 1] == '#' || s[n - 1] == ' '))
                    n--;
                if (o.n)
                    put(&o, last ? "\n\n" : "\n", last ? 2 : 1);
                put(&o, "# ", 2);
                inline_md(&o, s + h, n - h);
                last = 3;
                continue;
            }
        }
        if (s[0] == '|') {
            /* A table: a row per item, its cells joined; the header row
             * and the rule under it are dropped. */
            size_t nn, i, a = 1;
            const char *nx = next_line(p, &nn);
            int first = 1;
            if (table_rule(s, n) || (nx && nn && nx[0] == '|' && table_rule(nx, nn)))
                continue;
            if (o.n)
                putc_(&o, '\n');
            put(&o, "- ", 2);
            for (i = 1; i <= n; i++) {
                if (i < n && s[i] != '|')
                    continue;
                while (a < i && s[a] == ' ')
                    a++;
                {
                    size_t b = i;
                    while (b > a && s[b - 1] == ' ')
                        b--;
                    if (b > a) {
                        if (!first)
                            put(&o, ": ", 2);
                        inline_md(&o, s + a, b - a);
                        first = 0;
                    }
                }
                a = i + 1;
            }
            last = 3;
            continue;
        }
        if ((at = list_item(s, n, num, sizeof num)) != 0) {
            if (o.n)
                putc_(&o, '\n');
            if (indent >= 2)
                put(&o, "  ", 2);
            if (num[0]) {
                put(&o, num, strlen(num));
                putc_(&o, ' ');
            } else {
                put(&o, "- ", 2);
            }
            inline_md(&o, s + at, n - at);
            last = 2;
            continue;
        }
        if (last == 1 || last == 2) {
            /* The paragraph or item goes on. */
            putc_(&o, ' ');
        } else {
            if (o.n)
                putc_(&o, '\n');
            /* A paragraph that is one bold line reads as a heading. */
            if (n > 4 && !strncmp(s, "**", 2) && !strncmp(s + n - 2, "**", 2) &&
                !has_bold(s + 2, n - 4) && bold_alone(p)) {
                put(&o, "# ", 2);
                inline_md(&o, s + 2, n - 4);
                last = 3;
                continue;
            }
        }
        inline_md(&o, s, n);
        last = 1;
    }
    if (o.full) {
        /* Cut at the last whole line. */
        char *nl = strrchr(out, '\n');
        o.n = nl ? (size_t)(nl - out) : 0;
        out[o.n] = 0;
    }
    while (o.n && out[o.n - 1] == '\n')
        out[--o.n] = 0;
    return o.n;
}
