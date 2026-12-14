package app.bandrelay;

import java.io.IOException;
import java.io.OutputStream;
import java.net.InetSocketAddress;
import java.net.Socket;
import java.nio.charset.StandardCharsets;
import java.util.concurrent.LinkedBlockingQueue;
import java.util.concurrent.TimeUnit;

/**
 * Sends frames to the gateway over a plain TCP connection on the local network.
 *
 * The address must already have passed {@link LanGuard}. This is a live stream:
 * if the connection drops, the backlog is discarded on reconnect so the
 * gateway never receives stale readings.
 */
final class GatewayLink {
    interface Listener {
        void onGatewayState(String state);
    }

    private final String host;
    private final int port;
    private final Listener listener;
    private final LinkedBlockingQueue<String> queue = new LinkedBlockingQueue<>(500);
    private volatile boolean running;
    private volatile Socket socket;
    private Thread thread;

    GatewayLink(String host, int port, Listener listener) {
        this.host = host;
        this.port = port;
        this.listener = listener;
    }

    void start() {
        running = true;
        thread = new Thread(this::run, "gateway-link");
        thread.setDaemon(true);
        thread.start();
    }

    void stop() {
        running = false;
        if (thread != null) thread.interrupt();
        closeQuietly(socket);
    }

    /** Never blocks: if the queue is full the oldest frame is dropped. */
    void send(String line) {
        while (!queue.offer(line)) {
            queue.poll();
        }
    }

    private void run() {
        while (running) {
            Socket s = new Socket();
            try {
                listener.onGatewayState("connecting to " + host + ":" + port);
                s.connect(new InetSocketAddress(host, port), 3000);
                s.setTcpNoDelay(true);
                socket = s;
                queue.clear(); // live stream: do not replay stale readings
                OutputStream out = s.getOutputStream();
                listener.onGatewayState("connected to " + host + ":" + port);
                while (running) {
                    String line = queue.poll(1, TimeUnit.SECONDS);
                    if (line == null) continue;
                    out.write(line.getBytes(StandardCharsets.UTF_8));
                    out.flush();
                }
            } catch (InterruptedException e) {
                break;
            } catch (IOException e) {
                if (running) listener.onGatewayState("disconnected, retrying");
            } finally {
                closeQuietly(s);
                socket = null;
            }
            if (!running) break;
            try {
                Thread.sleep(1000);
            } catch (InterruptedException e) {
                break;
            }
        }
        listener.onGatewayState("stopped");
    }

    private static void closeQuietly(Socket s) {
        if (s == null) return;
        try {
            s.close();
        } catch (IOException ignored) {
        }
    }
}
