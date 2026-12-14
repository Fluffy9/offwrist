package app.bandrelay;

import java.util.Calendar;

/** Time bucketing and simple statistics for charts. Pure Java so it is testable on a desktop JVM. */
final class Aggregates {
    private Aggregates() {}

    /** Parallel arrays: one value per bucket; NaN where the bucket has no samples. */
    static final class Buckets {
        long from;
        long bucketMs;
        float[] avg, min, max;
        int[] count;
        long[] mid;   // bucket centre time
    }

    static long dayStart(long ts) {
        Calendar c = Calendar.getInstance();
        c.setTimeInMillis(ts);
        c.set(Calendar.HOUR_OF_DAY, 0);
        c.set(Calendar.MINUTE, 0);
        c.set(Calendar.SECOND, 0);
        c.set(Calendar.MILLISECOND, 0);
        return c.getTimeInMillis();
    }

    /** Start of the day {@code days} days after the given day start (DST-safe). */
    static long addDays(long dayStart, int days) {
        Calendar c = Calendar.getInstance();
        c.setTimeInMillis(dayStart);
        c.add(Calendar.DAY_OF_YEAR, days);
        return c.getTimeInMillis();
    }

    static Buckets bucket(long[] ts, int[] values, long from, long to, long bucketMs) {
        float[] f = new float[values.length];
        for (int i = 0; i < f.length; i++) f[i] = values[i];
        return bucket(ts, f, from, to, bucketMs);
    }

    /** Buckets samples (ts ascending not required) into [from, to). */
    static Buckets bucket(long[] ts, float[] bpm, long from, long to, long bucketMs) {
        int n = (int) Math.max(1, (to - from + bucketMs - 1) / bucketMs);
        Buckets b = new Buckets();
        b.from = from;
        b.bucketMs = bucketMs;
        b.avg = new float[n];
        b.min = new float[n];
        b.max = new float[n];
        b.count = new int[n];
        b.mid = new long[n];
        double[] sum = new double[n];
        for (int i = 0; i < n; i++) {
            b.min[i] = Float.MAX_VALUE;
            b.max[i] = -Float.MAX_VALUE;
            b.mid[i] = from + i * bucketMs + bucketMs / 2;
        }
        for (int i = 0; i < ts.length; i++) {
            if (ts[i] < from || ts[i] >= to) continue;
            int k = (int) ((ts[i] - from) / bucketMs);
            if (k < 0 || k >= n) continue;
            sum[k] += bpm[i];
            b.count[k]++;
            if (bpm[i] < b.min[k]) b.min[k] = bpm[i];
            if (bpm[i] > b.max[k]) b.max[k] = bpm[i];
        }
        for (int i = 0; i < n; i++) {
            if (b.count[i] == 0) {
                b.avg[i] = b.min[i] = b.max[i] = Float.NaN;
            } else {
                b.avg[i] = (float) (sum[i] / b.count[i]);
            }
        }
        return b;
    }

    /** @return lowest sample in the range, or -1. */
    static int lowest(int[] bpm) {
        int m = Integer.MAX_VALUE;
        for (int v : bpm) if (v < m) m = v;
        return m == Integer.MAX_VALUE ? -1 : m;
    }

    /** @return mean of the samples, or -1. */
    static int average(int[] bpm) {
        if (bpm.length == 0) return -1;
        double s = 0;
        for (int v : bpm) s += v;
        return (int) Math.round(s / bpm.length);
    }

    /**
     * Rough days of battery left from readings {ts, pct}, oldest first. Uses only the
     * readings since the last charge (a rise of 3 points or more), and needs at least
     * 6 hours and a 3 point drop. Returns -1 when it cannot say.
     */
    static double batteryDaysLeft(java.util.List<long[]> pts) {
        int start = 0;
        for (int i = 1; i < pts.size(); i++) {
            if (pts.get(i)[1] - pts.get(i - 1)[1] >= 3) start = i;
        }
        if (pts.size() - start < 2) return -1;
        long[] a = pts.get(start), b = pts.get(pts.size() - 1);
        long spanMs = b[0] - a[0];
        long drop = a[1] - b[1];
        if (spanMs < 6 * 3600_000L || drop < 3) return -1;
        double perDay = drop / (spanMs / 86_400_000.0);
        return b[1] / perDay;
    }

    /** "7h 05m" style duration. */
    static String duration(long minutes) {
        long h = minutes / 60, m = minutes % 60;
        return h > 0 ? h + "h " + (m < 10 ? "0" : "") + m + "m" : m + "m";
    }
}
