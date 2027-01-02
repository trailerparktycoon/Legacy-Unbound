package org.legacyunbound.game;

import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;

/**
 * HTTP for the game's C (src/update/update_http.c, over JNI): problem
 * reports, sync codes and anything else that calls gdl_http_get or
 * gdl_http_post. The NDK has no HTTP client, so one request here is one
 * hop there: redirects aren't followed (the C follows a get's itself), and
 * the C reads the body in pieces so its progress and cancel work.
 *
 * Called from the game's threads, never the UI thread.
 */
final class NativeHttp {
    /** The answer's status, its Location, its Content-Length (-1 when it
     * didn't say), the one header asked for ("" when absent), and why the
     * request failed ("" when it didn't). */
    int status;
    String location = "", header = "", error = "";
    long length = -1;

    private HttpURLConnection c;
    private InputStream in;

    private NativeHttp() {
    }

    /** headers: "Name: value\r\n" lines. body: null for none. */
    static NativeHttp open(String method, String url, String headers, byte[] body, String agent,
                           String wantHeader) {
        NativeHttp h = new NativeHttp();
        try {
            h.c = (HttpURLConnection) new URL(url).openConnection();
            h.c.setInstanceFollowRedirects(false);
            h.c.setConnectTimeout(15000);
            h.c.setReadTimeout(60000);
            h.c.setUseCaches(false);
            h.c.setRequestMethod(method);
            h.c.setRequestProperty("User-Agent", agent);
            if (headers != null) {
                for (String line : headers.split("\r?\n")) {
                    int colon = line.indexOf(':');
                    if (colon > 0)
                        h.c.setRequestProperty(line.substring(0, colon).trim(), line.substring(colon + 1).trim());
                }
            }
            if (body != null) {
                h.c.setDoOutput(true);
                h.c.setFixedLengthStreamingMode(body.length);
                try (OutputStream out = h.c.getOutputStream()) {
                    out.write(body);
                }
            }
            h.status = h.c.getResponseCode();
            String loc = h.c.getHeaderField("Location");
            h.location = loc != null ? loc : "";
            if (wantHeader != null) {
                String v = h.c.getHeaderField(wantHeader);
                h.header = v != null ? v : "";
            }
            h.length = h.c.getContentLengthLong();
            h.in = h.status >= 400 ? h.c.getErrorStream() : h.c.getInputStream();
        } catch (Exception e) {
            h.error = e.toString();
            h.close();
        }
        return h;
    }

    /** Bytes read into buf; -1 at the end, -2 on an error (in error). */
    int read(byte[] buf) {
        if (in == null)
            return -1;
        try {
            return in.read(buf);
        } catch (Exception e) {
            error = e.toString();
            return -2;
        }
    }

    void close() {
        try {
            if (in != null)
                in.close();
        } catch (Exception ignored) {
        }
        in = null;
        if (c != null)
            c.disconnect();
        c = null;
    }
}
