/* A stand-in for realesrgan-ncnn-vulkan, for test_texpack_build.c: it makes
 * each PNG of a folder four times as big by repeating its pixels, so a
 * pack's textures can be told apart, and needs no graphics card.
 *
 *     realesrgan-ncnn-vulkan -i <folder> -o <folder> -n <model> -s 4 -f png [-j a:b:c]
 *
 * The model's name says what to do instead:
 *     inverts         the colours come out inverted: which model drew it
 *     pbrify-span-4x  the same (the one the launcher carries)
 *     fails           ends with code 3, as without a Vulkan graphics card
 *     needs-default   fails when told how many threads to use (-j), as a
 *                     card short of memory does
 *     draws-nothing   ends well with no image written
 *     loses-alpha     writes the colours but not the alphas
 * An alpha's image is a-*.png in a build and one of a folder called a in a
 * review, and is never inverted. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <dirent.h>
#endif

#define STBI_ONLY_PNG
#define STB_IMAGE_IMPLEMENTATION
#include "../third_party/stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../../../launcher/third_party/stb_image_write.h"

static const char *in_dir, *out_dir, *model;

static int upscale(const char *name)
{
    char path[2048];
    size_t len = strlen(name), dir = strlen(in_dir);
    int w, h, n, x, y, ok, alpha = !strncmp(name, "a-", 2) || (dir > 2 && !strcmp(in_dir + dir - 2, "/a"));
    unsigned char *px, *up;

    if (len < 4 || strcmp(name + len - 4, ".png") || (alpha && !strcmp(model, "loses-alpha")))
        return 0;
    snprintf(path, sizeof path, "%s/%s", in_dir, name);
    px = stbi_load(path, &w, &h, &n, 3);
    if (!px || !(up = (unsigned char *)malloc((size_t)w * h * 16 * 3)))
        return 5;
    for (y = 0; y < h * 4; y++)
        for (x = 0; x < w * 4; x++)
            memcpy(up + ((size_t)y * w * 4 + x) * 3, px + ((size_t)(y / 4) * w + x / 4) * 3, 3);
    if ((!strcmp(model, "inverts") || !strcmp(model, "pbrify-span-4x")) && !alpha)
        for (len = 0; len < (size_t)w * h * 16 * 3; len++)
            up[len] = (unsigned char)(255 - up[len]);
    snprintf(path, sizeof path, "%s/%s", out_dir, name);
    ok = stbi_write_png(path, w * 4, h * 4, 3, up, w * 4 * 3);
    free(up);
    stbi_image_free(px);
    return ok ? 0 : 6;
}

int main(int argc, char **argv)
{
    int i, r = 0, threads = 0;

    for (i = 1; i + 1 < argc; i += 2) {
        if (!strcmp(argv[i], "-i"))
            in_dir = argv[i + 1];
        else if (!strcmp(argv[i], "-o"))
            out_dir = argv[i + 1];
        else if (!strcmp(argv[i], "-n"))
            model = argv[i + 1];
        else if (!strcmp(argv[i], "-j"))
            threads = 1;
    }
    if (!in_dir || !out_dir || !model)
        return 2;
    printf("model %s%s\n", model, threads ? ", told its threads" : "");
    if (!strcmp(model, "fails") || (threads && !strcmp(model, "needs-default")))
        return 3;
    if (!strcmp(model, "draws-nothing"))
        return 0;
    stbi_write_png_compression_level = 1;
    stbi_write_force_png_filter = 0;
#ifdef _WIN32
    {
        char pattern[2048];
        WIN32_FIND_DATAA fd;
        HANDLE h;
        snprintf(pattern, sizeof pattern, "%s\\*.png", in_dir);
        h = FindFirstFileA(pattern, &fd);
        if (h == INVALID_HANDLE_VALUE)
            return 4;
        do
            r = upscale(fd.cFileName);
        while (!r && FindNextFileA(h, &fd));
        FindClose(h);
    }
#else
    {
        DIR *d = opendir(in_dir);
        struct dirent *e;
        if (!d)
            return 4;
        while (!r && (e = readdir(d)) != NULL)
            r = upscale(e->d_name);
        closedir(d);
    }
#endif
    return r;
}
