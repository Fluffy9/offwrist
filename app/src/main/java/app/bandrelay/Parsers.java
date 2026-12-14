package app.bandrelay;

import java.text.ParsePosition;
import java.text.SimpleDateFormat;
import java.util.ArrayList;
import java.util.Date;
import java.util.List;
import java.util.Locale;
import java.util.Map;

/**
 * Turns the band's history records (as handed over by the vendor jar) into
 * plain values. Pure Java, no Android classes, so it can be tested on a desktop JVM.
 *
 * Formats follow the vendor demo: heart rate and steps use "yy.MM.dd HH:mm:ss",
 * sleep uses "yyyy-MM-dd HH:mm:ss"; both are accepted everywhere.
 */
final class Parsers {
    private Parsers() {}

    static final int MIN_BPM = 30;
    static final int MAX_BPM = 230;

    static final class DayTotal {
        long dayStart;   // local midnight, ms
        int steps;
        double distance;
        double calories;
        int goal;
        int activeMinutes; // the band's ExerciseTime, minutes
    }

    static final class SleepSession {
        long start;      // ms
        int unitMinutes; // minutes represented by each value
        int[] values;
    }

    /** @return epoch ms in the phone's time zone, or -1 if the text is not a date. */
    static long parseDate(String s) {
        if (s == null) return -1;
        String text = s.trim();
        if (text.isEmpty()) return -1;
        boolean time = text.indexOf(' ') >= 0;
        String day = time ? text.substring(0, text.indexOf(' ')) : text;
        int sep = day.indexOf('-') >= 0 ? '-' : '.';
        int first = day.indexOf(sep);
        if (first != 2 && first != 4) return -1;
        String pattern = (first == 4 ? "yyyy" : "yy") + (char) sep + "MM" + (char) sep + "dd"
                + (time ? " HH:mm:ss" : "");
        SimpleDateFormat f = new SimpleDateFormat(pattern, Locale.US);
        f.setLenient(false);
        ParsePosition pos = new ParsePosition(0);
        Date d = f.parse(text, pos);
        return d != null && pos.getIndex() == text.length() ? d.getTime() : -1;
    }

    /** One record is a start time plus one heart rate per minute; 0 means "no reading". */
    static List<long[]> heartSamples(Map<String, String> row) {
        List<long[]> out = new ArrayList<long[]>();
        if (row == null) return out;
        long start = parseDate(row.get("date"));
        String arr = row.get("arrayDynamicHR");
        if (start < 0 || arr == null) return out;
        String[] parts = arr.trim().split("\\s+");
        for (int i = 0; i < parts.length; i++) {
            int bpm = toInt(parts[i], 0);
            if (bpm >= MIN_BPM && bpm <= MAX_BPM) {
                out.add(new long[]{start + i * 60_000L, bpm});
            }
        }
        return out;
    }

    static DayTotal dayTotal(Map<String, String> row) {
        if (row == null) return null;
        long d = parseDate(row.get("date"));
        if (d < 0) return null;
        DayTotal t = new DayTotal();
        t.dayStart = Aggregates.dayStart(d);
        t.steps = toInt(row.get("step"), 0);
        t.distance = toDouble(row.get("distance"), 0);
        t.calories = toDouble(row.get("calories"), 0);
        t.goal = toInt(row.get("goal"), 0);
        t.activeMinutes = toInt(row.get("ExerciseTime"), 0);
        return t;
    }

    static SleepSession sleep(Map<String, String> row) {
        if (row == null) return null;
        long start = parseDate(row.get("date"));
        String arr = row.get("arraySleepQuality");
        if (start < 0 || arr == null || arr.trim().isEmpty()) return null;
        String[] parts = arr.trim().split("\\s+");
        SleepSession s = new SleepSession();
        s.start = start;
        s.unitMinutes = Math.max(1, toInt(row.get("sleepUnitLength"), 1));
        s.values = new int[parts.length];
        for (int i = 0; i < parts.length; i++) s.values[i] = toInt(parts[i], 0);
        return s;
    }

    /** Blood oxygen record {date, Blood_oxygen} -> {ts, percent}, or null. */
    static long[] spo2(Map<String, String> row) {
        if (row == null) return null;
        long ts = parseDate(row.get("date"));
        int pct = toInt(row.get("Blood_oxygen"), 0);
        return ts >= 0 && pct >= 50 && pct <= 100 ? new long[]{ts, pct} : null;
    }

    /** Temperature record {date, temperature} -> {ts, tenths of a degree C}, or null. */
    static long[] temperature(Map<String, String> row) {
        if (row == null) return null;
        long ts = parseDate(row.get("date"));
        double v = toDouble(row.get("temperature"), 0);
        if (v >= 250 && v <= 450) v /= 10.0; // in case the band sent tenths
        return ts >= 0 && v >= 25.0 && v <= 45.0 ? new long[]{ts, Math.round(v * 10)} : null;
    }

    /** Single heart rate measurement {date, onceHeartValue} -> {ts, bpm}, or null. */
    static long[] staticHr(Map<String, String> row) {
        if (row == null) return null;
        long ts = parseDate(row.get("date"));
        int bpm = toInt(row.get("onceHeartValue"), 0);
        return ts >= 0 && bpm >= MIN_BPM && bpm <= MAX_BPM ? new long[]{ts, bpm} : null;
    }

    /**
     * HRV test {date, hrv, vascularAging, stress, highBP, lowBP, heartRate}
     * -> {ts, hrv, stress, vascularAging, highBP, lowBP, heartRate}, or null.
     * These are the band's own algorithm outputs; their scale is not documented.
     */
    static long[] hrv(Map<String, String> row) {
        if (row == null) return null;
        long ts = parseDate(row.get("date"));
        if (ts < 0) return null;
        long[] r = {ts, toInt(row.get("hrv"), 0), toInt(row.get("stress"), 0), toInt(row.get("vascularAging"), 0),
                toInt(row.get("highBP"), 0), toInt(row.get("lowBP"), 0), toInt(row.get("heartRate"), 0)};
        if (r[1] <= 0 && r[2] <= 0 && r[4] <= 0) return null; // an empty test
        return r;
    }

    /** Battery percent from a packet's data map, or -1. */
    static int batteryLevel(Object data) {
        if (!(data instanceof Map)) return -1;
        Object v = ((Map<?, ?>) data).get("batteryLevel");
        int pct = v == null ? -1 : toInt(String.valueOf(v), -1);
        return pct >= 0 && pct <= 100 ? pct : -1;
    }

    /** Firmware version text from a packet's data map, or null. */
    static String firmware(Object data) {
        if (!(data instanceof Map)) return null;
        Object v = ((Map<?, ?>) data).get("deviceVersion");
        if (v == null) return null;
        String s = String.valueOf(v).trim();
        return s.matches("[A-Za-z0-9._-]{1,24}") ? s : null;
    }

    static int toInt(String s, int dflt) {
        if (s == null) return dflt;
        try {
            return (int) Math.round(Double.parseDouble(s.trim()));
        } catch (NumberFormatException e) {
            return dflt;
        }
    }

    static double toDouble(String s, double dflt) {
        if (s == null) return dflt;
        try {
            return Double.parseDouble(s.trim());
        } catch (NumberFormatException e) {
            return dflt;
        }
    }
}
