/* code\mb\uncompr.c: one-call inflate of a whole buffer. */
#include "mb/zlib.h"

int uncompress(Bytef *dest, uLongf *destLen, const Bytef *source, uLong sourceLen)
{
    z_stream stream;
    int err;

    stream.next_in = (Bytef *)source;
    stream.avail_in = (uInt)sourceLen;
    stream.next_out = dest;
    stream.avail_out = (uInt)*destLen;
    stream.zalloc = (alloc_func)0;
    stream.zfree = (free_func)0;

    err = inflateInit(&stream);
    if (err != Z_OK)
        return err;

    err = inflate(&stream, Z_FINISH);
    *destLen = stream.total_out;
    if (err != Z_STREAM_END) {
        inflateEnd(&stream);
        return err;
    }
    err = inflateEnd(&stream);
    return err;
}
