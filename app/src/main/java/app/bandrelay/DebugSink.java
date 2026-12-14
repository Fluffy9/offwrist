package app.bandrelay;

import java.io.IOException;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.LinkedBlockingQueue;
import java.util.concurrent.TimeUnit;
import java.util.regex.Pattern;

/**
 * Optional debug log shipping to a server you run, over HTTPS. Off unless
 * enabled in the Data tab. Only app events and crash traces are sent: no
 * readings, no health history. Requests carry a bearer token you choose.
 * The channel is separate from the gateway relay, which stays LAN-only.
 */
final class DebugSink {
    private DebugSink() {}

    private static final Pattern HOST = Pattern.compile("^[A-Za-z0-9]([A-Za-z0-9.-]*[A-Za-z0-9])?(:[0-9]{1,5})?$");
    private static final LinkedBlockingQueue<String> queue = new LinkedBlockingQueue<String>(300);
    /** When true, raw band packets and readings are included. This is health data. */
    static volatile boolean raw;
    private static volatile String url;
    private static volatile String token = "";
    private static Thread worker;

    /** @param host e.g. "health.example.com"; null or empty switches off. Returns an error text or null. */
    static synchronized String configure(String host, String tok) {
        if (host == null || host.isEmpty()) {
            url = null;
            queue.clear();
            return null;
        }
        String bad = check(host, tok);
        if (bad != null) return bad;
        url = "https://" + host + "/log";
        token = tok;
        if (worker == null || !worker.isAlive()) {
            worker = new Thread(new Runnable() {
                @Override public void run() {
                    loop();
                }
            }, "debug-sink");
            worker.setDaemon(true);
            worker.start();
        }
        return null;
    }

    /** @return an error text for an unusable server host or token, else null. */
    static String check(String host, String tok) {
        if (host == null || !HOST.matcher(host).matches()) return "Enter just the host name, like health.example.com";
        if (tok == null || tok.length() < 8) return "Use a token of at least 8 characters";
        return null;
    }

    static boolean enabled() {
        return url != null;
    }

    static void send(String line) {
        if (url == null) return;
        if (!queue.offer(line)) {
            queue.poll(); // drop the oldest
            queue.offer(line);
        }
    }

    /** Posts text now; call off the main thread. Used for crash reports. */
    static void sendBlocking(String text) {
        post("[crash-report]\n" + text);
    }

    private static void loop() {
        while (true) {
            String first;
            try {
                first = queue.take();
            } catch (InterruptedException e) {
                return;
            }
            List<String> batch = new ArrayList<String>();
            batch.add(first);
            try {
                String more;
                while (batch.size() < 40 && (more = queue.poll(1500, TimeUnit.MILLISECONDS)) != null) {
                    batch.add(more);
                }
            } catch (InterruptedException e) {
                return;
            }
            StringBuilder sb = new StringBuilder();
            for (String s : batch) sb.append(s).append('\n');
            post(sb.toString()); // on failure the batch is dropped, not retried forever
        }
    }

    private static void post(String body) {
        String u = url;
        if (u == null) return;
        HttpURLConnection c = null;
        try {
            c = (HttpURLConnection) new URL(u).openConnection();
            c.setConnectTimeout(3000);
            c.setReadTimeout(3000);
            c.setRequestMethod("POST");
            c.setDoOutput(true);
            c.setRequestProperty("Authorization", "Bearer " + token);
            c.setRequestProperty("Content-Type", "text/plain; charset=utf-8");
            byte[] b = body.getBytes(StandardCharsets.UTF_8);
            c.setFixedLengthStreamingMode(b.length);
            OutputStream o = c.getOutputStream();
            o.write(b);
            o.close();
            c.getResponseCode();
        } catch (IOException ignored) {
        } finally {
            if (c != null) c.disconnect();
        }
    }
}
