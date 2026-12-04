/* GDL_CAPTURE: record a run as video and sound, headless, at a steady
 * rate however fast the PC draws it (docs/capture.md).
 *
 * Under the fixed clock every frame lasts the same game time whatever its
 * wall time, so each picture shown can be read back and piped to ffmpeg
 * without the reading or the encoding changing the run. Each game frame
 * gives exactly two pictures: with GDL_INTERPOLATE the one in between and
 * the game's own (held, then shown mid-frame); without it, or on a frame
 * with no picture in between, the game's own twice. So the video always
 * has two pictures a game frame, and GDL_CAPTURE_FPS (60) gives its rate.
 *
 * GDL_CAPTURE_WAV writes the same frames' mix, as made, so the sound lines
 * up with the pictures: GDL_FRAME_US=34000 makes it the game's own 34 ms
 * a frame (1,632 samples). At 60 pictures a second the video runs 2% fast
 * against it (33.3 ms a frame); the edit retimes one or the other. */
#include "gdl_platform.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __SWITCH__
/* No processes to pipe to on the console. */
void gdl_capture_picture(int width, int height, int mid)
{
    (void)width;
    (void)height;
    (void)mid;
}

void gdl_capture_audio(const int16_t *frames, unsigned count)
{
    (void)frames;
    (void)count;
}
#else

#ifdef _WIN32
#define popen _popen
#define pclose _pclose
#endif

static int checked, on, wav_on;
static uint64_t from, to = (uint64_t)-1;
static FILE *pipe_out, *wav;

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <windows.h>
/* _popen goes through cmd.exe, and from gdl.exe (a windowed program, with no
 * console) every capture then opened a console window. Start ffmpeg
 * directly, with no window, its stdin a pipe we write. */
static HANDLE ffmpeg_process;

static FILE *start_ffmpeg(char *cmdline)
{
    SECURITY_ATTRIBUTES sa = {sizeof(sa), NULL, TRUE};
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    HANDLE rd, wr, nul;
    int fd;

    if (!CreatePipe(&rd, &wr, &sa, 1 << 20))
        return NULL;
    SetHandleInformation(wr, HANDLE_FLAG_INHERIT, 0);
    nul = CreateFileA("NUL", GENERIC_WRITE, FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, NULL);
    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = rd;
    si.hStdOutput = nul;
    si.hStdError = GetStdHandle(STD_ERROR_HANDLE) ? GetStdHandle(STD_ERROR_HANDLE) : nul;
    if (!CreateProcessA(NULL, cmdline, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
        CloseHandle(rd);
        CloseHandle(wr);
        CloseHandle(nul);
        return NULL;
    }
    CloseHandle(pi.hThread);
    CloseHandle(rd);
    CloseHandle(nul);
    ffmpeg_process = pi.hProcess;
    fd = _open_osfhandle((intptr_t)wr, _O_WRONLY | _O_BINARY);
    return fd < 0 ? NULL : _fdopen(fd, "wb");
}

static void stop_ffmpeg(FILE *f)
{
    fclose(f);
    if (ffmpeg_process) {
        WaitForSingleObject(ffmpeg_process, INFINITE);
        CloseHandle(ffmpeg_process);
        ffmpeg_process = NULL;
    }
}
#else
#define start_ffmpeg(cmdline) popen(cmdline, "w")
#define stop_ffmpeg(f) pclose(f)
#endif
static uint32_t wav_bytes;
static unsigned char *last, *cur;
static int cw, ch;
static int shown_this_frame; /* pictures written for the latest game frame */
static uint64_t pictures, mismatched;

static void wav_header(void)
{
    uint32_t h[11] = {0x46464952, 36 + wav_bytes, 0x45564157, 0x20746D66, 16, 0x00020001, 48000,
                      48000 * 4, 0x00100004, 0x61746164, wav_bytes};
    fseek(wav, 0, SEEK_SET);
    fwrite(h, 4, 11, wav);
    fseek(wav, 0, SEEK_END);
}

static void finish(void)
{
    if (pipe_out) {
        /* The last frame's second picture, if it had none. */
        if (shown_this_frame == 1 && last)
            fwrite(last, 1, (size_t)cw * ch * 3, pipe_out);
        stop_ffmpeg(pipe_out);
        pipe_out = NULL;
        printf("gdl: capture: %llu pictures (%dx%d)%s\n", (unsigned long long)pictures, cw, ch,
               mismatched ? ", some of another size replaced by the last" : "");
    }
    if (wav) {
        wav_header();
        fclose(wav);
        wav = NULL;
        printf("gdl: capture: %u bytes of sound\n", (unsigned)wav_bytes);
    }
    fflush(stdout);
}

static void check(void)
{
    const char *v, *a;

    if (checked)
        return;
    checked = 1;
    v = getenv("GDL_CAPTURE");
    a = getenv("GDL_CAPTURE_WAV");
    on = v && *v;
    wav_on = a && *a;
    if (!on && !wav_on)
        return;
    if (!gdl_config.fixed_clock) {
        fprintf(stderr, "gdl: capture needs the fixed clock (GDL_FIXED_CLOCK=1); not capturing\n");
        on = wav_on = 0;
        return;
    }
    if (getenv("GDL_CAPTURE_FROM"))
        from = strtoull(getenv("GDL_CAPTURE_FROM"), NULL, 10);
    if (getenv("GDL_CAPTURE_TO"))
        to = strtoull(getenv("GDL_CAPTURE_TO"), NULL, 10);
    if (wav_on) {
        wav = fopen(a, "wb");
        if (wav)
            wav_header();
        else
            fprintf(stderr, "gdl: capture: can't write %s\n", a);
    }
    atexit(finish);
}

static int in_range(void)
{
    uint64_t f = gdl_clock_frame();
    return f >= from && f < to;
}

static int open_pipe(int w, int h)
{
    const char *exe = getenv("GDL_CAPTURE_FFMPEG"), *args = getenv("GDL_CAPTURE_ARGS");
    const char *fps = getenv("GDL_CAPTURE_FPS");
    char cmd[2048];

    if (!exe || !*exe)
        exe = "ffmpeg";
    if (!args || !*args)
        args = "-c:v libx264 -preset veryfast -crf 12 -pix_fmt yuv420p";
    if (!fps || !*fps)
        fps = "60";
    snprintf(cmd, sizeof cmd,
             "\"%s\" -y -hide_banner -loglevel error -f rawvideo -pix_fmt rgb24 -s %dx%d -r %s -i - -vf vflip "
             "%s -an \"%s\"",
             exe, w, h, fps, args, getenv("GDL_CAPTURE"));
    pipe_out = start_ffmpeg(cmd);
    if (!pipe_out) {
        fprintf(stderr, "gdl: capture: can't start %s\n", exe);
        on = 0;
        return 0;
    }
    cw = w;
    ch = h;
    last = malloc((size_t)w * h * 3);
    cur = malloc((size_t)w * h * 3);
    if (!last || !cur) {
        on = 0;
        return 0;
    }
    printf("gdl: capture: %dx%d at %s pictures a second to %s\n", w, h, fps, getenv("GDL_CAPTURE"));
    return 1;
}

void gdl_capture_picture(int width, int height, int mid)
{
    unsigned char *t;

    check();
    if (!on || !in_range())
        return;
    if (!pipe_out && (mid || !open_pipe(width, height)))
        return;
    if (!mid && shown_this_frame == 1) {
        fwrite(last, 1, (size_t)cw * ch * 3, pipe_out); /* no picture in between: the game's twice */
        pictures++;
    }
    if (mid && shown_this_frame != 1)
        return; /* never three in a frame */
    if (width != cw || height != ch || gdl_gl_read_window(cur, width, height) != 0) {
        mismatched++;
        memcpy(cur, last, (size_t)cw * ch * 3);
    }
    fwrite(cur, 1, (size_t)cw * ch * 3, pipe_out);
    pictures++;
    t = last;
    last = cur;
    cur = t;
    shown_this_frame = mid ? 2 : 1;
}

void gdl_capture_audio(const int16_t *frames, unsigned count)
{
    check();
    if (!wav || !in_range())
        return;
    fwrite(frames, 4, count, wav);
    wav_bytes += count * 4u;
}
#endif
