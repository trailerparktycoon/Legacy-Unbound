/* The movie decoder over FFmpeg's libavformat, libavcodec and
 * libswresample (gdl_movie.h, docs/movies.md). The file is read through a
 * custom AVIOContext over the FILE the player opened with gdl_fopen, so a
 * movie inside a disc image reads the same as one on the host. */
#include "gdl_movie.h"

#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>

#include <SDL_timer.h>
#include <stdlib.h>
#include <string.h>

#define IO_BUFFER 65536
/* Pictures decoded ahead while the sound is read (about 4 s): the game's
 * movies store some of their sound well after the pictures it goes with. */
#define MAX_QUEUED_VIDEO 128
/* A jump in the sound's times larger than this is a gap, filled with
 * silence. */
#define AUDIO_GAP_US 30000

struct GdlMovie {
    FILE *f;
    AVIOContext *io;
    AVFormatContext *fmt;
    AVCodecContext *vdec, *adec;
    int vstream, astream;
    SwrContext *swr;
    AVPacket *pkt;
    AVFrame *frame;
    int64_t start_us;   /* the file's start time, taken off every time */
    int64_t next_vpts;  /* a guess for a picture with no time */
    int64_t frame_us;   /* one picture's time at the file's rate */
    int eof;            /* the demuxer has nothing more */
    int flushed;        /* the decoders have been drained too */
    int failed;

    /* Pictures waiting, oldest first. */
    AVFrame *vq[MAX_QUEUED_VIDEO];
    int64_t vq_pts[MAX_QUEUED_VIDEO];
    int vq_n;

    /* Sound waiting: stereo S16 frames [a_read, a_len) of abuf. */
    int16_t *abuf;
    int a_read, a_len, a_cap;
    int64_t a_total; /* frames queued since the start, silence included */

    GdlMovieInfo info;
    int frames_decoded;
    int overflows;
    int64_t decode_us, convert_us;
};

static int64_t now_us(void)
{
    return (int64_t)(SDL_GetPerformanceCounter() * 1000000.0 / (double)SDL_GetPerformanceFrequency());
}

int gdl_movie_available(void)
{
    return 1;
}

static int io_read(void *opaque, uint8_t *buf, int n)
{
    GdlMovie *m = (GdlMovie *)opaque;
    size_t got = fread(buf, 1, (size_t)n, m->f);

    if (got == 0)
        return ferror(m->f) ? AVERROR(EIO) : AVERROR_EOF;
    return (int)got;
}

#if defined(_MSC_VER)
#define fseek64 _fseeki64
#define ftell64 _ftelli64
#else
#define fseek64 fseeko
#define ftell64 ftello
#endif

static int64_t io_seek(void *opaque, int64_t off, int whence)
{
    GdlMovie *m = (GdlMovie *)opaque;

    if (whence & AVSEEK_SIZE) {
        int64_t here = ftell64(m->f), size;
        if (here < 0 || fseek64(m->f, 0, SEEK_END) != 0)
            return -1;
        size = ftell64(m->f);
        fseek64(m->f, here, SEEK_SET);
        return size;
    }
    whence &= ~AVSEEK_FORCE;
    if (fseek64(m->f, off, whence) != 0)
        return -1;
    return ftell64(m->f);
}

static AVCodecContext *open_decoder(GdlMovie *m, int index)
{
    AVStream *st = m->fmt->streams[index];
    const AVCodec *c = avcodec_find_decoder(st->codecpar->codec_id);
    AVCodecContext *ctx;

    if (!c)
        return NULL;
    ctx = avcodec_alloc_context3(c);
    if (!ctx)
        return NULL;
    /* One thread: the builds have no threading (and the movies are small). */
    ctx->thread_count = 1;
    if (avcodec_parameters_to_context(ctx, st->codecpar) < 0 || avcodec_open2(ctx, c, NULL) < 0) {
        avcodec_free_context(&ctx);
        return NULL;
    }
    ctx->pkt_timebase = st->time_base;
    return ctx;
}

static int open_resampler(GdlMovie *m)
{
    AVChannelLayout stereo = AV_CHANNEL_LAYOUT_STEREO;

    if (swr_alloc_set_opts2(&m->swr, &stereo, AV_SAMPLE_FMT_S16, m->adec->sample_rate, &m->adec->ch_layout,
                            m->adec->sample_fmt, m->adec->sample_rate, 0, NULL) < 0)
        return -1;
    return swr_init(m->swr) < 0 ? -1 : 0;
}

GdlMovie *gdl_movie_open(FILE *f, const char *name)
{
    GdlMovie *m;
    uint8_t *iobuf;
    int i;

    if (!f)
        return NULL;
    av_log_set_level(AV_LOG_ERROR);
    m = (GdlMovie *)calloc(1, sizeof(*m));
    iobuf = (uint8_t *)av_malloc(IO_BUFFER);
    if (!m || !iobuf) {
        free(m);
        av_free(iobuf);
        fclose(f);
        return NULL;
    }
    m->f = f;
    m->vstream = m->astream = -1;
    m->io = avio_alloc_context(iobuf, IO_BUFFER, 0, m, io_read, NULL, io_seek);
    m->fmt = avformat_alloc_context();
    if (!m->io || !m->fmt) {
        if (!m->io)
            av_free(iobuf);
        goto fail;
    }
    m->fmt->pb = m->io;
    m->fmt->flags |= AVFMT_FLAG_CUSTOM_IO;
    if (avformat_open_input(&m->fmt, name ? name : "", NULL, NULL) < 0) {
        fprintf(stderr, "gdl: movie %s: not a movie this build reads\n", name ? name : "");
        goto fail;
    }
    if (avformat_find_stream_info(m->fmt, NULL) < 0) {
        fprintf(stderr, "gdl: movie %s: no stream info\n", name ? name : "");
        goto fail;
    }
    for (i = 0; i < (int)m->fmt->nb_streams; i++)
        m->fmt->streams[i]->discard = AVDISCARD_ALL;
    m->vstream = av_find_best_stream(m->fmt, AVMEDIA_TYPE_VIDEO, -1, -1, NULL, 0);
    m->astream = av_find_best_stream(m->fmt, AVMEDIA_TYPE_AUDIO, -1, -1, NULL, 0);
    if (m->vstream >= 0) {
        m->vdec = open_decoder(m, m->vstream);
        if (!m->vdec)
            m->vstream = -1;
    }
    if (m->astream >= 0) {
        m->adec = open_decoder(m, m->astream);
        if (!m->adec || open_resampler(m) != 0) {
            avcodec_free_context(&m->adec);
            swr_free(&m->swr);
            m->astream = -1;
        }
    }
    if (m->vstream < 0) {
        fprintf(stderr, "gdl: movie %s: no video this build decodes\n", name ? name : "");
        goto fail;
    }
    m->fmt->streams[m->vstream]->discard = AVDISCARD_DEFAULT;
    if (m->astream >= 0)
        m->fmt->streams[m->astream]->discard = AVDISCARD_DEFAULT;
    m->pkt = av_packet_alloc();
    m->frame = av_frame_alloc();
    if (!m->pkt || !m->frame)
        goto fail;

    m->info.width = m->vdec->width;
    m->info.height = m->vdec->height;
    {
        AVRational r = m->fmt->streams[m->vstream]->avg_frame_rate;
        if (r.num <= 0 || r.den <= 0)
            r = m->fmt->streams[m->vstream]->r_frame_rate;
        m->info.fps = r.num > 0 && r.den > 0 ? av_q2d(r) : 0.0;
    }
    m->frame_us = m->info.fps > 0.0 ? (int64_t)(1000000.0 / m->info.fps + 0.5) : 33333;
    m->info.sample_rate = m->adec ? m->adec->sample_rate : 0;
    m->info.duration_us = m->fmt->duration != AV_NOPTS_VALUE && m->fmt->duration > 0 ? m->fmt->duration : 0;
    m->start_us = m->fmt->start_time != AV_NOPTS_VALUE ? m->fmt->start_time : 0;
    return m;

fail:
    gdl_movie_close(m);
    return NULL;
}

void gdl_movie_close(GdlMovie *m)
{
    int i;

    if (!m)
        return;
    for (i = 0; i < m->vq_n; i++)
        av_frame_free(&m->vq[i]);
    av_frame_free(&m->frame);
    av_packet_free(&m->pkt);
    swr_free(&m->swr);
    avcodec_free_context(&m->vdec);
    avcodec_free_context(&m->adec);
    if (m->fmt)
        avformat_close_input(&m->fmt);
    if (m->io) {
        av_freep(&m->io->buffer);
        avio_context_free(&m->io);
    }
    if (m->f)
        fclose(m->f);
    free(m->abuf);
    free(m);
}

void gdl_movie_info(const GdlMovie *m, GdlMovieInfo *info)
{
    if (m)
        *info = m->info;
    else
        memset(info, 0, sizeof(*info));
}

static int64_t frame_time(GdlMovie *m, const AVFrame *fr, int stream)
{
    int64_t ts = fr->best_effort_timestamp;

    if (ts == AV_NOPTS_VALUE)
        return AV_NOPTS_VALUE;
    return av_rescale_q(ts, m->fmt->streams[stream]->time_base, AV_TIME_BASE_Q) - m->start_us;
}

static void queue_video(GdlMovie *m)
{
    int64_t t = frame_time(m, m->frame, m->vstream);

    if (t == AV_NOPTS_VALUE)
        t = m->next_vpts;
    m->next_vpts = t + m->frame_us;
    m->frames_decoded++;
    if (m->vq_n == MAX_QUEUED_VIDEO) {
        /* Far behind: the oldest picture is never shown. */
        if (m->overflows++ == 0)
            fprintf(stderr, "gdl: movie: more than %d pictures waiting; dropping the oldest (pts %lld, now %lld)\n",
                    MAX_QUEUED_VIDEO, (long long)m->vq_pts[0], (long long)t);
        av_frame_free(&m->vq[0]);
        memmove(m->vq, m->vq + 1, sizeof(m->vq[0]) * (MAX_QUEUED_VIDEO - 1));
        memmove(m->vq_pts, m->vq_pts + 1, sizeof(m->vq_pts[0]) * (MAX_QUEUED_VIDEO - 1));
        m->vq_n--;
    }
    m->vq[m->vq_n] = av_frame_alloc();
    if (!m->vq[m->vq_n])
        return;
    av_frame_move_ref(m->vq[m->vq_n], m->frame);
    m->vq_pts[m->vq_n] = t;
    m->vq_n++;
}

static int grow_audio(GdlMovie *m, int extra)
{
    if (m->a_read > 0 && m->a_read == m->a_len)
        m->a_read = m->a_len = 0;
    if (m->a_len + extra <= m->a_cap)
        return 0;
    if (m->a_read > 0) {
        memmove(m->abuf, m->abuf + 2 * m->a_read, sizeof(int16_t) * 2 * (size_t)(m->a_len - m->a_read));
        m->a_len -= m->a_read;
        m->a_read = 0;
    }
    if (m->a_len + extra > m->a_cap) {
        int cap = (m->a_len + extra) * 2;
        int16_t *nb = (int16_t *)realloc(m->abuf, sizeof(int16_t) * 2 * (size_t)cap);
        if (!nb)
            return -1;
        m->abuf = nb;
        m->a_cap = cap;
    }
    return 0;
}

static void queue_audio(GdlMovie *m)
{
    int out = swr_get_out_samples(m->swr, m->frame->nb_samples), got;
    int64_t t = frame_time(m, m->frame, m->astream);
    uint8_t *dst;

    /* The sound is one stream from the movie's start, so a gap in it (the
     * game's movies have stretches with no audio packets) becomes silence
     * of the same length, and the sound after it stays in step with the
     * pictures. */
    if (t != AV_NOPTS_VALUE && m->info.sample_rate > 0) {
        int64_t expect = m->a_total * 1000000 / m->info.sample_rate;
        if (t - expect > AUDIO_GAP_US && t - expect < 10000000) {
            int gap = (int)((t - expect) * m->info.sample_rate / 1000000);
            if (grow_audio(m, gap) == 0) {
                memset(m->abuf + 2 * m->a_len, 0, sizeof(int16_t) * 2 * (size_t)gap);
                m->a_len += gap;
                m->a_total += gap;
            }
        }
    }
    if (out <= 0 || grow_audio(m, out) != 0)
        return;
    dst = (uint8_t *)(m->abuf + 2 * m->a_len);
    got = swr_convert(m->swr, &dst, out, (const uint8_t **)m->frame->extended_data, m->frame->nb_samples);
    if (got > 0) {
        m->a_len += got;
        m->a_total += got;
    }
}

/* Every frame the decoder has ready, into the queues. */
static void drain(GdlMovie *m, AVCodecContext *dec, int video)
{
    int64_t t0 = now_us();

    while (avcodec_receive_frame(dec, m->frame) == 0) {
        if (video)
            queue_video(m);
        else
            queue_audio(m);
        av_frame_unref(m->frame);
    }
    m->decode_us += now_us() - t0;
}

static int send(GdlMovie *m, AVCodecContext *dec, const AVPacket *pkt, int video)
{
    int64_t t0 = now_us();
    int r = avcodec_send_packet(dec, pkt);

    m->decode_us += now_us() - t0;
    if (r == AVERROR(EAGAIN)) {
        drain(m, dec, video);
        t0 = now_us();
        r = avcodec_send_packet(dec, pkt);
        m->decode_us += now_us() - t0;
    }
    drain(m, dec, video);
    return r;
}

int gdl_movie_fill(GdlMovie *m, int audio_frames, int video_frames)
{
    if (!m || m->failed)
        return -1;
    while (!m->flushed && ((m->adec && gdl_movie_audio_waiting(m) < audio_frames) || m->vq_n < video_frames)) {
        int r;

        if (m->eof) {
            send(m, m->vdec, NULL, 1);
            if (m->adec) {
                send(m, m->adec, NULL, 0);
                /* What the resampler still holds. */
                if (grow_audio(m, 4096) == 0) {
                    uint8_t *dst = (uint8_t *)(m->abuf + 2 * m->a_len);
                    int got = swr_convert(m->swr, &dst, 4096, NULL, 0);
                    if (got > 0) {
                        m->a_len += got;
                        m->a_total += got;
                    }
                }
            }
            m->flushed = 1;
            break;
        }
        r = av_read_frame(m->fmt, m->pkt);
        if (r < 0) {
            if (r != AVERROR_EOF)
                fprintf(stderr, "gdl: movie: read error %d; ending it there\n", r);
            m->eof = 1;
            continue;
        }
        if (m->pkt->stream_index == m->vstream)
            send(m, m->vdec, m->pkt, 1);
        else if (m->pkt->stream_index == m->astream)
            send(m, m->adec, m->pkt, 0);
        av_packet_unref(m->pkt);
    }
    return m->flushed && m->vq_n == 0 && gdl_movie_audio_waiting(m) == 0 ? -1 : 0;
}

int gdl_movie_peek_video(const GdlMovie *m, int i, int64_t *pts_us)
{
    if (!m || i < 0 || i >= m->vq_n)
        return 0;
    if (pts_us)
        *pts_us = m->vq_pts[i];
    return 1;
}

int gdl_movie_take_video(GdlMovie *m, uint32_t *texels, int pitch)
{
    AVFrame *fr;
    int r = 0;

    if (!m || m->vq_n == 0)
        return -1;
    fr = m->vq[0];
    if (texels) {
        if (fr->format == AV_PIX_FMT_YUV420P || fr->format == AV_PIX_FMT_YUVJ420P) {
            int64_t t0 = now_us();
            int w = fr->width < m->info.width ? fr->width : m->info.width;
            int h = fr->height < m->info.height ? fr->height : m->info.height;
            gdl_movie_yuv420_to_argb(fr->data[0], fr->linesize[0], fr->data[1], fr->linesize[1], fr->data[2],
                                     fr->linesize[2], w, h, texels, pitch);
            m->convert_us += now_us() - t0;
        } else {
            r = -1; /* no swscale in this build: WMV1 is always 4:2:0 */
        }
    }
    av_frame_free(&m->vq[0]);
    memmove(m->vq, m->vq + 1, sizeof(m->vq[0]) * (size_t)(m->vq_n - 1));
    memmove(m->vq_pts, m->vq_pts + 1, sizeof(m->vq_pts[0]) * (size_t)(m->vq_n - 1));
    m->vq_n--;
    return r;
}

int gdl_movie_audio_waiting(const GdlMovie *m)
{
    return m ? m->a_len - m->a_read : 0;
}

int gdl_movie_take_audio(GdlMovie *m, int16_t *out, int frames)
{
    int n = gdl_movie_audio_waiting(m);

    if (n > frames)
        n = frames;
    if (n <= 0)
        return 0;
    memcpy(out, m->abuf + 2 * m->a_read, sizeof(int16_t) * 2 * (size_t)n);
    m->a_read += n;
    return n;
}

int gdl_movie_done(const GdlMovie *m)
{
    return !m || (m->flushed && m->vq_n == 0 && gdl_movie_audio_waiting(m) == 0);
}

void gdl_movie_stats(const GdlMovie *m, int *video_frames, int64_t *decode_us, int64_t *convert_us)
{
    if (video_frames)
        *video_frames = m ? m->frames_decoded : 0;
    if (decode_us)
        *decode_us = m ? m->decode_us : 0;
    if (convert_us)
        *convert_us = m ? m->convert_us : 0;
}
