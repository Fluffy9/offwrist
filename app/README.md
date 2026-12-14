# Band Relay: the Offwrist phone app

A private health app for the Jstyle 2208 band, and the relay that sends its readings to the Offwrist hub (see the top-level README). Paths below are relative to the repository root.

- **Today**: band battery and firmware, steps ring, latest heart rate, a heart-rate chart for the day, last sleep.
- **Trends**: steps per day and heart rate by day over 7 or 30 days. Tap a point to read it.
- **Sleep**: hours recorded per night and a raw strip per night.
- **Relay**: live heart rate, signed and sent to a gateway on your own network (the QNX monitor), and/or recorded to a file.
- **Data**: what is stored, CSV export, your server settings, encrypted backup and restore, debug log, forget the band, erase everything.

Charts show a shaded typical-adult range for comparison (resting heart rate 60-100 bpm, 7,000-10,000 steps, 7-9 hours of sleep). These are general reference ranges, not personal targets or medical advice; your own normal can differ, and the heart rate range is for rest, so activity will sit above it.

Battery is read from the band at each sync and when a live relay starts. The estimate of days left is a straight-line guess from the readings since the last charge and needs a few readings over at least 6 hours.

History is read from the band (steps, sleep, heart rate), saved in a database in the app's private storage, and drawn with small custom chart views (no charting library, so there is nothing extra to audit and no third-party code in the app).

## What the app shows (v0.3)

- Today: band battery, steps ring, heart rate, activity (distance, calories, active minutes), last sleep.
- Trends: steps, distance, calories, active minutes, daily heart rate, 7 or 30 days.
- Vitals: blood oxygen, skin temperature, HRV and stress, latest test.
- Relay: live heart rate, steps, skin temperature, on-wrist / off-wrist state.
- Shaded comparison bands are general adult references (resting HR 60-100, SpO2 95-100%, sleep 7-9 h,
  steps 7k-10k, active minutes 21+). Skin temperature, HRV, distance, calories and the band's blood
  pressure/vascular age estimates have no ideal range, so none is drawn.
- Unverified on a real band: the history commands for SpO2, HRV, temperature and static heart rate.
  Turn on raw debug logging and sync once; if a chart stays empty, the log shows what the band sent.

## Privacy design

- **No third-party libraries.** The only dependency is the band vendor's protocol jar (`app/libs/2208sdk17.0.jar`). No analytics, crash reporters, ad or cloud SDKs, and no AndroidX.
- **Vendor code was checked for network use.** The jar's 38 classes contain no references to `java.net`, HTTP or socket classes and no URLs. The vendor demo app's closed-source NeuroSky native library, PDF viewer and database layer are **not** included. (This was a string and dependency scan, not a full audit of the bytecode.)
- **Local network only, enforced in code.** The gateway address must be a literal private, loopback or link-local IPv4 address (`LanGuard.java`). Host names are refused, so there is no DNS lookup, and public addresses are refused. Android requires the `INTERNET` permission for any socket, so this rule is code, not an OS guarantee.
- **No storage permission.** Recordings are written through the system file picker.
- **Backups off, no location use.** Location permission is requested only on Android 11 and below, where the OS demands it for Bluetooth scanning.
- **History stays on the phone.** The database is in app-private storage, never uploaded. It is not encrypted by the app, so it relies on the phone's storage encryption and screen lock. "Erase" in the Data tab wipes it; the app never sends the band's delete command.
- **Signed readings.** Each frame carries an HMAC so the gateway can reject forged or replayed data. v1 does **not** encrypt, see `docs/WIRE_FORMAT.md`.

## Build

You need Android Studio (it bundles the JDK and Android SDK 34).

1. Get the band vendor's protocol jar (`2208sdk17.0.jar`, from the band maker's Android SDK) and put it in `app/libs/`. It is not in this repository because its licence has not been confirmed to allow redistribution.
2. Open the repository folder in Android Studio and let Gradle sync. It will offer to install Android SDK 34 if missing.
3. Plug in an Android phone with USB debugging on, and press Run. Or Build > Build APK(s).

`.gitignore` excludes `app/libs/*.jar`, so the jar stays local.

## Try it without QNX

On the PC, find its LAN IP (`ipconfig`), allow Python through the Windows firewall for private networks when asked, then (on Windows use `python` or `py -3` in place of `python3`):

```
python3 -I -u app/tools/gateway_stub.py --key demo-key --port 9000
```

On the phone (same Wi-Fi): enter the PC's IP, port `9000` and key `demo-key`, then "Start live relay" on the Relay tab and pick the band. Readings appear in the PC terminal. Take the band off: after 3 s without a valid heart rate the stub prints `[ALARM] NO SIGNAL`.

If the gateway runs in QEMU, forward a host port into the guest (QEMU `-nic user,hostfwd=tcp::9000-:9000`) and use the PC's LAN IP.

## Recording and replay

"Record to file..." saves the same frames the gateway receives. Check a recording with:

```
python3 -I app/tools/verify_frames.py --key demo-key session.qb1.txt
```

`python3 -I app/tools/verify_frames.py --key demo-key --make-sample sample.qb1.txt` writes a **synthetic** recording (clearly fake, 30 s at ~70 bpm then a made-up band-removed pattern) for developing the gateway without a band.

## Backup and restore

Data tab: set the host and token of your server, then "Back up now". You choose a passphrase; the history is compressed and encrypted on the phone (AES-256-GCM, key from the passphrase with PBKDF2-HMAC-SHA256, 200,000 rounds) before it is uploaded, so the server only holds ciphertext. The passphrase is never stored: forget it and the backup is unrecoverable. "Restore from server" downloads the newest backup, decrypts it and merges it into the phone (rows with the same timestamp are replaced; nothing is deleted).

The server keeps the newest 10 backups in `logs/backups/` next to the compose file (`KEEP_BACKUPS` changes that). The same host and token are used for the debug log. Battery history is not part of the backup.

## Debug log (optional, off by default)

For remote debugging, the Data tab can send app events and crash traces to a server you run, over HTTPS with a bearer token. By default it never sends readings, steps, sleep or any history. Status messages such as "band: connected" and packet type names are what travel.

Server (the machine running Traefik and Docker):

```
cd app/tools/debug_receiver
echo "DEBUG_TOKEN=$(openssl rand -hex 24)" > .env      # keep this value, you type it into the app
docker compose up -d --build
```

It is set up for Traefik: edit the lines marked CHANGE in `docker-compose.yml` (network name, HTTPS entrypoint, cert resolver) and point `your own host name (for example health.example.com)` at your Traefik host. Logs print with `docker compose logs -f receiver` and are kept in `logs/debug.log`. The receiver speaks plain HTTP on port 8080 inside the Docker network; Traefik provides the HTTPS.

With the extra "Raw band data" switch on (off by default, shown in amber), the log also carries raw band packets as hex, parsed history records and live readings. That is health data going to your server; keep it off when you are not debugging.

In the app: Data tab, Debug log, enter `your own host name (for example health.example.com)` and the token, turn it on. A crash is sent on the way down, and any crash report saved earlier is still shown on next launch.

## Tests

`app/tools/SelfTest.java` (HMAC vector, frame format, LAN rules) and `app/tools/ParsersTest.java` (date formats, history record parsing, chart bucketing, battery), `app/tools/BackupTest.java` (encrypt, decrypt, wrong passphrase, tampering) run on any JDK without Android:

```
javac -d out -sourcepath app/src/main/java app/tools/ParsersTest.java
java -cp out app.bandrelay.ParsersTest
```
 The Python tools and Java frame builder were cross-checked against each other.

## QNX side

`hub/` holds the QNX side: the monitor processes, the band-off detector, the signed-frame verifier and their tests. See `hub/README.md`. `app/tools/gateway_stub.py` uses the same temperature-based band-off rule.

## Status and limits

- **Tested on one phone and one band.** The live relay to the hub was used with a real band on a Galaxy Z Flip 6 for the demo. History sync, charts and the encrypted backup have had less real-world use.
- **Sync reads what the band stores**: daily steps, sleep, and heart rate. If the band returns a different record shape than the vendor demo suggests, a sync shows zero rows added and a note instead of crashing.
- **Sleep stages are not labelled.** The band's per-minute sleep codes are not documented in the files this app was built from. Durations are the time recorded, and the strip is a raw view. Ask the manufacturer for the code table to add stage colours.
- **Not included yet**: blood oxygen and temperature history, HRV, workouts.
- Measured on one band: when it is taken off, the heart rate stays frozen at its last value while skin temperature drops by about 4 °C. The live relay forwards whatever the band sends; the gateway decides what it means (see `hub/README.md`).
- Live relay is foreground only: the screen stays on while it runs and Android may stop it if you leave the app. History sync does not need that.
- Minimum Android version is now 8.0 (the backup encryption uses PBKDF2-SHA256).
- Heart rate history from the band depends on its own auto-measurement settings, which this app does not change.
- The shared key is kept in app-private storage, not the hardware keystore.
- The band's own Bluetooth link is not authenticated by this app; anything that can reach the band's radio may be able to connect to it.
- This is not a medical device; do not use it for medical decisions.
