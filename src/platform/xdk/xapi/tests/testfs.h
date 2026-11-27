/* Temp folders and environment for the file and save tests. Everything a
 * test makes lives under one fresh folder that it removes at the end. */
#ifndef GDL_XAPI_TESTFS_H
#define GDL_XAPI_TESTFS_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../xapi_internal.h"

#ifdef _WIN32
#include <process.h>
#define test_getpid _getpid
#else
#include <unistd.h>
#define test_getpid getpid
#endif

static char test_root[GDL_PATH_MAX];

static void test_setenv(const char *name, const char *value)
{
#ifdef _WIN32
    char buf[GDL_PATH_MAX + 64];
    snprintf(buf, sizeof(buf), "%s=%s", name, value);
    _putenv(buf);
#else
    setenv(name, value, 1);
#endif
}

/* A fresh folder in the system temp folder. */
static const char *test_make_root(const char *name)
{
    const char *tmp = getenv("TMPDIR");

    if (!tmp || !*tmp)
        tmp = getenv("TEMP");
    if (!tmp || !*tmp)
        tmp = "/tmp";
    snprintf(test_root, sizeof(test_root), "%s/gdl-%s-%d-%ld", tmp, name, (int)test_getpid(),
             (long)time(NULL));
    for (char *p = test_root; *p; p++)
        if (*p == '\\')
            *p = '/';
    gdl_host_remove_tree(test_root);
    if (gdl_host_mkdirs(test_root) != 0) {
        fprintf(stderr, "can't make %s\n", test_root);
        exit(1);
    }
    return test_root;
}

static void test_write(const char *path, const void *data, size_t n)
{
    FILE *f = fopen(path, "wb");
    if (!f || fwrite(data, 1, n, f) != n) {
        fprintf(stderr, "can't write %s\n", path);
        exit(1);
    }
    fclose(f);
}

#endif
