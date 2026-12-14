# Offwrist hub (QNX 8.0)

The hub runs on QNX 8.0 on a Raspberry Pi 4. It receives signed readings from the phone app, decides whether the band is on the wrist, and owns the alarm. It is a set of small supervised processes around a portable C11 core with no dependencies. The core and the processes also build and run on Linux, which is where the automated tests run.

## What is here

| File | Purpose |
|---|---|
| `src/band_packet.c` | Decodes the band's 25-byte real-time packet (steps, heart rate, skin temperature) |
| `src/wear_detector.c` | The decision logic: on wrist, off wrist, link lost. Pure functions; time is passed in |
| `src/qb1.c`, `src/sha256.c` | Parses and verifies the phone app's signed QB1 frames (HMAC-SHA256), refuses replays |
| `tools/replay.c` | Replays a capture through the detector and prints each event with its time |
| `tools/log_to_replay.py` | Converts the app's debug log into a replay file |
| `tests/test_core.c` | 44 checks: hash vectors, packet decode, signatures, detector rules, a real capture |
| `testdata/removal_excerpt.replay` | 4 minutes of a real capture around one band removal (**your own heart rate, steps and temperature**; remove it before publishing a repo if you prefer) |

## Build and test

```
make test                              # builds and runs the tests (gcc/clang)
make build/replay
./build/replay --raw testdata/removal_excerpt.replay
./build/replay --qb1 frames.qb1.txt --key demo-key
python3 -I tools/log_to_replay.py debug.log > session.replay     # from your own debug log
```

For QNX, `make pi` builds every process with `qcc -Vgcc_ntoaarch64le` into `build-pi/` (see Building below).

## What a real band does (measured)

From a 2.1 hour capture (2,278 packets) with one removal:

- Taking the band off does **not** zero the heart rate. It keeps repeating the last value (98 s in the test).
- Skin temperature drops from 36.2 to 32.4 °C within 1.5 s, then drifts to about 31.4 °C. It flickers back to ~36 °C for single readings while the band is off.
- A heart rate of 0 happens for minutes after connecting while the band is warm on the wrist. That means "not measuring", not "off wrist".
- The same heart rate value repeated for up to 18 s while the band was worn.
- Packets sometimes arrive in bursts after a Bluetooth stall, and gaps of up to a minute occur.

## The rule

Off wrist when temperature stays below 34.0 °C for 3 readings and at least 1.5 s. Backup: the same non-zero heart rate for 30 s. Back on wrist only when temperature is at least 35.0 °C for 5 readings and 5 s **and** the heart rate has changed since the alarm (the stale value stays frozen, so a changed value proves the sensor is live again). A silent link for 5 s is reported separately as "link lost", and time spent in a gap never counts toward a flatline.

## Results on the real capture

- One off-wrist alarm, at the real removal. No other alarms in 2.1 hours.
- The alarm fires 2.1 s after the first cold reading and 3.6 s after the last heart rate change. The last heart rate change is a lower bound on when the band came off, so this is the measured delay at most, from one removal by one person indoors.
- Cleared 95 s later, when the band was back on and the heart rate moved again.
- 16 "link lost" events (silences of 5 s or more) occurred in the 2.1 hours: Bluetooth or phone stalls. Keep the phone screen on during a demo.
- Replaying a first version of this detector on the same capture produced two false alarms after long stalls. That is why the gap rule exists, and there is a test that fails without it.

## Limits

- One removal, one person, one room. Thresholds come from that single event; a warm room or a band over a sleeve may need different values.
- The signature on QB1 frames proves the frame came from someone holding the key and was not altered. It does not encrypt, and it does not prove the numbers came from a real band.
- Four of the packet's fields (besides steps, heart rate, temperature) are not identified.

## Process layer (v0.4)

Four small programs plus a supervisor. They talk only through fixed-size messages (`include/qb_msg.h`).

```
phone --QB1 over TCP--> qb_input --reading/link--> qb_analyzer --status every 250 ms--> qb_alarm --> log, status file,
                         (checks HMAC,              (wear detector)       (heartbeat)      (fails loud)   QB_ALARM_CMD, screen
                          refuses forgeries)
qb_super starts all three and restarts any that die.     qbctl looks at and pokes the running system.
```

- **qb_input** only listens (it never opens an outgoing connection), accepts private-network peers only, refuses bad signatures and replayed sequence numbers, drops overlong lines. If the sender disconnects it tells the analyzer the link is down instead of letting silence look like "fine".
- **qb_analyzer** runs the wear detector. Its status message to the alarm doubles as a heartbeat.
- **qb_alarm** is the last stage. Levels: OK, WARN (signal lost, band state unknown), ALARM, WAITING (starting), OFF (disarmed). It alarms by itself if the analyzer goes silent for 1 s, if no data ever arrives, or if the band is off the wrist. An off-wrist alarm is only cleared by seeing the band back on the wrist, so a restarted analyzer that knows nothing cannot clear it.
- **qb_super** restarts a dead child within about 100 ms (backs off if it keeps dying at once) and logs how each one ended.
- **qbctl** `status | level | wait LEVEL | watch | screen | inject HR TEMP | link up|down | arm on|off | silence on|off`.
- **qb_latency** (monitor started with `QB_ALLOW_INJECT=1`) measures "band comes off" to "alarm is ALARM" through the real processes.

### Debugging

Every process logs one line per event in the same format: `<seconds.millis> LEVEL component event key=value ...`
(`QB_LOG_LEVEL=debug` adds every reading; `QB_LOG_FILE=path` also appends to a file). Values from outside are escaped, so nothing the network sends can fake a log line.
`qbctl status` shows both processes; `qbctl screen` is a full-screen colour status for a monitor; `qbctl watch` prints each alarm change.
`qbctl inject 73 32.1` sends a reading straight to the analyzer, which makes every state reachable without a band or phone.
`deploy/demo_without_band.sh` walks through on-wrist, taken off, back on.

### Tests

`make test` runs the pure-logic suites (core, alarm, analyzer, input, log, IPC, status page, screen drawing: about 270 checks) and `make e2e` starts the real processes, sends signed frames over TCP, and
kills things: hangs the analyzer (SIGSTOP), kills the analyzer, the alarm and the input, sends forged frames. About 2 minutes. Written test-first; two of the tests were
confirmed to fail when the code under test was deliberately broken.

### Building

- Host (tests): `make && make test && make e2e`
- Pi 4 (64-bit): from a shell with the QNX SDP environment loaded, `make pi` -> `build-pi/`
- QEMU on a PC: `make qemu` -> `build-qemu/`
- Native QNX message passing instead of sockets: `make pi-native-ipc` (see status below)

### Status: what has and has not run

**Run on QNX 8.0 on a Raspberry Pi 4** (Quick Start Target Image, built with `make pi`): all six processes under the supervisor, the live relay from the phone with a real band, band off -> ALARM -> band on -> OK, the crash demo (analyzer killed with `kill -9`, alarm held, supervisor restarted it in 52 ms), the hub screen on a 3.5" HDMI panel, the screen recorder, and `qb_latency`. Logs and `uname`/`pidin` output from those runs are in `pi_logs/`.

Measured on the Pi with two busy-loop processes loading the CPU (`qb_latency --trials 50 --interval 200 --load 2`): from the reading that completes the detection to the alarm changing, median 0.3 ms, worst 0.7 ms, 0 failed trials. The whole "first cold reading to ALARM" time is about 1.6 s, almost all of it the detector's deliberate 1.5 s confirmation. On video, from the band leaving the wrist to the red screen took about 6 s in one take, mostly the band's sensor cooling below 34 °C.

**Not run on QNX:** `src/ipc_qnx.c` (native message passing, `make pi-native-ipc`; the default POSIX-socket backend is what runs), real-time priorities (`QB_RT_PRIO`), sound from the Pi itself, and the QEMU build.

## Status page (v0.5)

`qb_http` serves a read-only page on port 8080 (`deploy/run.sh` starts it as a fourth supervised process).
Open `http://<the Pi's IP>:8080` in a browser on the same network: a big green / amber / red banner, heart
rate, skin temperature, band state and phone link. Tap "Enable alarm sound" once and the page beeps (and
vibrates a phone) while the alarm sounds, and also when it can no longer reach the monitor.
It asks the alarm and analyzer processes what they say and shows that; it cannot change anything, it only
accepts private-network peers, and if it dies the alarm is unaffected (the e2e test kills it to prove that).
The sound comes from the browser, not from the QNX box. Audio from the Pi itself would use `QB_ALARM_CMD`.

## The hub's own screen (v0.6)

`qb_display` draws the status full screen with QNX Screen (no toolkit): a banner coloured by the alarm
level that blinks while the alarm sounds, heart rate, skin temperature, band, phone link, and the last
three events, in large type that scales to the panel. `qb_display --ppm out.ppm --demo alarm --size 800x480`
renders one picture on any computer, which is how the look is checked. The drawing code (`display_core.c`)
is unit tested, and the Screen glue runs on the Pi with a 3.5" HDMI panel (QNX Screen reports 1920x1080 and the panel scales it).
`QB_DISPLAY_SWAP_RB=1` flips red and blue if a panel wants the other byte order.
Launch it from the Welcome screen with `deploy/band-display.desktop`.

## Crash demo

`sh deploy/demo_crash.sh [analyzer|alarm]` on the target: waits for the alarm (take the band off), kills the
chosen process with `kill -9`, checks the alarm never falls back to OK, and checks the supervisor restarted
the process. Prints PASS or FAIL with the evidence from the log.

## Where readings come from

Every reading carries a source tag. The signed phone link is source 1 and is always accepted. `qbctl inject` is source 2 (local test) and the analyzer refuses it unless the monitor was started with `QB_ALLOW_INJECT=1` (for example `QB_ALLOW_INJECT=1 sh run.sh 5555` before running `demo_without_band.sh`). Refusals are logged as `reading_refused`. If two feeds send readings within 2 s of each other the analyzer logs `mixed_sources`, so a stray test loop next to the phone shows up in the log instead of making the hub flip between values.

## Clearing an off-wrist alarm after a crash

An off-wrist alarm is latched. It clears only when the analyzer itself sees the band go from off-wrist back to on-wrist. If the analyzer is restarted while the alarm is up, the fresh analyzer has no memory of the band being off, so its first "on-wrist" verdict is not trusted (a phone repeating a stale heart rate could look like a worn band). The alarm stays up until the new analyzer sees the band off and then on again: take the band off for a few seconds and put it back on.

## Recording the hub screen

`qb_display --record FILE` draws the same screen as the panel into a file instead of onto the panel, so it can run next to the on-screen display. Frames are run-length encoded and a frame identical to the previous one is skipped, so a few minutes is a few tens of MB.

    ./qb_display --record ~/screen.qbrec --seconds 300      # on the Pi; Ctrl-C also stops it
    python3 tools/qbrec_to_video.py screen.qbrec screen.mp4 --index frames.csv   # on a PC with numpy and ffmpeg

The default size is 960x540, the same layout as the Pi's 1920x1080 Screen. Each frame carries the monitor's clock (the one in qb.log) and wall time, written to `frames.csv` by `--index`.
