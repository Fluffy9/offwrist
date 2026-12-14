package app.bandrelay;

import android.annotation.SuppressLint;
import android.bluetooth.BluetoothAdapter;
import android.bluetooth.BluetoothDevice;
import android.bluetooth.BluetoothGatt;
import android.bluetooth.BluetoothGattCallback;
import android.bluetooth.BluetoothGattCharacteristic;
import android.bluetooth.BluetoothGattDescriptor;
import android.bluetooth.BluetoothGattService;
import android.bluetooth.BluetoothProfile;
import android.bluetooth.BluetoothStatusCodes;
import android.bluetooth.le.BluetoothLeScanner;
import android.bluetooth.le.ScanCallback;
import android.bluetooth.le.ScanResult;
import android.content.Context;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;

import com.jstyle.blesdk2208.Util.BleSDK;
import com.jstyle.blesdk2208.callback.DataListener2025;
import com.jstyle.blesdk2208.constant.BleConst;
import com.jstyle.blesdk2208.constant.DeviceKey;

import java.util.LinkedList;
import java.util.Map;
import java.util.Queue;
import java.util.UUID;

/**
 * Talks to the band over BLE using the vendor protocol jar for command
 * building and packet parsing. Everything here runs on, or is posted to, the
 * main thread. Permissions are checked by the Activity before use.
 *
 * GATT layout (from the vendor demo): service FFF0, commands are written to
 * FFF6, data arrives as notifications on FFF7.
 */
@SuppressLint("MissingPermission")
final class BandLink {
    interface Listener {
        void onState(String state);
        void onLink(boolean up);
        /** heartRate / steps are -1 when the band did not report them. */
        void onReading(int heartRate, int steps, String temperature);
        /** The band link is up and notifications are on; commands may be sent now. */
        void onReady();
        /** Every other parsed packet (history records and so on), as the vendor jar returns it. */
        void onPacket(Map<String, Object> packet);
    }

    interface ScanListener {
        void onFound(String name, String address, int rssi);
        void onDone();
    }

    private static final UUID SERVICE = UUID.fromString("0000fff0-0000-1000-8000-00805f9b34fb");
    private static final UUID WRITE_CHAR = UUID.fromString("0000fff6-0000-1000-8000-00805f9b34fb");
    private static final UUID NOTIFY_CHAR = UUID.fromString("0000fff7-0000-1000-8000-00805f9b34fb");
    private static final UUID CCCD = UUID.fromString("00002902-0000-1000-8000-00805f9b34fb");
    private static final long RECONNECT_DELAY_MS = 2000;

    private final Context context;
    private final BluetoothAdapter adapter;
    private final Listener listener;
    private final Handler main = new Handler(Looper.getMainLooper());

    private BluetoothGatt gatt;
    private BluetoothGattCharacteristic writeChar;
    private String address;
    private boolean wantConnected;
    private boolean live;
    private boolean writing;
    private final Queue<byte[]> writes = new LinkedList<>();

    private final Runnable reconnect = new Runnable() {
        @Override public void run() {
            if (wantConnected) openGatt();
        }
    };

    BandLink(Context context, BluetoothAdapter adapter, Listener listener) {
        this.context = context;
        this.adapter = adapter;
        this.listener = listener;
    }

    // ---- scanning ---------------------------------------------------------

    void scan(final ScanListener sl, long durationMs) {
        final BluetoothLeScanner scanner = adapter.getBluetoothLeScanner();
        if (scanner == null) {
            sl.onDone();
            return;
        }
        final ScanCallback cb = new ScanCallback() {
            @Override public void onScanResult(int callbackType, ScanResult result) {
                final BluetoothDevice d = result.getDevice();
                String n = result.getScanRecord() != null ? result.getScanRecord().getDeviceName() : null;
                if (n == null) n = d.getName();
                final String name = n;
                final String addr = d.getAddress();
                final int rssi = result.getRssi();
                main.post(new Runnable() {
                    @Override public void run() {
                        sl.onFound(name, addr, rssi);
                    }
                });
            }
        };
        try {
            scanner.startScan(cb);
        } catch (Exception e) {
            sl.onDone();
            return;
        }
        main.postDelayed(new Runnable() {
            @Override public void run() {
                try {
                    scanner.stopScan(cb);
                } catch (Exception ignored) {
                }
                sl.onDone();
            }
        }, durationMs);
    }

    // ---- connection -------------------------------------------------------

    /** @param startLive true to switch on the real-time stream once connected (history sync passes false). */
    void connect(String addr, boolean startLive) {
        live = startLive;
        wantConnected = true;
        address = addr;
        openGatt();
    }

    /** Stops the live stream on the band, then disconnects. */
    void stop() {
        wantConnected = false;
        main.removeCallbacks(reconnect);
        if (gatt != null && writeChar != null && live) {
            enqueue(BleSDK.RealTimeStep(false, false));
        }
        main.postDelayed(new Runnable() {
            @Override public void run() {
                if (!wantConnected) closeGatt();
            }
        }, 400);
    }

    private void openGatt() {
        closeGatt();
        listener.onState("connecting to band");
        try {
            BluetoothDevice d = adapter.getRemoteDevice(address);
            gatt = d.connectGatt(context, false, callback, BluetoothDevice.TRANSPORT_LE);
        } catch (Exception e) {
            listener.onState("connect failed: " + e.getMessage());
            scheduleReconnect();
        }
    }

    private void closeGatt() {
        writing = false;
        writes.clear();
        writeChar = null;
        if (gatt != null) {
            try {
                gatt.disconnect();
                gatt.close();
            } catch (Exception ignored) {
            }
            gatt = null;
        }
    }

    private void scheduleReconnect() {
        if (!wantConnected) return;
        main.removeCallbacks(reconnect);
        main.postDelayed(reconnect, RECONNECT_DELAY_MS);
    }

    private final BluetoothGattCallback callback = new BluetoothGattCallback() {
        @Override public void onConnectionStateChange(final BluetoothGatt g, final int status, final int newState) {
            main.post(new Runnable() {
                @Override public void run() {
                    if (g != gatt) return; // stale callback from a closed connection
                    if (newState == BluetoothProfile.STATE_CONNECTED && status == BluetoothGatt.GATT_SUCCESS) {
                        listener.onState("connected, discovering services");
                        g.discoverServices();
                    } else {
                        closeGatt();
                        listener.onLink(false);
                        if (wantConnected) {
                            listener.onState("band link lost (status " + status + "), retrying");
                            scheduleReconnect();
                        } else {
                            listener.onState("disconnected");
                        }
                    }
                }
            });
        }

        @Override public void onServicesDiscovered(final BluetoothGatt g, final int status) {
            main.post(new Runnable() {
                @Override public void run() {
                    if (g != gatt) return;
                    enableNotifications(g, status);
                }
            });
        }

        @Override public void onDescriptorWrite(final BluetoothGatt g, BluetoothGattDescriptor d, final int status) {
            main.post(new Runnable() {
                @Override public void run() {
                    if (g != gatt) return;
                    if (status != BluetoothGatt.GATT_SUCCESS) {
                        listener.onState("could not enable notifications (status " + status + ")");
                        return;
                    }
                    listener.onLink(true);
                    listener.onState(live ? "streaming" : "connected");
                    enqueue(BleSDK.disableAncs());
                    if (live) enqueue(BleSDK.RealTimeStep(true, true));
                    listener.onReady();
                }
            });
        }

        @Override public void onCharacteristicWrite(final BluetoothGatt g, BluetoothGattCharacteristic c, int status) {
            main.post(new Runnable() {
                @Override public void run() {
                    if (g != gatt) return;
                    writing = false;
                    writeNext();
                }
            });
        }

        /** Android 13+ delivers the value directly. */
        @Override public void onCharacteristicChanged(BluetoothGatt g, BluetoothGattCharacteristic c, final byte[] value) {
            deliver(g, value);
        }

        /** Android 12 and below. */
        @SuppressWarnings("deprecation")
        @Override public void onCharacteristicChanged(BluetoothGatt g, BluetoothGattCharacteristic c) {
            deliver(g, c.getValue());
        }
    };

    private void deliver(final BluetoothGatt g, final byte[] value) {
        if (value == null) return;
        final byte[] copy = value.clone();
        main.post(new Runnable() {
            @Override public void run() {
                if (g == gatt) parse(copy);
            }
        });
    }

    @SuppressWarnings("deprecation")
    private void enableNotifications(BluetoothGatt g, int status) {
        if (status != BluetoothGatt.GATT_SUCCESS) {
            listener.onState("service discovery failed (status " + status + ")");
            return;
        }
        BluetoothGattService svc = g.getService(SERVICE);
        if (svc == null) {
            listener.onState("this device does not have the band service (FFF0)");
            return;
        }
        writeChar = svc.getCharacteristic(WRITE_CHAR);
        BluetoothGattCharacteristic notify = svc.getCharacteristic(NOTIFY_CHAR);
        if (writeChar == null || notify == null) {
            listener.onState("band characteristics FFF6/FFF7 not found");
            return;
        }
        g.setCharacteristicNotification(notify, true);
        BluetoothGattDescriptor d = notify.getDescriptor(CCCD);
        if (d == null) {
            listener.onState("notification descriptor missing");
            return;
        }
        if (Build.VERSION.SDK_INT >= 33) {
            g.writeDescriptor(d, BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE);
        } else {
            d.setValue(BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE);
            g.writeDescriptor(d);
        }
    }

    // ---- commands ---------------------------------------------------------

    /** Sends a command built by the vendor jar. */
    void send(byte[] command) {
        enqueue(command);
    }

    private void enqueue(byte[] command) {
        if (command == null) return;
        writes.offer(command);
        if (!writing) writeNext();
    }

    @SuppressWarnings("deprecation")
    private void writeNext() {
        if (writing || gatt == null || writeChar == null) return;
        byte[] next = writes.poll();
        if (next == null) return;
        boolean started;
        if (Build.VERSION.SDK_INT >= 33) {
            int type = (writeChar.getProperties() & BluetoothGattCharacteristic.PROPERTY_WRITE) != 0
                    ? BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT
                    : BluetoothGattCharacteristic.WRITE_TYPE_NO_RESPONSE;
            started = gatt.writeCharacteristic(writeChar, next, type) == BluetoothStatusCodes.SUCCESS;
        } else {
            writeChar.setValue(next);
            started = gatt.writeCharacteristic(writeChar);
        }
        if (started) {
            writing = true;
        } else {
            writeNext(); // skip this command and try the next one
        }
    }

    // ---- parsing ----------------------------------------------------------

    private final DataListener2025 parser = new DataListener2025() {
        @Override public void dataCallback(Map<String, Object> maps) {
            onParsed(maps);
        }

        @Override public void dataCallback(byte[] data) {
            // raw callbacks are not used
        }
    };

    private void parse(byte[] value) {
        if (DebugSink.raw) CrashLog.event("rx " + WireFormat.hex(value));
        try {
            BleSDK.DataParsingWithData(value, parser);
        } catch (Throwable t) {
            listener.onState("could not parse a packet");
        }
    }

    private void onParsed(Map<String, Object> maps) {
        if (maps == null) return;
        Object type = maps.get(DeviceKey.DataType);
        if (!BleConst.RealTimeStep.equals(type)) {
            listener.onPacket(maps);
            return;
        }
        Object data = maps.get(DeviceKey.Data);
        if (!(data instanceof Map)) return;
        Map<?, ?> m = (Map<?, ?>) data;
        int hr = toInt(m.get(DeviceKey.HeartRate));
        int steps = toInt(m.get(DeviceKey.Step));
        Object t = m.get(DeviceKey.TempData);
        listener.onReading(hr, steps, t == null ? "-" : String.valueOf(t));
    }

    private static int toInt(Object o) {
        if (o == null) return -1;
        try {
            return (int) Math.round(Double.parseDouble(String.valueOf(o).trim()));
        } catch (NumberFormatException e) {
            return -1;
        }
    }
}
