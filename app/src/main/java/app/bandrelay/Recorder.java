package app.bandrelay;

import android.content.ContentResolver;
import android.net.Uri;
import java.io.IOException;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/**
 * Writes the same frames that go to the gateway into a file the user chose
 * with the system file picker, so the app needs no storage permission.
 * One Recorder per recording; each frame is flushed as it is written.
 */
final class Recorder {
    private final ExecutorService io = Executors.newSingleThreadExecutor();
    private volatile OutputStream out;

    boolean open(ContentResolver resolver, Uri uri) {
        try {
            out = resolver.openOutputStream(uri, "w");
            return out != null;
        } catch (Exception e) {
            return false;
        }
    }

    void write(String line) {
        final OutputStream o = out;
        if (o == null) return;
        io.execute(() -> {
            try {
                o.write(line.getBytes(StandardCharsets.UTF_8));
                o.flush();
            } catch (IOException ignored) {
            }
        });
    }

    void close() {
        final OutputStream o = out;
        out = null;
        io.execute(() -> {
            try {
                if (o != null) o.close();
            } catch (IOException ignored) {
            }
        });
        io.shutdown();
    }
}
