package app.bandrelay;

import android.content.ContentValues;
import android.content.Context;
import android.database.Cursor;
import android.database.sqlite.SQLiteDatabase;
import android.database.sqlite.SQLiteOpenHelper;

import java.io.IOException;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.text.SimpleDateFormat;
import java.util.ArrayList;
import java.util.Date;
import java.util.List;
import java.util.Locale;

/**
 * All health history lives here, in the app's private storage on this phone.
 * It is not uploaded anywhere. (The database file is not encrypted by the app;
 * it relies on the phone's own storage encryption.)
 */
final class Store extends SQLiteOpenHelper {
    private static final int VERSION = 3;

    static final class Series {
        long[] t = new long[0];
        int[] v = new int[0];
    }

    static final class Sleep {
        long start;
        int unit;
        int[] values;
    }

    Store(Context c) {
        super(c, "health.db", null, VERSION);
    }

    @Override public void onCreate(SQLiteDatabase db) {
        db.execSQL("CREATE TABLE hr (ts INTEGER PRIMARY KEY, bpm INTEGER NOT NULL)");
        db.execSQL("CREATE TABLE day (day INTEGER PRIMARY KEY, steps INTEGER, dist REAL, cal REAL, goal INTEGER, active INTEGER DEFAULT 0)");
        db.execSQL("CREATE TABLE sleep (start INTEGER PRIMARY KEY, unit INTEGER, vals TEXT)");
        db.execSQL("CREATE TABLE battery (ts INTEGER PRIMARY KEY, pct INTEGER NOT NULL)");
        createV3(db);
    }

    private static void createV3(SQLiteDatabase db) {
        db.execSQL("CREATE TABLE IF NOT EXISTS spo2 (ts INTEGER PRIMARY KEY, pct INTEGER NOT NULL)");
        db.execSQL("CREATE TABLE IF NOT EXISTS temp (ts INTEGER PRIMARY KEY, c10 INTEGER NOT NULL)");
        db.execSQL("CREATE TABLE IF NOT EXISTS hrv (ts INTEGER PRIMARY KEY, hrv INTEGER, stress INTEGER, vasc INTEGER, hi INTEGER, lo INTEGER, hr INTEGER)");
    }

    @Override public void onUpgrade(SQLiteDatabase db, int from, int to) {
        if (from < 2) {
            db.execSQL("CREATE TABLE IF NOT EXISTS battery (ts INTEGER PRIMARY KEY, pct INTEGER NOT NULL)");
        }
        if (from < 3) {
            db.execSQL("ALTER TABLE day ADD COLUMN active INTEGER DEFAULT 0");
            createV3(db);
        }
    }

    // ---- band battery -----------------------------------------------------

    void putBattery(long ts, int pct) {
        ContentValues cv = new ContentValues();
        cv.put("ts", ts);
        cv.put("pct", pct);
        getWritableDatabase().insertWithOnConflict("battery", null, cv, SQLiteDatabase.CONFLICT_REPLACE);
    }

    /** Battery readings from the last {@code days} days, oldest first: {ts, pct}. */
    List<long[]> battery(int days) {
        long from = System.currentTimeMillis() - days * 86_400_000L;
        Cursor c = getReadableDatabase().rawQuery("SELECT ts, pct FROM battery WHERE ts >= ? ORDER BY ts",
                new String[]{String.valueOf(from)});
        List<long[]> out = new ArrayList<long[]>();
        try {
            while (c.moveToNext()) out.add(new long[]{c.getLong(0), c.getLong(1)});
        } finally {
            c.close();
        }
        return out;
    }

    // ---- backup text (encrypted by BackupCodec before it leaves the phone) ---

    /** Line format: H,ts,bpm / D,day,steps,dist,cal,goal / S,start,unit,"v v v". */
    void writeBackup(java.io.Writer w) throws IOException {
        w.write("BRB-DATA 1\n");
        SQLiteDatabase db = getReadableDatabase();
        Cursor c = db.rawQuery("SELECT ts, bpm FROM hr ORDER BY ts", null);
        try {
            while (c.moveToNext()) w.write("H," + c.getLong(0) + "," + c.getInt(1) + "\n");
        } finally {
            c.close();
        }
        for (Parsers.DayTotal d : days(0, Long.MAX_VALUE)) {
            w.write("D," + d.dayStart + "," + d.steps + "," + d.distance + "," + d.calories + "," + d.goal + ","
                    + d.activeMinutes + "\n");
        }
        for (long[] r : rows("SELECT ts, pct FROM spo2 ORDER BY ts", 2)) w.write("O," + r[0] + "," + r[1] + "\n");
        for (long[] r : rows("SELECT ts, c10 FROM temp ORDER BY ts", 2)) w.write("T," + r[0] + "," + r[1] + "\n");
        for (long[] r : rows("SELECT ts, hrv, stress, vasc, hi, lo, hr FROM hrv ORDER BY ts", 7)) {
            w.write("V," + r[0] + "," + r[1] + "," + r[2] + "," + r[3] + "," + r[4] + "," + r[5] + "," + r[6] + "\n");
        }
        for (Sleep s : sleepSessions(1_000_000)) {
            StringBuilder sb = new StringBuilder();
            for (int i = 0; i < s.values.length; i++) {
                if (i > 0) sb.append(' ');
                sb.append(s.values[i]);
            }
            w.write("S," + s.start + "," + s.unit + "," + sb + "\n");
        }
        w.flush();
    }

    /** Merges a backup into the database (existing rows with the same key are replaced). Returns {hr, days, sleep}. */
    long[] readBackup(java.io.BufferedReader r) throws IOException {
        String first = r.readLine();
        if (first == null || !first.startsWith("BRB-DATA ")) throw new IOException("unrecognised backup content");
        SQLiteDatabase db = getWritableDatabase();
        long h = 0, d = 0, s = 0;
        db.beginTransaction();
        try {
            ContentValues cv = new ContentValues();
            String line;
            while ((line = r.readLine()) != null) {
                String[] p = line.split(",", 8);
                try {
                    cv.clear();
                    if (p[0].equals("H") && p.length >= 3) {
                        cv.put("ts", Long.parseLong(p[1]));
                        cv.put("bpm", Integer.parseInt(p[2]));
                        db.insertWithOnConflict("hr", null, cv, SQLiteDatabase.CONFLICT_REPLACE);
                        h++;
                    } else if (p[0].equals("D") && p.length >= 6) {
                        cv.put("day", Long.parseLong(p[1]));
                        cv.put("steps", Integer.parseInt(p[2]));
                        cv.put("dist", Double.parseDouble(p[3]));
                        cv.put("cal", Double.parseDouble(p[4]));
                        cv.put("goal", Integer.parseInt(p[5]));
                        cv.put("active", p.length >= 7 ? Integer.parseInt(p[6]) : 0);
                        db.insertWithOnConflict("day", null, cv, SQLiteDatabase.CONFLICT_REPLACE);
                        d++;
                    } else if (p[0].equals("O") && p.length >= 3) {
                        cv.put("ts", Long.parseLong(p[1]));
                        cv.put("pct", Integer.parseInt(p[2]));
                        db.insertWithOnConflict("spo2", null, cv, SQLiteDatabase.CONFLICT_REPLACE);
                    } else if (p[0].equals("T") && p.length >= 3) {
                        cv.put("ts", Long.parseLong(p[1]));
                        cv.put("c10", Integer.parseInt(p[2]));
                        db.insertWithOnConflict("temp", null, cv, SQLiteDatabase.CONFLICT_REPLACE);
                    } else if (p[0].equals("V") && p.length >= 8) {
                        cv.put("ts", Long.parseLong(p[1]));
                        cv.put("hrv", Integer.parseInt(p[2]));
                        cv.put("stress", Integer.parseInt(p[3]));
                        cv.put("vasc", Integer.parseInt(p[4]));
                        cv.put("hi", Integer.parseInt(p[5]));
                        cv.put("lo", Integer.parseInt(p[6]));
                        cv.put("hr", Integer.parseInt(p[7]));
                        db.insertWithOnConflict("hrv", null, cv, SQLiteDatabase.CONFLICT_REPLACE);
                    } else if (p[0].equals("S") && p.length >= 4) {
                        cv.put("start", Long.parseLong(p[1]));
                        cv.put("unit", Integer.parseInt(p[2]));
                        cv.put("vals", p[3]);
                        db.insertWithOnConflict("sleep", null, cv, SQLiteDatabase.CONFLICT_REPLACE);
                        s++;
                    }
                } catch (NumberFormatException skip) {
                    // ignore one bad line, keep the rest
                }
            }
            db.setTransactionSuccessful();
        } finally {
            db.endTransaction();
        }
        return new long[]{h, d, s};
    }

    // ---- heart rate -------------------------------------------------------

    void putHr(List<long[]> samples) {
        if (samples.isEmpty()) return;
        SQLiteDatabase db = getWritableDatabase();
        db.beginTransaction();
        try {
            ContentValues cv = new ContentValues();
            for (long[] s : samples) {
                cv.clear();
                cv.put("ts", s[0]);
                cv.put("bpm", (int) s[1]);
                db.insertWithOnConflict("hr", null, cv, SQLiteDatabase.CONFLICT_REPLACE);
            }
            db.setTransactionSuccessful();
        } finally {
            db.endTransaction();
        }
    }

    void putHr(long ts, int bpm) {
        ContentValues cv = new ContentValues();
        cv.put("ts", ts);
        cv.put("bpm", bpm);
        getWritableDatabase().insertWithOnConflict("hr", null, cv, SQLiteDatabase.CONFLICT_REPLACE);
    }

    Series hr(long from, long to) {
        Cursor c = getReadableDatabase().rawQuery(
                "SELECT ts, bpm FROM hr WHERE ts >= ? AND ts < ? ORDER BY ts",
                new String[]{String.valueOf(from), String.valueOf(to)});
        try {
            Series s = new Series();
            s.t = new long[c.getCount()];
            s.v = new int[c.getCount()];
            int i = 0;
            while (c.moveToNext()) {
                s.t[i] = c.getLong(0);
                s.v[i] = c.getInt(1);
                i++;
            }
            return s;
        } finally {
            c.close();
        }
    }

    /** Timestamp of the newest stored heart rate, or 0. */
    long latestHrTs() {
        Cursor c = getReadableDatabase().rawQuery("SELECT MAX(ts) FROM hr", null);
        try {
            return c.moveToFirst() && !c.isNull(0) ? c.getLong(0) : 0;
        } finally {
            c.close();
        }
    }

    int latestHr() {
        Cursor c = getReadableDatabase().rawQuery("SELECT bpm FROM hr ORDER BY ts DESC LIMIT 1", null);
        try {
            return c.moveToFirst() ? c.getInt(0) : -1;
        } finally {
            c.close();
        }
    }

    // ---- daily totals -----------------------------------------------------

    void putDays(List<Parsers.DayTotal> days) {
        if (days.isEmpty()) return;
        SQLiteDatabase db = getWritableDatabase();
        db.beginTransaction();
        try {
            ContentValues cv = new ContentValues();
            for (Parsers.DayTotal d : days) {
                cv.clear();
                cv.put("day", d.dayStart);
                cv.put("steps", d.steps);
                cv.put("dist", d.distance);
                cv.put("cal", d.calories);
                cv.put("goal", d.goal);
                cv.put("active", d.activeMinutes);
                db.insertWithOnConflict("day", null, cv, SQLiteDatabase.CONFLICT_REPLACE);
            }
            db.setTransactionSuccessful();
        } finally {
            db.endTransaction();
        }
    }

    /** Daily totals in [from, to), oldest first. */
    List<Parsers.DayTotal> days(long from, long to) {
        Cursor c = getReadableDatabase().rawQuery(
                "SELECT day, steps, dist, cal, goal, active FROM day WHERE day >= ? AND day < ? ORDER BY day",
                new String[]{String.valueOf(from), String.valueOf(to)});
        List<Parsers.DayTotal> out = new ArrayList<Parsers.DayTotal>();
        try {
            while (c.moveToNext()) {
                Parsers.DayTotal d = new Parsers.DayTotal();
                d.dayStart = c.getLong(0);
                d.steps = c.getInt(1);
                d.distance = c.getDouble(2);
                d.calories = c.getDouble(3);
                d.goal = c.getInt(4);
                d.activeMinutes = c.getInt(5);
                out.add(d);
            }
        } finally {
            c.close();
        }
        return out;
    }

    // ---- sleep ------------------------------------------------------------

    void putSleep(List<Parsers.SleepSession> sessions) {
        if (sessions.isEmpty()) return;
        SQLiteDatabase db = getWritableDatabase();
        db.beginTransaction();
        try {
            ContentValues cv = new ContentValues();
            for (Parsers.SleepSession s : sessions) {
                StringBuilder sb = new StringBuilder();
                for (int i = 0; i < s.values.length; i++) {
                    if (i > 0) sb.append(' ');
                    sb.append(s.values[i]);
                }
                cv.clear();
                cv.put("start", s.start);
                cv.put("unit", s.unitMinutes);
                cv.put("vals", sb.toString());
                db.insertWithOnConflict("sleep", null, cv, SQLiteDatabase.CONFLICT_REPLACE);
            }
            db.setTransactionSuccessful();
        } finally {
            db.endTransaction();
        }
    }

    List<Sleep> sleepSessions(int limit) {
        Cursor c = getReadableDatabase().rawQuery(
                "SELECT start, unit, vals FROM sleep ORDER BY start DESC LIMIT " + limit, null);
        List<Sleep> out = new ArrayList<Sleep>();
        try {
            while (c.moveToNext()) {
                Sleep s = new Sleep();
                s.start = c.getLong(0);
                s.unit = c.getInt(1);
                String[] p = c.getString(2).split(" ");
                s.values = new int[p.length];
                for (int i = 0; i < p.length; i++) s.values[i] = Parsers.toInt(p[i], 0);
                out.add(s);
            }
        } finally {
            c.close();
        }
        return out;
    }

    // ---- blood oxygen, temperature, HRV, static heart rate -----------------

    private List<long[]> rows(String sql, int cols) {
        Cursor c = getReadableDatabase().rawQuery(sql, null);
        List<long[]> out = new ArrayList<long[]>();
        try {
            while (c.moveToNext()) {
                long[] r = new long[cols];
                for (int i = 0; i < cols; i++) r[i] = c.getLong(i);
                out.add(r);
            }
        } finally {
            c.close();
        }
        return out;
    }

    private void putPairs(String table, String col, List<long[]> pairs, boolean replace) {
        if (pairs.isEmpty()) return;
        SQLiteDatabase db = getWritableDatabase();
        db.beginTransaction();
        try {
            ContentValues cv = new ContentValues();
            for (long[] p : pairs) {
                cv.clear();
                cv.put("ts", p[0]);
                cv.put(col, p[1]);
                db.insertWithOnConflict(table, null, cv,
                        replace ? SQLiteDatabase.CONFLICT_REPLACE : SQLiteDatabase.CONFLICT_IGNORE);
            }
            db.setTransactionSuccessful();
        } finally {
            db.endTransaction();
        }
    }

    /** Single heart rate measurements from the band; never overwrite a continuous sample. */
    void putStaticHr(List<long[]> samples) {
        putPairs("hr", "bpm", samples, false);
    }

    void putSpo2(List<long[]> samples) {
        putPairs("spo2", "pct", samples, true);
    }

    void putTemp(List<long[]> samples) {
        putPairs("temp", "c10", samples, true);
    }

    void putTemp(long ts, int c10) {
        List<long[]> one = new ArrayList<long[]>();
        one.add(new long[]{ts, c10});
        putPairs("temp", "c10", one, true);
    }

    void putHrv(List<long[]> tests) {
        if (tests.isEmpty()) return;
        SQLiteDatabase db = getWritableDatabase();
        db.beginTransaction();
        try {
            ContentValues cv = new ContentValues();
            for (long[] r : tests) {
                cv.clear();
                cv.put("ts", r[0]);
                cv.put("hrv", r[1]);
                cv.put("stress", r[2]);
                cv.put("vasc", r[3]);
                cv.put("hi", r[4]);
                cv.put("lo", r[5]);
                cv.put("hr", r[6]);
                db.insertWithOnConflict("hrv", null, cv, SQLiteDatabase.CONFLICT_REPLACE);
            }
            db.setTransactionSuccessful();
        } finally {
            db.endTransaction();
        }
    }

    /** {ts, value} pairs in [from, to), oldest first. */
    Series pairs(String table, String col, long from, long to) {
        List<long[]> r = rows("SELECT ts, " + col + " FROM " + table + " WHERE ts >= " + from + " AND ts < " + to
                + " ORDER BY ts", 2);
        Series s = new Series();
        s.t = new long[r.size()];
        s.v = new int[r.size()];
        for (int i = 0; i < s.t.length; i++) {
            s.t[i] = r.get(i)[0];
            s.v[i] = (int) r.get(i)[1];
        }
        return s;
    }

    /** HRV tests in [from, to): {ts, hrv, stress, vascularAging, highBP, lowBP, heartRate}, oldest first. */
    List<long[]> hrvTests(long from, long to) {
        return rows("SELECT ts, hrv, stress, vasc, hi, lo, hr FROM hrv WHERE ts >= " + from + " AND ts < " + to
                + " ORDER BY ts", 7);
    }

    // ---- your data --------------------------------------------------------

    /** Row counts: {heart rate samples, days, sleep sessions, blood oxygen, temperature, HRV tests}. */
    long[] counts() {
        SQLiteDatabase db = getReadableDatabase();
        return new long[]{count(db, "hr"), count(db, "day"), count(db, "sleep"), count(db, "spo2"),
                count(db, "temp"), count(db, "hrv")};
    }

    private static long count(SQLiteDatabase db, String table) {
        Cursor c = db.rawQuery("SELECT COUNT(*) FROM " + table, null);
        try {
            return c.moveToFirst() ? c.getLong(0) : 0;
        } finally {
            c.close();
        }
    }

    void eraseAll() {
        SQLiteDatabase db = getWritableDatabase();
        db.delete("hr", null, null);
        db.delete("day", null, null);
        db.delete("sleep", null, null);
        db.delete("battery", null, null);
        db.delete("spo2", null, null);
        db.delete("temp", null, null);
        db.delete("hrv", null, null);
    }

    /** One long-format CSV: kind,time,value,extra. */
    void exportCsv(OutputStream out) throws IOException {
        SimpleDateFormat f = new SimpleDateFormat("yyyy-MM-dd'T'HH:mm:ss", Locale.US);
        StringBuilder sb = new StringBuilder("kind,time,value,extra\n");
        SQLiteDatabase db = getReadableDatabase();
        Cursor c = db.rawQuery("SELECT ts, bpm FROM hr ORDER BY ts", null);
        try {
            while (c.moveToNext()) {
                sb.append("heart_rate,").append(f.format(new Date(c.getLong(0)))).append(',')
                        .append(c.getInt(1)).append(",\n");
                if (sb.length() > 65536) {
                    out.write(sb.toString().getBytes(StandardCharsets.UTF_8));
                    sb.setLength(0);
                }
            }
        } finally {
            c.close();
        }
        for (Parsers.DayTotal d : days(0, Long.MAX_VALUE)) {
            sb.append("steps,").append(f.format(new Date(d.dayStart))).append(',').append(d.steps)
                    .append(",goal=").append(d.goal).append('\n');
        }
        for (Parsers.DayTotal d : days(0, Long.MAX_VALUE)) {
            String day = f.format(new Date(d.dayStart));
            sb.append("distance_km,").append(day).append(',').append(d.distance).append(",\n");
            sb.append("calories_kcal,").append(day).append(',').append(d.calories).append(",\n");
            sb.append("active_minutes,").append(day).append(',').append(d.activeMinutes).append(",\n");
        }
        for (long[] r : rows("SELECT ts, pct FROM spo2 ORDER BY ts", 2)) {
            sb.append("spo2_percent,").append(f.format(new Date(r[0]))).append(',').append(r[1]).append(",\n");
        }
        for (long[] r : rows("SELECT ts, c10 FROM temp ORDER BY ts", 2)) {
            sb.append("skin_temp_c,").append(f.format(new Date(r[0]))).append(',').append(r[1] / 10.0).append(",\n");
        }
        for (long[] r : rows("SELECT ts, hrv, stress, vasc, hi, lo, hr FROM hrv ORDER BY ts", 7)) {
            sb.append("hrv,").append(f.format(new Date(r[0]))).append(',').append(r[1]).append(",stress=").append(r[2])
                    .append(" vascular_age=").append(r[3]).append(" bp=").append(r[4]).append('/').append(r[5])
                    .append(" hr=").append(r[6]).append('\n');
        }
        for (Sleep s : sleepSessions(100000)) {
            sb.append("sleep_minutes,").append(f.format(new Date(s.start))).append(',')
                    .append((long) s.values.length * s.unit).append(",\n");
        }
        out.write(sb.toString().getBytes(StandardCharsets.UTF_8));
        out.flush();
    }
}
