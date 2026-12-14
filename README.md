# Offwrist

A privacy-first wearable monitor whose alarm lives on a **QNX 8.0 hub** (Raspberry Pi 4), not in a cloud app.

The question every wearable monitor has to answer is: what happens when the band comes off? Offwrist's answer is a loud alarm on a device in the room, never a quiet failure. The band's readings go from a phone app to the hub over the local network, signed and nowhere else. The hub decides whether the band is on the wrist and owns the alarm, and the alarm keeps sounding even if the process that raised it crashes.

Built for the QNX Global Hackathon 2026 (category: Robotics & Medical). **Demo video:** _link coming_

## How it fits together

```mermaid
flowchart LR
    band[Jstyle 2208 band] -- Bluetooth --> app["Band Relay<br/>(Android app)"]
    app -- "signed readings (HMAC-SHA256)<br/>TCP, private network only" --> input
    subgraph hub["Offwrist hub: QNX 8.0 on Raspberry Pi 4"]
        input[qb_input] --> analyzer[qb_analyzer]
        analyzer -- "status every 250 ms<br/>(doubles as heartbeat)" --> alarm[qb_alarm]
        alarm --> display["qb_display<br/>(hub screen)"]
        alarm --> http["qb_http<br/>(read-only status page)"]
        super[qb_super] -. starts and restarts .-> input & analyzer & alarm & http
    end
```

- **qb_input** only listens, accepts private-network peers only, checks every frame's HMAC and refuses replays.
- **qb_analyzer** runs the band-off detector: off the wrist when skin temperature stays below 34 °C for 3 readings over at least 1.5 s. Back on needs warmth *and* a heart rate that is actually changing, because a band lying on a table keeps repeating its last heart rate.
- **qb_alarm** fails loud: it raises the alarm if the band is off, if the analyzer goes silent for 1 s, or if data never arrives. An off-wrist alarm is latched: only a running analyzer that sees the band go off and then back on can clear it, so a restarted analyzer cannot clear it by guessing.
- **qb_super** restarts any process that dies. **qb_display** draws the hub screen with QNX Screen. **qb_http** serves a read-only page for a caregiver's phone on the same network.

## What was shown working on QNX

All on QNX 8.0 on a Raspberry Pi 4, with a real band and phone (logs in [`hub/pi_logs/`](hub/pi_logs)):

| | Result |
|---|---|
| Band off to ALARM | On video, about 6 s from the band leaving the wrist to the red screen (one take). Most of that is the band's skin-temperature sensor cooling, plus the deliberate 1.5 s confirmation. |
| Time the hub itself adds | Median 0.3 ms, worst 0.7 ms over 50 trials with two busy-loop processes loading the CPU (`qb_latency`). |
| Analyzer killed with `kill -9` during an alarm | Alarm never stopped; supervisor restarted the analyzer in 52 ms; the new analyzer re-confirmed "off wrist" within 3 s. Seen in two separate takes. |
| Band back on | Alarm cleared only once the band was warm and the heart rate changed again. |

```
$ uname -a
QNX qnxpi 8.0.0 2026/06/05-16:21:14EDT RaspberryPi4B aarch64le
```

## Privacy

- No accounts, no cloud, no analytics or crash-reporting SDKs. Readings go from the phone to the hub on your own network and stop there.
- The phone app only relays to private network addresses, and the hub only accepts private-network peers. Every reading is signed with a shared key (HMAC-SHA256) and replays are refused, so nothing else on the network can inject or alter readings.
- Only heart rate, skin temperature and steps are relayed.
- The app's optional debug log and encrypted backup go to a server you run yourself. Both are off by default and have no default server.

## Repository

| Folder | What |
|---|---|
| [`hub/`](hub) | The QNX hub: C11, no dependencies. Processes in `apps/`, pure logic in `src/`, tests in `tests/`, Pi scripts in `deploy/`. See [`hub/README.md`](hub/README.md). |
| [`app/`](app) | Band Relay, the Android app (Java, no third-party libraries). See [`app/README.md`](app/README.md). |
| [`docs/`](docs) | Pi setup ([`PI_SETUP.md`](docs/PI_SETUP.md)) and the signed frame format ([`WIRE_FORMAT.md`](docs/WIRE_FORMAT.md)). |

Inside the hub, `qb_` names the hub's processes.

## Build and run

**Hub tests on Linux** (what CI runs):

```
cd hub
make && make test && make e2e
```

`make e2e` starts the real processes, sends signed frames over TCP, and crashes and hangs processes on purpose.

**Hub on the Pi.** QNX SDP 8.0, target Raspberry Pi 4 (aarch64le) with the QNX 8.0 Quick Start Target Image, toolchain `qcc -Vgcc_ntoaarch64le`:

```
source ~/qnx800/qnxsdp-env.sh        # qnxsdp-env.bat on Windows
cd hub && make pi                    # -> build-pi/
```

Copy `build-pi/*` and `deploy/*.sh` into one folder on the Pi, put the shared key in `key.txt` there, and run `sh run.sh 5555`. Then `sh demo_record.sh` walks through a full demo take. Step by step, including getting the Pi onto a phone hotspot: [`docs/PI_SETUP.md`](docs/PI_SETUP.md).

**Phone app:** open the repository in Android Studio. It needs the band vendor's protocol jar in `app/libs/`, which is not included here. See [`app/README.md`](app/README.md).

### Where the QNX-specific parts are

- `hub/Makefile`: the `pi`, `qemu` and `pi-native-ipc` targets (`qcc`, `-lsocket`, `-lscreen`).
- `hub/apps/qb_display.c`: drawing on the panel with QNX Screen (`QB_HAVE_SCREEN`).
- `hub/apps/qb_super.c`: process supervision, including resetting an inherited ignored `SIGCHLD`, found on QNX.
- `hub/src/ipc_qnx.c`: native QNX message passing. Written but not yet run; the build that runs uses the POSIX-socket backend in `ipc_posix.c`.
- `hub/deploy/band-display.desktop`: launcher entry for the Quick Start image's Welcome screen.

## Limits

- A prototype, not a medical device. Do not use it for medical decisions.
- The band-off thresholds come from one person and one band. A warm room or a band worn over a sleeve may need different values.
- The Pi makes no sound yet. The alarm shows on the hub screen, and the status page can beep on a phone. Pi audio would go through `QB_ALARM_CMD`.
- The signature proves a reading came from a phone holding the key and wasn't altered. It does not encrypt the readings on the local network.
- Native QNX message passing (`ipc_qnx.c`) and real-time priorities have not been run on the Pi.
