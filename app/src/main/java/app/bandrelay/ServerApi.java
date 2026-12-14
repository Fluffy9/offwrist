package app.bandrelay;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;

/** Minimal HTTPS client for your own server (backup and restore). Bearer-token authenticated. */
final class ServerApi {
    private ServerApi() {}

    static final class Response {
        int code;
        byte[] body = new byte[0];
    }

    private static final long MAX_BODY = 200L * 1024 * 1024;

    static Response request(String host, String token, String method, String path, byte[] body) throws IOException {
        HttpURLConnection c = (HttpURLConnection) new URL("https://" + host + path).openConnection();
        try {
            c.setConnectTimeout(8000);
            c.setReadTimeout(60000);
            c.setRequestMethod(method);
            c.setRequestProperty("Authorization", "Bearer " + token);
            if (body != null) {
                c.setDoOutput(true);
                c.setRequestProperty("Content-Type", "application/octet-stream");
                c.setFixedLengthStreamingMode(body.length);
                OutputStream o = c.getOutputStream();
                o.write(body);
                o.close();
            }
            Response r = new Response();
            r.code = c.getResponseCode();
            InputStream in = r.code >= 400 ? c.getErrorStream() : c.getInputStream();
            if (in != null) {
                ByteArrayOutputStream out = new ByteArrayOutputStream();
                byte[] buf = new byte[65536];
                long total = 0;
                int n;
                while ((n = in.read(buf)) > 0) {
                    total += n;
                    if (total > MAX_BODY) throw new IOException("response too large");
                    out.write(buf, 0, n);
                }
                in.close();
                r.body = out.toByteArray();
            }
            return r;
        } finally {
            c.disconnect();
        }
    }
}
