package app.bandrelay;

import android.Manifest;
import android.app.Activity;
import android.app.AlertDialog;
import android.bluetooth.BluetoothAdapter;
import android.bluetooth.BluetoothManager;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.graphics.Typeface;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowManager;

import com.jstyle.blesdk2208.Util.BleSDK;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.TextView;
import android.widget.Toast;

import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.security.SecureRandom;
import java.text.SimpleDateFormat;
import java.util.ArrayList;
import java.util.Collections;
import java.util.Comparator;
import java.util.Date;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;

/**
 * Hosts the tabs and owns everything that talks to the band: history sync,
 * the live stream and the optional gateway relay. No accounts, no cloud,
 * no analytics; all history stays in this app's private storage.
 */
public class MainActivity extends Activity {
    private static final int REQ_PERMS = 10;
    private static final int REQ_RECORD = 11;
    private static final int REQ_EXPORT = 12;
    private static final String PREFS = "relay";

    private static final int IDLE = 0, SYNC = 1, LIVE = 2;
    private static final long CONNECT_TIMEOUT_MS = 25_000;

    private SharedPreferences prefs;
    private BluetoothAdapter adapter;
    private BandLink band;
    private GatewayLink gateway;
    private Recorder recorder;
    private Store store;
    private HistorySync history;

    private Screen[] screens;
    private TextView[] tabViews;
    private FrameLayout content;
    private int tab;
    private RelayScreen relay;

    private int mode = IDLE;
    private int pendingAction = IDLE;
    private boolean scanning;
    private String syncText = "";
    private String session = "";
    private long seq;
    private long frames;
    private byte[] key = new byte[0];
    private long lastReadingMs;
    private long lastStoredMs, lastTempStoredMs;
    private WearDetector wear = new WearDetector();

    private final Handler ui = new Handler(Looper.getMainLooper());
    private final Runnable ticker = new Runnable() {
        @Override public void run() {
            refreshRelay();
            ui.postDelayed(this, 500);
        }
    };
    private final Runnable connectTimeout = new Runnable() {
        @Override public void run() {
            if (mode == SYNC && (history == null || !history.isRunning())) {
                finishSync("Could not reach the band. Make sure it is nearby, awake, and not connected to "
                        + "another app.");
            }
        }
    };

    private static final class Found {
        String name, address;
        int rssi;
    }

    // ---- lifecycle --------------------------------------------------------

    @Override protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        CrashLog.install(this);
        prefs = getSharedPreferences(PREFS, MODE_PRIVATE);
        DebugSink.raw = prefs.getBoolean("dbg_raw", false); // raw health data in debug logs is opt-in
        if (prefs.getBoolean("dbg_on", false)) DebugSink.configure(serverHost(), serverToken());
        store = new Store(this);
        getWindow().setStatusBarColor(Theme.BG);
        getWindow().setNavigationBarColor(Theme.CARD);
        buildUi();
        BluetoothManager bm = (BluetoothManager) getSystemService(Context.BLUETOOTH_SERVICE);
        adapter = bm == null ? null : bm.getAdapter();
        if (adapter != null) band = new BandLink(this, adapter, bandListener);
        long last = prefs.getLong("last_sync", 0);
        syncText = adapter == null ? "This phone has no Bluetooth"
                : last == 0 ? "Not synced yet" : "Last synced " + when(last);
        select(0);
        showCrashReport();
    }

    private void showCrashReport() {
        final String report = CrashLog.read();
        if (report == null) return;
        final android.widget.TextView tv = Theme.label(this, report, 11, Theme.TEXT, false);
        tv.setTextIsSelectable(true);
        tv.setPadding(Theme.dp(this, 16), Theme.dp(this, 8), Theme.dp(this, 16), Theme.dp(this, 8));
        android.widget.ScrollView sv = new android.widget.ScrollView(this);
        sv.addView(tv);
        new AlertDialog.Builder(this)
                .setTitle("The app crashed last time")
                .setView(sv)
                .setPositiveButton("Copy", new android.content.DialogInterface.OnClickListener() {
                    @Override public void onClick(android.content.DialogInterface d, int w) {
                        ((android.content.ClipboardManager) getSystemService(Context.CLIPBOARD_SERVICE))
                                .setPrimaryClip(android.content.ClipData.newPlainText("crash", report));
                        CrashLog.clear();
                    }
                })
                .setNegativeButton("Dismiss", new android.content.DialogInterface.OnClickListener() {
                    @Override public void onClick(android.content.DialogInterface d, int w) {
                        CrashLog.clear();
                    }
                })
                .show();
    }

    @Override protected void onResume() {
        super.onResume();
        ui.post(ticker);
        screens[tab].refresh();
    }

    @Override protected void onPause() {
        super.onPause();
        ui.removeCallbacks(ticker);
    }

    @Override protected void onDestroy() {
        super.onDestroy();
        ui.removeCallbacks(connectTimeout);
        if (history != null) history.cancel();
        stopLive();
        stopRecording();
        if (band != null && mode == SYNC) band.stop();
    }

    // ---- shell ------------------------------------------------------------

    private void buildUi() {
        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setBackgroundColor(Theme.BG);

        content = new FrameLayout(this);
        root.addView(content, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1));

        relay = new RelayScreen(this);
        screens = new Screen[]{new TodayScreen(this), new TrendsScreen(this), new SleepScreen(this),
                new VitalsScreen(this), relay, new DataScreen(this)};
        String[] names = {"Today", "Trends", "Sleep", "Vitals", "Relay", "Data"};

        LinearLayout nav = new LinearLayout(this);
        nav.setOrientation(LinearLayout.HORIZONTAL);
        nav.setBackgroundColor(Theme.CARD);
        tabViews = new TextView[names.length];
        for (int i = 0; i < names.length; i++) {
            final int idx = i;
            TextView t = Theme.label(this, names[i], 13, Theme.MUTED, false);
            t.setGravity(Gravity.CENTER);
            t.setPadding(0, Theme.dp(this, 14), 0, Theme.dp(this, 14));
            t.setOnClickListener(new View.OnClickListener() {
                @Override public void onClick(View v) {
                    select(idx);
                }
            });
            tabViews[i] = t;
            nav.addView(t, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));
        }
        root.addView(nav, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT));
        setContentView(root);
    }

    private void select(int i) {
        tab = i;
        content.removeAllViews();
        content.addView(screens[i].view, new FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.MATCH_PARENT));
        for (int k = 0; k < tabViews.length; k++) {
            tabViews[k].setTextColor(k == i ? Theme.ACCENT : Theme.MUTED);
            tabViews[k].setTypeface(k == i ? Typeface.DEFAULT_BOLD : Typeface.DEFAULT);
        }
        screens[i].refresh();
    }

    private void refreshAll() {
        screens[tab].refresh();
    }

    // ---- accessors for screens -------------------------------------------

    Store store() {
        return store;
    }

    boolean busy() {
        return mode != IDLE;
    }

    String syncText() {
        return syncText;
    }

    String pref(String k) {
        return prefs.getString(k, "");
    }

    String prefOr(String k, String d) {
        return prefs.getString(k, d);
    }

    // ---- server settings (debug log and backup) --------------------------

    String serverHost() {
        // no default: nothing is sent anywhere until you enter your own server
        return prefs.getString("srv_host", prefs.getString("dbg_host", ""));
    }

    String serverToken() {
        return prefs.getString("srv_token", prefs.getString("dbg_token", ""));
    }

    /** @return an error text, or null on success. */
    String saveServer(String host, String token) {
        String err = DebugSink.check(host, token);
        if (err != null) return err;
        prefs.edit().putString("srv_host", host).putString("srv_token", token).apply();
        if (DebugSink.enabled()) DebugSink.configure(host, token);
        return null;
    }

    /** @return an error text, or null on success. */
    String setDebugEnabled(boolean on) {
        if (on) {
            String err = DebugSink.configure(serverHost(), serverToken());
            if (err != null) return err;
            CrashLog.event("debug log enabled (app " + Build.MODEL + ", Android " + Build.VERSION.RELEASE + ")");
        } else {
            DebugSink.configure(null, null);
        }
        prefs.edit().putBoolean("dbg_on", on).apply();
        return null;
    }

    // ---- encrypted backup and restore ------------------------------------

    String backupStatus = "";

    private void setBackupStatus(final String text) {
        runOnUiThread(new Runnable() {
            @Override public void run() {
                backupStatus = text;
                refreshAll();
            }
        });
    }

    /** Encrypts all history with the passphrase on the phone and uploads it to your server. */
    void backupToServer(final char[] pass) {
        final String host = serverHost(), token = serverToken();
        String bad = DebugSink.check(host, token);
        if (bad != null) {
            toast(bad);
            return;
        }
        setBackupStatus("Backing up...");
        new Thread(new Runnable() {
            @Override public void run() {
                try {
                    java.io.ByteArrayOutputStream raw = new java.io.ByteArrayOutputStream();
                    java.io.Writer w = new java.io.OutputStreamWriter(raw, StandardCharsets.UTF_8);
                    store.writeBackup(w);
                    byte[] blob = BackupCodec.seal(raw.toByteArray(), pass);
                    ServerApi.Response r = ServerApi.request(host, token, "PUT", "/backup", blob);
                    setBackupStatus(r.code == 204 ? "Backed up " + (blob.length / 1024) + " KB (encrypted) at "
                            + when(System.currentTimeMillis()) : "Server refused the backup (HTTP " + r.code + ")");
                } catch (Exception e) {
                    setBackupStatus("Backup failed: " + e.getClass().getSimpleName());
                } finally {
                    java.util.Arrays.fill(pass, ' ');
                }
            }
        }).start();
    }

    /** Downloads the newest backup, decrypts it and merges it into the local history. */
    void restoreFromServer(final char[] pass) {
        final String host = serverHost(), token = serverToken();
        String bad = DebugSink.check(host, token);
        if (bad != null) {
            toast(bad);
            return;
        }
        setBackupStatus("Restoring...");
        new Thread(new Runnable() {
            @Override public void run() {
                try {
                    ServerApi.Response r = ServerApi.request(host, token, "GET", "/backup", null);
                    if (r.code == 404) {
                        setBackupStatus("No backup on the server yet");
                        return;
                    }
                    if (r.code != 200) {
                        setBackupStatus("Server refused the request (HTTP " + r.code + ")");
                        return;
                    }
                    byte[] plain;
                    try {
                        plain = BackupCodec.open(r.body, pass);
                    } catch (java.security.GeneralSecurityException e) {
                        setBackupStatus("Wrong passphrase, or the backup is damaged");
                        return;
                    }
                    long[] n = store.readBackup(new java.io.BufferedReader(new java.io.InputStreamReader(
                            new java.io.ByteArrayInputStream(plain), StandardCharsets.UTF_8)));
                    setBackupStatus("Restored " + n[0] + " heart rate samples, " + n[1] + " days, " + n[2]
                            + " sleep sessions");
                } catch (Exception e) {
                    setBackupStatus("Restore failed: " + e.getClass().getSimpleName());
                } finally {
                    java.util.Arrays.fill(pass, ' ');
                }
            }
        }).start();
    }

    void checkServerBackup() {
        final String host = serverHost(), token = serverToken();
        String bad = DebugSink.check(host, token);
        if (bad != null) {
            toast(bad);
            return;
        }
        setBackupStatus("Checking...");
        new Thread(new Runnable() {
            @Override public void run() {
                try {
                    ServerApi.Response r = ServerApi.request(host, token, "GET", "/backup/info", null);
                    if (r.code == 404) {
                        setBackupStatus("No backup on the server yet");
                    } else if (r.code == 200) {
                        String[] p = new String(r.body, StandardCharsets.UTF_8).trim().split(" ");
                        setBackupStatus("Newest backup: " + when(Long.parseLong(p[0]) * 1000L) + ", "
                                + (Long.parseLong(p[1]) / 1024) + " KB");
                    } else {
                        setBackupStatus("Server said HTTP " + r.code + " (check host and token)");
                    }
                } catch (Exception e) {
                    setBackupStatus("Could not reach the server: " + e.getClass().getSimpleName());
                }
            }
        }).start();
    }

    boolean rawOn() {
        return DebugSink.raw;
    }

    void setRaw(boolean on) {
        DebugSink.raw = on;
        prefs.edit().putBoolean("dbg_raw", on).apply();
    }

    boolean debugOn() {
        return DebugSink.enabled();
    }

    void forgetBand() {
        prefs.edit().remove("band_addr").remove("band_name").apply();
        syncText = "Saved band forgotten";
    }

    private static String when(long ts) {
        return new SimpleDateFormat("EEE d MMM HH:mm", Locale.getDefault()).format(new Date(ts));
    }

    // ---- permissions and scanning ----------------------------------------

    private String[] neededPermissions() {
        if (Build.VERSION.SDK_INT >= 31) {
            return new String[]{Manifest.permission.BLUETOOTH_SCAN, Manifest.permission.BLUETOOTH_CONNECT};
        }
        return new String[]{Manifest.permission.ACCESS_FINE_LOCATION};
    }

    private boolean hasPermissions() {
        for (String p : neededPermissions()) {
            if (checkSelfPermission(p) != PackageManager.PERMISSION_GRANTED) return false;
        }
        return true;
    }

    /** Common start for sync and live: permissions, Bluetooth on, a chosen band. */
    private void begin(int action) {
        if (mode != IDLE || scanning || band == null) return;
        pendingAction = action;
        if (!hasPermissions()) {
            requestPermissions(neededPermissions(), REQ_PERMS);
            return;
        }
        if (!adapter.isEnabled()) {
            toast("Turn Bluetooth on first");
            return;
        }
        String addr = prefs.getString("band_addr", "");
        if (addr.isEmpty()) {
            startScan();
        } else {
            go(action, addr);
        }
    }

    @Override public void onRequestPermissionsResult(int code, String[] perms, int[] results) {
        super.onRequestPermissionsResult(code, perms, results);
        if (code != REQ_PERMS) return;
        if (hasPermissions()) {
            begin(pendingAction);
        } else {
            toast("Bluetooth permission is needed to find the band");
        }
    }

    private void startScan() {
        scanning = true;
        syncText = "Scanning for 8 seconds";
        refreshAll();
        final Map<String, Found> found = new LinkedHashMap<String, Found>();
        band.scan(new BandLink.ScanListener() {
            @Override public void onFound(String name, String address, int rssi) {
                if (name == null || name.isEmpty()) return;
                Found f = found.get(address);
                if (f == null) {
                    f = new Found();
                    found.put(address, f);
                }
                f.name = name;
                f.address = address;
                f.rssi = rssi;
            }

            @Override public void onDone() {
                scanning = false;
                syncText = "Not synced yet";
                refreshAll();
                showDevicePicker(new ArrayList<Found>(found.values()));
            }
        }, 8000);
    }

    private void showDevicePicker(final List<Found> devices) {
        if (devices.isEmpty()) {
            new AlertDialog.Builder(this)
                    .setTitle("No devices found")
                    .setMessage("Check that the band is awake and not connected to another app. "
                            + "On Android 11 and below, Location must also be switched on for Bluetooth scanning.")
                    .setPositiveButton("OK", null)
                    .show();
            return;
        }
        Collections.sort(devices, new Comparator<Found>() {
            @Override public int compare(Found a, Found b) {
                return b.rssi - a.rssi;
            }
        });
        String[] labels = new String[devices.size()];
        for (int i = 0; i < labels.length; i++) {
            Found f = devices.get(i);
            labels[i] = f.name + "\n" + f.address + "   " + f.rssi + " dBm";
        }
        new AlertDialog.Builder(this)
                .setTitle("Choose your band")
                .setItems(labels, new android.content.DialogInterface.OnClickListener() {
                    @Override public void onClick(android.content.DialogInterface d, int which) {
                        Found f = devices.get(which);
                        prefs.edit().putString("band_addr", f.address).putString("band_name", f.name).apply();
                        go(pendingAction, f.address);
                    }
                })
                .setNegativeButton("Cancel", null)
                .show();
    }

    private void go(int action, String address) {
        if (action == LIVE) beginLive(address);
        else beginSync(address);
    }

    // ---- history sync -----------------------------------------------------

    void requestSync() {
        begin(SYNC);
    }

    private void beginSync(String address) {
        mode = SYNC;
        syncText = "Connecting to band";
        history = new HistorySync(band, store, new HistorySync.Callback() {
            @Override public void onProgress(String text) {
                syncText = text;
                refreshAll();
            }

            @Override public void onDone(String summary) {
                finishSync(summary);
            }
        });
        ui.postDelayed(connectTimeout, CONNECT_TIMEOUT_MS);
        refreshAll();
        band.connect(address, false);
    }

    private void finishSync(String text) {
        ui.removeCallbacks(connectTimeout);
        if (history != null) history.cancel();
        band.stop();
        mode = IDLE;
        prefs.edit().putLong("last_sync", System.currentTimeMillis()).apply();
        syncText = text;
        refreshAll();
    }

    // ---- live stream and gateway -----------------------------------------

    void toggleLive() {
        if (mode == LIVE) stopLive();
        else if (mode == IDLE) begin(LIVE);
        else toast("A sync is running; wait for it to finish");
    }

    private void beginLive(String address) {
        String host = relay.hostEdit.getText().toString().trim();
        String port = relay.portEdit.getText().toString().trim();
        String keyText = relay.keyEdit.getText().toString();
        boolean useGateway = !host.isEmpty();
        if ((useGateway || recorder != null) && keyText.isEmpty()) {
            toast("Enter a shared key; readings are signed with it");
            return;
        }
        if (useGateway) {
            String why = LanGuard.check(host);
            if (why == null) why = LanGuard.checkPort(port);
            if (why != null) {
                toast(why);
                return;
            }
        }
        prefs.edit().putString("host", host).putString("port", port).putString("key", keyText).apply();

        key = keyText.getBytes(StandardCharsets.UTF_8);
        byte[] rnd = new byte[4];
        new SecureRandom().nextBytes(rnd);
        session = WireFormat.hex(rnd);
        seq = 0;
        frames = 0;
        lastReadingMs = 0;
        lastStoredMs = 0;
        lastTempStoredMs = 0;
        wear = new WearDetector();

        if (useGateway) {
            gateway = new GatewayLink(host, Integer.parseInt(port), gatewayListener);
            gateway.start();
        } else {
            relay.gatewayView.setText("Gateway: not in use");
        }
        mode = LIVE;
        relay.connectBtn.setText("Stop live relay");
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        band.connect(address, true);
        select(3);
    }

    private void stopLive() {
        if (mode != LIVE) return;
        if (band != null) band.stop();
        if (gateway != null) {
            gateway.stop();
            gateway = null;
        }
        mode = IDLE;
        relay.connectBtn.setText("Start live relay");
        getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        relay.hrView.setText("-- bpm");
        relay.gatewayView.setText("Gateway: not in use");
        refreshAll();
    }

    void refreshRelay() {
        if (relay == null) return;
        String last;
        if (mode != LIVE) {
            last = "idle";
        } else if (lastReadingMs == 0) {
            last = "waiting for the first reading";
        } else {
            long ageMs = System.currentTimeMillis() - lastReadingMs;
            last = String.format(Locale.US, "last reading %.1f s ago", ageMs / 1000.0);
            if (ageMs > 3000) relay.hrView.setText("no signal");
        }
        relay.detailView.setText(last + "   frames: " + frames + (recorder != null ? "   recording" : ""));
    }

    private void emit(String kind, String a, String b, String c) {
        // nothing to send to, or no key to sign with: skip instead of failing
        if (key.length == 0 || (gateway == null && recorder == null)) return;
        String line = WireFormat.frame(key, session, ++seq, System.currentTimeMillis(), kind, a, b, c);
        frames++;
        if (gateway != null) gateway.send(line);
        if (recorder != null) recorder.write(line);
    }

    private final BandLink.Listener bandListener = new BandLink.Listener() {
        @Override public void onState(String state) {
            CrashLog.event("band: " + state);
            relay.bandView.setText("Band: " + state);
        }

        @Override public void onLink(boolean up) {
            if (mode == LIVE) emit(WireFormat.KIND_LINK, up ? "1" : "0", "0", "-");
        }

        @Override public void onReading(int heartRate, int steps, String temperature) {
            if (mode != LIVE) return;
            long now = System.currentTimeMillis();
            lastReadingMs = now;
            if (DebugSink.raw) CrashLog.event("reading hr=" + heartRate + " steps=" + steps + " temp=" + temperature);
            relay.hrView.setText(heartRate > 0 ? heartRate + " bpm" : "-- bpm");
            emit(WireFormat.KIND_READING, String.valueOf(heartRate), String.valueOf(steps), temperature);
            int c10 = WearDetector.TEMP_NONE;
            try {
                if (temperature != null && !temperature.equals("-")) c10 = Math.round(Float.parseFloat(temperature) * 10f);
            } catch (NumberFormatException ignored) {
            }
            wear.sample(now, heartRate, c10);
            String ws = wear.state == WearDetector.ON_WRIST ? "On wrist"
                    : wear.state == WearDetector.OFF_WRIST ? "OFF WRIST" : "Checking...";
            relay.detailView.setText(ws + "   steps " + steps + "   skin "
                    + (c10 == WearDetector.TEMP_NONE ? "--" : temperature + " °C"));
            if (c10 != WearDetector.TEMP_NONE && now - lastTempStoredMs >= 10_000) {
                lastTempStoredMs = now;
                store.putTemp(now, c10);
            }
            // keep a sample every 10 s in the local history so live use also shows up in charts
            if (heartRate >= Parsers.MIN_BPM && heartRate <= Parsers.MAX_BPM && now - lastStoredMs >= 10_000) {
                lastStoredMs = now;
                store.putHr(now, heartRate);
            }
        }

        @Override public void onReady() {
            CrashLog.event("ready, mode=" + mode);
            if (mode == LIVE) band.send(BleSDK.GetDeviceBatteryLevel());
            if (mode == SYNC && history != null && !history.isRunning()) {
                ui.removeCallbacks(connectTimeout);
                history.start();
            }
        }

        @Override public void onPacket(Map<String, Object> packet) {
            recordDeviceInfo(packet);
            CrashLog.event("packet type=" + packet.get("dataType") + " keys=" + packet.keySet());
            if (DebugSink.raw) {
                String m = String.valueOf(packet);
                CrashLog.event("parsed " + (m.length() > 1500 ? m.substring(0, 1500) + "..." : m));
            }
            if (mode == SYNC && history != null) history.onPacket(packet);
        }
    };

    /** Battery and firmware answers arrive as ordinary packets, in any mode. */
    private void recordDeviceInfo(Map<String, Object> packet) {
        Object type = packet.get("dataType");
        Object data = packet.get("dicData");
        if ("9".equals(type)) {
            int pct = Parsers.batteryLevel(data);
            if (pct >= 0) {
                store.putBattery(System.currentTimeMillis(), pct);
                if (mode != SYNC) refreshAll();
            }
        } else if ("11".equals(type)) {
            String fw = Parsers.firmware(data);
            if (fw != null) prefs.edit().putString("fw", fw).apply();
        }
    }

    private final GatewayLink.Listener gatewayListener = new GatewayLink.Listener() {
        @Override public void onGatewayState(final String state) {
            runOnUiThread(new Runnable() {
                @Override public void run() {
                    relay.gatewayView.setText("Gateway: " + state);
                }
            });
        }
    };

    // ---- recording and export --------------------------------------------

    void toggleRecording() {
        if (recorder != null) {
            stopRecording();
            return;
        }
        if (relay.keyEdit.getText().toString().isEmpty()) {
            toast("Enter a shared key first; recordings are signed with it");
            return;
        }
        Intent i = new Intent(Intent.ACTION_CREATE_DOCUMENT);
        i.addCategory(Intent.CATEGORY_OPENABLE);
        i.setType("text/plain");
        i.putExtra(Intent.EXTRA_TITLE, "session-"
                + new SimpleDateFormat("yyyyMMdd-HHmmss", Locale.US).format(new Date()) + ".qb1.txt");
        startActivityForResult(i, REQ_RECORD);
    }

    void exportCsv() {
        Intent i = new Intent(Intent.ACTION_CREATE_DOCUMENT);
        i.addCategory(Intent.CATEGORY_OPENABLE);
        i.setType("text/csv");
        i.putExtra(Intent.EXTRA_TITLE, "band-history-"
                + new SimpleDateFormat("yyyyMMdd", Locale.US).format(new Date()) + ".csv");
        startActivityForResult(i, REQ_EXPORT);
    }

    @Override protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (resultCode != RESULT_OK || data == null || data.getData() == null) return;
        final Uri uri = data.getData();
        if (requestCode == REQ_RECORD) {
            Recorder r = new Recorder();
            if (r.open(getContentResolver(), uri)) {
                recorder = r;
                if (key.length == 0) {
                    key = relay.keyEdit.getText().toString().getBytes(StandardCharsets.UTF_8);
                    if (session.isEmpty()) {
                        byte[] rnd = new byte[4];
                        new SecureRandom().nextBytes(rnd);
                        session = WireFormat.hex(rnd);
                    }
                }
                relay.recordBtn.setText("Stop recording");
            } else {
                toast("Could not open that file");
            }
        } else if (requestCode == REQ_EXPORT) {
            new Thread(new Runnable() {
                @Override public void run() {
                    String result;
                    try {
                        OutputStream out = getContentResolver().openOutputStream(uri);
                        if (out == null) throw new java.io.IOException("no stream");
                        try {
                            store.exportCsv(out);
                        } finally {
                            out.close();
                        }
                        result = "Exported";
                    } catch (Exception e) {
                        result = "Export failed";
                    }
                    final String msg = result;
                    runOnUiThread(new Runnable() {
                        @Override public void run() {
                            toast(msg);
                        }
                    });
                }
            }).start();
        }
    }

    private void stopRecording() {
        if (recorder != null) {
            recorder.close();
            recorder = null;
        }
        if (relay != null) relay.recordBtn.setText("Record to file...");
    }

    private void toast(String s) {
        Toast.makeText(this, s, Toast.LENGTH_LONG).show();
    }
}
