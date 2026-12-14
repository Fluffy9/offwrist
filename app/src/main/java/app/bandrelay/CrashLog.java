package app.bandrelay;

import android.content.Context;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.PrintWriter;
import java.io.StringWriter;
import java.util.ArrayDeque;
import java.util.Date;

/**
 * Local-only crash report. If the app crashes, the stack trace and the last
 * few events are saved to a private file and shown on the next launch, where
 * you can copy them. Nothing is sent anywhere.
 */
final class CrashLog {
    private CrashLog() {}

    private static final int KEEP = 60;
    private static final ArrayDeque<String> events = new ArrayDeque<String>();
    private static File file;

    static synchronized void event(String s) {
        if (events.size() >= KEEP) events.removeFirst();
        String line = new java.text.SimpleDateFormat("HH:mm:ss.SSS", java.util.Locale.US).format(new Date()) + " " + s;
        events.addLast(line);
        DebugSink.send(line);
    }

    static void install(Context c) {
        file = new File(c.getFilesDir(), "last_crash.txt");
        final Thread.UncaughtExceptionHandler previous = Thread.getDefaultUncaughtExceptionHandler();
        Thread.setDefaultUncaughtExceptionHandler(new Thread.UncaughtExceptionHandler() {
            @Override public void uncaughtException(Thread t, Throwable e) {
                try {
                    StringWriter sw = new StringWriter();
                    PrintWriter pw = new PrintWriter(sw);
                    pw.println("Crash on thread " + t.getName() + " at " + new Date());
                    e.printStackTrace(pw);
                    pw.println("\nRecent events:");
                    synchronized (CrashLog.class) {
                        for (String s : events) pw.println(s);
                    }
                    pw.flush();
                    FileOutputStream out = new FileOutputStream(file);
                    out.write(sw.toString().getBytes("UTF-8"));
                    out.close();
                    if (DebugSink.enabled()) {
                        final String text = sw.toString();
                        Thread sender = new Thread(new Runnable() {
                            @Override public void run() {
                                DebugSink.sendBlocking(text);
                            }
                        });
                        sender.start();
                        sender.join(2000);
                    }
                } catch (Throwable ignored) {
                }
                if (previous != null) previous.uncaughtException(t, e);
            }
        });
    }

    /** @return the saved report, or null. */
    static String read() {
        try {
            if (file == null || !file.exists()) return null;
            FileInputStream in = new FileInputStream(file);
            byte[] b = new byte[(int) file.length()];
            int n = 0;
            while (n < b.length) {
                int r = in.read(b, n, b.length - n);
                if (r < 0) break;
                n += r;
            }
            in.close();
            return new String(b, 0, n, "UTF-8");
        } catch (Throwable t) {
            return null;
        }
    }

    static void clear() {
        if (file != null) file.delete();
    }
}
