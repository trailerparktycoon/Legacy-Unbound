package org.legacyunbound.game;

import java.io.IOException;
import java.io.InputStream;
import java.math.BigInteger;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.util.Arrays;
import java.util.Locale;

/**
 * Whether picked files are the game's, before they replace ones that work
 * (DiscActivity): default.xbe has the US Xbox release's SHA-1, which is what
 * the game itself goes by when it starts (datafill.c, gdl_game_data_ok; the
 * same hash, from build.gradle). In an image it is found as xiso.c does.
 *
 * Nothing of Android's in here, so a computer's Java can run it too
 * (tools/scripts/test_android_disc.py).
 */
final class DiscCheck {
    static final String XBE = "default.xbe";
    static final String NOT_XBOX = "it isn't an Xbox disc image";
    static final String NOT_GAME = "it isn't the US Xbox release of Gauntlet Dark Legacy, or it was changed";

    /* Where XDVDFS starts in each kind of image (xiso.c's partition_bases). */
    private static final long[] BASES = {0L, 0x18300000L, 0x0FD90000L, 0x02080000L};
    private static final byte[] MAGIC = "MICROSOFT*XBOX*MEDIA".getBytes(StandardCharsets.US_ASCII);
    private static final int SECTOR = 2048;
    /* A folder's entries point at each other in 16 bits, 4 bytes a step:
     * nothing past this is ever reached. */
    private static final int MAX_DIR = 1 << 19;

    /** A disc image, read at any place. */
    interface Image {
        /** Up to n bytes from pos into buf at off; how many, 0 or less at
         * the end. */
        int read(byte[] buf, int off, int n, long pos) throws IOException;
    }

    private DiscCheck() {
    }

    /** Whether img is an Xbox disc image of any game. */
    static boolean isXbox(Image img) throws IOException {
        return volume(img, new byte[SECTOR]) >= 0;
    }

    /** Why img isn't the game's disc, or null when it is. */
    static String image(Image img, String sha1) throws IOException {
        byte[] vd = new byte[SECTOR];
        long base = volume(img, vd);
        if (base < 0)
            return NOT_XBOX;
        byte[] dir = new byte[(int) Math.min(u32(vd, 24), MAX_DIR)];
        if (!full(img, dir, base + u32(vd, 20) * SECTOR))
            return NOT_GAME;
        int e = find(dir, XBE);
        if (e < 0 || (dir[e + 12] & 0x10) != 0) // a folder
            return NOT_GAME;
        MessageDigest md = digest();
        byte[] buf = new byte[1 << 16];
        long pos = base + u32(dir, e + 4) * SECTOR, left = u32(dir, e + 8);
        int n;
        while (left > 0 && (n = img.read(buf, 0, (int) Math.min(buf.length, left), pos)) > 0) {
            md.update(buf, 0, n);
            pos += n;
            left -= n;
        }
        return left == 0 && matches(md, sha1) ? null : NOT_GAME;
    }

    /** Whether in, a default.xbe, is the game's. */
    static boolean xbe(InputStream in, String sha1) throws IOException {
        MessageDigest md = digest();
        byte[] buf = new byte[1 << 16];
        int n;
        while ((n = in.read(buf)) > 0)
            md.update(buf, 0, n);
        return matches(md, sha1);
    }

    /* The volume descriptor into vd; where its partition starts, or -1. */
    private static long volume(Image img, byte[] vd) throws IOException {
        for (long base : BASES)
            if (full(img, vd, base + 32L * SECTOR) && magic(vd, 0) && magic(vd, 0x7EC))
                return base;
        return -1;
    }

    private static boolean magic(byte[] b, int at) {
        return Arrays.equals(Arrays.copyOfRange(b, at, at + MAGIC.length), MAGIC);
    }

    private static boolean full(Image img, byte[] buf, long pos) throws IOException {
        int got = 0, n;
        while (got < buf.length && (n = img.read(buf, got, buf.length - got, pos + got)) > 0)
            got += n;
        return got == buf.length;
    }

    /* Where name's entry is in a folder's table, or -1: the whole tree is
     * walked, in case the image sorted its names some other way. */
    private static int find(byte[] dir, String name) {
        int limit = dir.length / 4 + 1, top = 0;
        int[] stack = new int[limit + 2];
        stack[top++] = 0;
        for (int steps = 0; top > 0 && steps < limit; steps++) {
            int off = stack[--top];
            if (off + 14 > dir.length || (u16(dir, off) == 0xFFFF && u16(dir, off + 2) == 0xFFFF))
                continue;
            int len = dir[off + 13] & 0xFF, left = u16(dir, off), right = u16(dir, off + 2);
            if (off + 14 + len > dir.length)
                continue;
            if (name.equalsIgnoreCase(new String(dir, off + 14, len, StandardCharsets.ISO_8859_1)))
                return off;
            if (right != 0 && top < limit)
                stack[top++] = right * 4;
            if (left != 0 && top < limit)
                stack[top++] = left * 4;
        }
        return -1;
    }

    private static int u16(byte[] b, int at) {
        return (b[at] & 0xFF) | (b[at + 1] & 0xFF) << 8;
    }

    private static long u32(byte[] b, int at) {
        return u16(b, at) | (long) u16(b, at + 2) << 16;
    }

    private static MessageDigest digest() throws IOException {
        try {
            return MessageDigest.getInstance("SHA-1");
        } catch (NoSuchAlgorithmException e) {
            throw new IOException(e);
        }
    }

    /* A build without the hash takes any, as the game then does. */
    private static boolean matches(MessageDigest md, String sha1) {
        return sha1.isEmpty() || String.format(Locale.US, "%040x", new BigInteger(1, md.digest())).equals(sha1);
    }
}
