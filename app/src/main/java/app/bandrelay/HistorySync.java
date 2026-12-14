package app.bandrelay;

import android.os.Handler;
import android.os.Looper;

import com.jstyle.blesdk2208.Util.BleSDK;
import com.jstyle.blesdk2208.constant.BleConst;
import com.jstyle.blesdk2208.constant.DeviceKey;

import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

/**
 * Reads what the band has stored: daily steps, sleep, then heart rate.
 * The band pages its answers; after every 50 packets the app has to ask it to
 * continue (mode 2) until a packet says the data has ended. This never sends
 * the band's "delete" mode, so the band keeps its copy.
 */
final class HistorySync {
    interface Callback {
        void onProgress(String text);
        void onDone(String summary);
    }

    private static final byte MODE_START = 0x00;
    private static final byte MODE_CONTINUE = 0x02;
    private static final long STEP_TIMEOUT_MS = 8000;

    // steps 0 and 1 only ask the band for battery and firmware; MainActivity records the answers
    private static final String[] STEP_TYPES = {
            BleConst.GetDeviceBatteryLevel, BleConst.GetDeviceVersion,
            BleConst.GetTotalActivityData, BleConst.GetDetailSleepData, BleConst.GetDynamicHR,
            BleConst.GetStaticHR, BleConst.Blood_oxygen, BleConst.GetHRVData, BleConst.Temperature_history
    };
    private static final String[] STEP_NAMES = {"battery", "firmware version", "daily steps", "sleep", "heart rate",
            "spot heart rate", "blood oxygen", "HRV", "skin temperature"};
    private static final int FIRST_DATA_STEP = 2, REQUIRED_STEPS = 5; // steps 2-4 are reported when silent; 5+ are optional

    private final BandLink band;
    private final Store store;
    private final Callback cb;
    private final Handler main = new Handler(Looper.getMainLooper());

    private int step = -1;
    private int packets;
    private boolean running;
    private final List<Map<String, String>> rows = new ArrayList<Map<String, String>>();
    private int hrAdded, dayAdded, sleepAdded, spo2Added, hrvAdded, tempAdded;
    private final List<String> notes = new ArrayList<String>();

    private final Runnable timeout = new Runnable() {
        @Override public void run() {
            if (!running) return;
            if (step >= FIRST_DATA_STEP && step < REQUIRED_STEPS) notes.add(STEP_NAMES[step] + ": no answer from the band");
            finishStep();
        }
    };

    HistorySync(BandLink band, Store store, Callback cb) {
        this.band = band;
        this.store = store;
        this.cb = cb;
    }

    boolean isRunning() {
        return running;
    }

    void start() {
        running = true;
        step = -1;
        hrAdded = dayAdded = sleepAdded = spo2Added = hrvAdded = tempAdded = 0;
        notes.clear();
        nextStep();
    }

    void cancel() {
        running = false;
        main.removeCallbacks(timeout);
    }

    private void nextStep() {
        step++;
        if (step >= STEP_TYPES.length) {
            running = false;
            main.removeCallbacks(timeout);
            StringBuilder sb = new StringBuilder();
            sb.append("Added ").append(dayAdded).append(" days, ").append(sleepAdded).append(" sleep sessions, ")
                    .append(hrAdded).append(" heart rate samples, ").append(spo2Added).append(" blood oxygen, ")
                    .append(hrvAdded).append(" HRV tests, ").append(tempAdded).append(" temperature readings.");
            for (String n : notes) sb.append("\n").append(n);
            cb.onDone(sb.toString());
            return;
        }
        rows.clear();
        packets = 0;
        CrashLog.event("sync step " + STEP_NAMES[step]);
        cb.onProgress("Reading " + STEP_NAMES[step] + " from the band");
        request(MODE_START);
    }

    private void request(byte mode) {
        main.removeCallbacks(timeout);
        main.postDelayed(timeout, STEP_TIMEOUT_MS);
        switch (step) {
            case 0: band.send(BleSDK.GetDeviceBatteryLevel()); break;
            case 1: band.send(BleSDK.GetDeviceVersion()); break;
            case 2: band.send(BleSDK.GetTotalActivityDataWithMode(mode, "")); break;
            case 3: band.send(BleSDK.GetDetailSleepDataWithMode(mode, "")); break;
            case 4: band.send(BleSDK.GetDynamicHRWithMode(mode, "")); break;
            case 5: band.send(BleSDK.GetStaticHRWithMode(mode, "")); break;
            case 6: band.send(BleSDK.GetBloodOxygen(mode, "")); break;
            case 7: band.send(BleSDK.GetHRVDataWithMode(mode, "")); break;
            default: band.send(BleSDK.GetTemperature_historyDataWithMode(mode, "")); break;
        }
    }

    /** Feed every packet the band link could not use itself. */
    void onPacket(Map<String, Object> maps) {
        if (!running || step < 0 || step >= STEP_TYPES.length) return;
        if (!STEP_TYPES[step].equals(maps.get(DeviceKey.DataType))) return;
        packets++;
        collect(maps.get(DeviceKey.Data));
        boolean end = Boolean.TRUE.equals(maps.get(DeviceKey.End));
        if (end) {
            finishStep();
        } else if (packets % 50 == 0) {
            request(MODE_CONTINUE);
        } else {
            main.removeCallbacks(timeout);
            main.postDelayed(timeout, STEP_TIMEOUT_MS);
        }
    }

    private void collect(Object data) {
        if (data instanceof Map) {
            addRow((Map<?, ?>) data);
        } else if (data instanceof List) {
            for (Object o : (List<?>) data) {
                if (o instanceof Map) addRow((Map<?, ?>) o);
            }
        }
    }

    private void addRow(Map<?, ?> m) {
        Map<String, String> row = new HashMap<String, String>();
        for (Map.Entry<?, ?> e : m.entrySet()) {
            row.put(String.valueOf(e.getKey()), String.valueOf(e.getValue()));
        }
        rows.add(row);
    }

    private void finishStep() {
        main.removeCallbacks(timeout);
        final int which = step;
        final List<Map<String, String>> copy = new ArrayList<Map<String, String>>(rows);
        rows.clear();
        new Thread(new Runnable() {
            @Override public void run() {
                int added = save(which, copy);
                final int a = added;
                main.post(new Runnable() {
                    @Override public void run() {
                        if (!running) return;
                        if (which == 2) dayAdded = a;
                        else if (which == 3) sleepAdded = a;
                        else if (which == 4) hrAdded += a;
                        else if (which == 5) hrAdded += a;
                        else if (which == 6) spo2Added = a;
                        else if (which == 7) hrvAdded = a;
                        else if (which == 8) tempAdded = a;
                        nextStep();
                    }
                });
            }
        }).start();
    }

    private int save(int which, List<Map<String, String>> data) {
        if (which < 2) return 0;
        if (which == 2) {
            List<Parsers.DayTotal> days = new ArrayList<Parsers.DayTotal>();
            for (Map<String, String> r : data) {
                Parsers.DayTotal d = Parsers.dayTotal(r);
                if (d != null) days.add(d);
            }
            store.putDays(days);
            return days.size();
        } else if (which == 3) {
            List<Parsers.SleepSession> sessions = new ArrayList<Parsers.SleepSession>();
            for (Map<String, String> r : data) {
                Parsers.SleepSession s = Parsers.sleep(r);
                if (s != null) sessions.add(s);
            }
            store.putSleep(sessions);
            return sessions.size();
        }
        if (which == 4) {
            List<long[]> samples = new ArrayList<long[]>();
            for (Map<String, String> r : data) samples.addAll(Parsers.heartSamples(r));
            store.putHr(samples);
            return samples.size();
        }
        List<long[]> out = new ArrayList<long[]>();
        for (Map<String, String> r : data) {
            long[] v = which == 5 ? Parsers.staticHr(r) : which == 6 ? Parsers.spo2(r)
                    : which == 7 ? Parsers.hrv(r) : Parsers.temperature(r);
            if (v != null) out.add(v);
        }
        if (which == 5) store.putStaticHr(out);
        else if (which == 6) store.putSpo2(out);
        else if (which == 7) store.putHrv(out);
        else store.putTemp(out);
        return out.size();
    }
}
