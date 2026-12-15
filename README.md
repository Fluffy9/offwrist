# Offwrist

Offwrist is a wearable health monitor where the alarm runs on a small hub at home, a Raspberry Pi 4 on QNX 8.0, instead of in a phone or cloud app. If the band comes off your wrist, the hub raises an alarm. If part of the hub's software crashes, the alarm keeps going.

Built for the QNX Global Hackathon 2026, category Robotics & Medical.

[![Offwrist demo video](https://img.youtube.com/vi/12c7gh8UHnU/maxresdefault.jpg)](https://youtu.be/12c7gh8UHnU)

**Demo video (under 3 minutes): https://youtu.be/12c7gh8UHnU**

## The problem

A wearable monitor only helps while it is being worn. If the band comes off, or the software watching it stops working, the readings stop. Often nobody notices, because "no alerts" looks the same as "everything is fine".

Offwrist treats both as alarms:

- The band coming off is detected and raises an alarm on the hub.
- If the part of the system that decides "band off" crashes or hangs, the hub still raises an alarm. It does not go quiet.

## Why QNX

- **Process isolation.** Each part of the hub is a separate process with its own memory, the same way QNX itself runs drivers and services. A crash in one part cannot take the alarm down with it. In the demo, the band-off detector is killed with `kill -9` while the alarm is going. The alarm keeps going and the detector is back up in 52 ms.
- **Latency under load.** With two processes keeping the CPU busy, the hub added at most 0.7 ms (usually 0.3 ms) between the deciding reading arriving and the alarm changing. That measurement used normal priority and POSIX sockets. `QB_RT_PRIO` is written and has not been tested on the Pi.
- **A path to a real product.** The same QNX 8.0 kernel ships as QNX OS for Safety, which is certified for medical device software (IEC 62304 Class C). A real version of this device could move to that without rewriting the design.

## What's in the demo video

| Time | What you see |
|---|---|
| 0:00 | What the project is |
| 0:20 | The question it answers, and why QNX |
| 0:41 | The phone app and how the parts connect |
| 0:56 | Band goes on, heart rate appears on the phone, hub screen goes from WAITING to OK |
| 1:25 | Band comes off and the hub shows ALARM. Band goes back on and it returns to OK |
| 1:55 | Recorded hub screen: the band is warm again but the alarm holds until the heart rate is live |
| 2:02 | Crash test: the band-off detector is killed during an alarm. The real hub log lines appear on screen at the moment they happened |
| 2:36 | Measurements, privacy, and `uname` / process list from the Pi |

## How it works

```mermaid
flowchart LR
    band[Jstyle 2208 band] -- Bluetooth --> app["Band Relay<br/>(Android app)"]
    app -- "signed readings over TCP<br/>local network only" --> input
    subgraph hub["Hub: QNX 8.0 on Raspberry Pi 4"]
        input[qb_input] --> analyzer[qb_analyzer]
        analyzer -- "status every 250 ms<br/>(also the heartbeat)" --> alarm[qb_alarm]
        alarm --> display["qb_display<br/>(hub screen)"]
        alarm --> http["qb_http<br/>(status page)"]
        super[qb_super] -. starts and restarts .-> input & analyzer & alarm & http
    end
```

1. The band measures heart rate, skin temperature and steps, and sends them to the phone over Bluetooth.
2. The phone app (Band Relay) signs each reading with a shared key and sends it to the hub over the local network.
3. On the hub, each job is its own process:

| Process | Job |
|---|---|
| `qb_input` | Listens for the phone. Only accepts connections from local network addresses, checks each reading's signature, rejects replayed readings and anything malformed. If the phone disconnects, it tells the analyzer instead of going silent. |
| `qb_analyzer` | Decides whether the band is on the wrist, off the wrist, or unknown. Sends its status to the alarm 4 times a second. That status is also its heartbeat. |
| `qb_alarm` | Owns the alarm level. Raises the alarm when the band is off, and also when the analyzer goes silent. |
| `qb_super` | Starts input, analyzer, alarm and the status page, and restarts any of those that die. Logs how each one ended. |
| `qb_display` | Draws the status full screen on the Pi's display using QNX Screen. Read-only. Started separately, not by `qb_super`. |
| `qb_http` | A read-only web page for a carer's phone on the same network. It can beep and vibrate the phone while the alarm is on. |

The processes only talk through small fixed-size messages (`hub/include/qb_msg.h`), so they cannot corrupt each other's memory, and any one of them can be killed and restarted on its own.

## How it decides the band is off

These rules come from recording what the real band does when it is taken off. The skin temperature drops by about 4 °C, and the heart rate freezes and keeps repeating its last value.

- **Off the wrist:** skin temperature below 34.0 °C for at least 3 readings in a row, spanning at least 1.5 s. Requiring several readings stops one bad reading from setting off the alarm.
- **Backup rule:** if the heart rate stays exactly the same for 30 s, the band is treated as off even if the temperature hasn't dropped.
- **Back on the wrist:** temperature at 35.0 °C or above for 5 readings over 5 s, and the heart rate has changed since the band came off. Warmth alone isn't enough, because a band lying in a warm hand or on a warm surface keeps repeating its old heart rate. You can see this at 1:55 in the video.
- **Phone link lost:** no readings for 5 s. This is reported as its own state, so silence is never mistaken for "fine".

## What the alarm does

| Level | When |
|---|---|
| WAITING | Starting up, or the analyzer doesn't know yet whether the band is on |
| OK | Band on the wrist and everything is reporting |
| WARN | The phone link is lost (no readings for 5 s). Can be set to become an ALARM after a delay with `QB_LINK_ESCALATE_MS` |
| ALARM | Band off the wrist, the analyzer silent for over 1 s, or no data at all after startup |
| OFF | Disarmed on purpose |

An off-wrist alarm is **latched**. It only clears when a running analyzer sees the band go from off to back on. If the analyzer crashes and restarts during an alarm, the new one has no memory of the band coming off, so its first "looks fine" is not trusted. This showed up on the real Pi: the phone kept sending the last heart rate while the band was off, which a freshly started analyzer could mistake for a worn band.

## Results from the Pi

All measured on QNX 8.0 on a Raspberry Pi 4, with the real band and phone.

| What | Result |
|---|---|
| Analyzer killed with `kill -9` during an alarm | Alarm kept going the whole time. Supervisor restarted the analyzer in 52 ms. The new analyzer confirmed "off wrist" again within 3 s. Done in two separate takes, with the same result. |
| Time the hub adds | Worst 0.7 ms, usually 0.3 ms, over 50 runs with two busy-loop processes keeping the CPU loaded (`qb_latency --trials 50 --interval 200 --load 2`). No failed runs. |
| Band off to red alarm, end to end | About 6 s in the video. Most of that is the band's temperature sensor cooling below 34 °C, plus the 1.5 s confirmation. The hub's part is under 1 ms. |

The logs and output from these runs are in [`hub/pi_logs/`](hub/pi_logs):

- `crash_session.txt`: the crash test log, status and process list
- `qb.log`, `qb-super.out`: full monitor and supervisor logs
- `qnx_proof_uname_pidin.txt` and `qnx_proof_screenshot.png`: `uname -a` and `pidin` from the Pi

```
$ uname -a
QNX qnxpi 8.0.0 2026/06/05-16:21:14EDT RaspberryPi4B aarch64le
```

## Privacy and security

- No cloud, no accounts, no analytics or crash-reporting libraries. Readings go from the phone to the hub on your own network and stop there.
- The phone app only sends to private network addresses (for example `192.168.x.x` or `10.x.x.x`), and the hub only accepts connections from them.
- Every reading is signed with HMAC-SHA256 using a key shared between the phone and the hub. The hub rejects readings with a bad signature and readings it has already seen, so nothing else on the network can fake or replay readings.
- Only heart rate, skin temperature and steps are sent.
- `qb_input` only listens. It never opens an outgoing connection.
- The status page and hub screen are read-only. They cannot change anything on the hub.
- Log lines escape anything that came from the network, so a reading cannot forge a log entry.
- The phone app has an optional debug log and an encrypted backup that go to a server you run yourself. Both are off by default and have no default server.

Readings are signed but not encrypted on the local network, and the shared key lives in the app's private storage rather than the phone's hardware keystore.

## Repository layout

| Folder | What's in it |
|---|---|
| [`hub/`](hub) | The QNX hub, in C11 with no dependencies. `apps/` has the processes, `src/` the logic they share, `tests/` the tests, `deploy/` the scripts for the Pi, `tools/` replay and video tools. More detail in [`hub/README.md`](hub/README.md). |
| [`app/`](app) | Band Relay, the Android app (Java). It uses no third-party libraries apart from the band manufacturer's SDK, which is not open source and is not included. See [`app/README.md`](app/README.md). |
| [`docs/`](docs) | [`PI_SETUP.md`](docs/PI_SETUP.md) for getting QNX onto the Pi and onto a phone hotspot, and [`WIRE_FORMAT.md`](docs/WIRE_FORMAT.md) for the signed reading format. |

## Building and running

### Hub tests on Linux

```
cd hub
make            # build everything for the host
make test       # unit tests, about 270 checks
make e2e        # end-to-end tests, about 2 minutes
```

`make e2e` starts the real processes, sends signed readings over TCP, and then breaks things on purpose: it hangs the analyzer, kills each process, sends readings with bad signatures, and checks that the alarm reacts correctly every time. Rejecting replayed readings is covered by the unit tests. `.github/workflows/ci.yml` runs the same tests on every push.

### Hub on QNX

- **QNX version:** QNX SDP 8.0
- **Target:** Raspberry Pi 4 (aarch64le), using the QNX 8.0 Quick Start Target Image for Raspberry Pi 4
- **Toolchain:** `qcc -Vgcc_ntoaarch64le`

```
source ~/qnx800/qnxsdp-env.sh       # or qnxsdp-env.bat on Windows
cd hub
make pi                             # builds every process into build-pi/
```

Copy `build-pi/*` and `deploy/*.sh` into one folder on the Pi, for example `~/projects/qnx/bin/`. Put the shared key (the same text as in the phone app) in a file called `key.txt` in that folder, then:

```
sh run.sh 5555          # starts the supervisor: input, analyzer, alarm and the status page, on port 5555
./qbctl status          # in a second SSH session
```

To show the status on the Pi's own screen, run `./qb_display`, or add `deploy/band-display.desktop` to the Quick Start image's Welcome screen. The status page is at `http://<the Pi's address>:8080`.

Full setup from a blank SD card, including the hotspot settings, is in [`docs/PI_SETUP.md`](docs/PI_SETUP.md). `make qemu` builds for QNX on QEMU instead.

### Phone app

Open the repository in Android Studio. The app talks to the band through the manufacturer's SDK (`2208sdk17.0.jar`). That SDK is not open source and its license does not allow redistributing it, so it is not in this repository and must not be committed. The app's own code is all here; to build it, get the SDK from the band's manufacturer and put it in `app/libs/` (gitignored). In the app's Relay tab, enter the Pi's IP address, port 5555 and the shared key, then start the live relay. Details are in [`app/README.md`](app/README.md).

### Trying it without a band

Start the hub with `QB_ALLOW_INJECT=1 sh run.sh 5555`, then run `sh demo_without_band.sh`. That walks through band on, band off and back on using test readings. Test readings are refused unless the hub was started with this setting, so a stray test script can never mix fake readings in with the real ones.

## Demo and debugging tools

| Tool | What it does |
|---|---|
| `sh demo_record.sh` | Guided demo take. Tells you when to put the band on and take it off, crashes the analyzer, checks the alarm held, and records the hub screen the whole time. |
| `sh demo_crash.sh` | Just the crash test. Waits for the alarm, kills the analyzer (or `alarm`), and prints PASS or FAIL with the log lines as evidence. |
| `qbctl` | `status`, `watch` (prints every alarm change), `screen` (full-screen status in a terminal), `wait LEVEL`, `arm`, `silence`, `inject`. |
| `qb_latency` | Measures from the deciding reading to the alarm changing, through the real processes, optionally with CPU load. |
| `qb_display --record FILE` | Records exactly what the hub screen shows into a file, without touching the screen. `tools/qbrec_to_video.py` turns it into a video. Each frame carries the same clock as the log, so the screen, the log and a camera can be lined up. |
| `tools/replay` | Plays a recorded band session through the detector and prints each decision with its time. |

Every process logs one line per event in the same format (`<seconds> LEVEL process event key=value`). Set `QB_LOG_LEVEL=debug` to log every reading.

## Where the QNX-specific parts are

- `hub/Makefile`: the `pi`, `qemu` and `pi-native-ipc` targets (`qcc`, `-lsocket`, `-lscreen`)
- `hub/apps/qb_display.c`: drawing on the display with QNX Screen
- `hub/apps/qb_super.c`: process supervision, including a fix found on QNX (below)
- `hub/src/ipc_qnx.c`: QNX native message passing (`MsgSend`/`MsgReceive`) as an alternative to the POSIX sockets the hub uses now. Written, but not yet run on the Pi.
- `hub/deploy/band-display.desktop`: launcher for the Quick Start image's Welcome screen
- `hub/pi_logs/`: logs and output from the runs on the Pi

## Things that only showed up on the real hardware

- **The supervisor couldn't see crashed processes.** On QNX the supervisor was started with `SIGCHLD` set to "ignore", inherited from the shell, so it never got told when a child died. The Linux tests never hit this. `qb_super` now resets it at startup, and the crash test passes on the Pi.
- **A restarted analyzer could clear the alarm too early.** With the band off, the phone kept sending the last heart rate. A freshly started analyzer had no memory of the band coming off and could take that as a worn band. The off-wrist alarm is now latched until the band is actually seen going back on.
- **Booting QNX from a USB stick didn't work** on this Pi with the Quick Start image, even though Raspberry Pi OS booted from the same stick. It works from microSD.
- **The heart rate on the hub didn't always match the phone.** At one point the hub flipped between two heart rates while the phone showed one. The cause wasn't pinned down, but a test script sending readings alongside the phone would do exactly that. Readings now carry their source, test readings are refused unless they're turned on, and two sources sending at once gets logged.

## Limits

- This is a prototype. It hasn't been through any medical testing or certification, and it shouldn't be used to make medical decisions.
- The band-off thresholds come from one person and one band. A cold room, a warm room, or a band worn over a sleeve may need different values.
- The Pi doesn't make a sound yet. The alarm shows on the hub screen, and the status page can beep a phone. Sound from the Pi itself would hook in through `QB_ALARM_CMD`, which runs a command on every alarm change.
- QNX native message passing (`ipc_qnx.c`) and raised real-time priorities (`QB_RT_PRIO`) are written but haven't been tested on the Pi. All the numbers above are from the POSIX-socket version at normal priority.
- The off-wrist latch is kept in the alarm process. Killing the analyzer and then killing `qb_alarm` drops it. The Pi crash test and the end-to-end test each kill one of those processes, not both in that order.
- A lost phone link is a warning (`WARN`). Set `QB_LINK_ESCALATE_MS` if a long silence should become an alarm. The default leaves it as a warning.
- Only one band and one phone per hub.

## What's next

- Run the native QNX message passing version on the Pi and compare timing with the socket version.
- Sound and a physical button on the hub to acknowledge an alarm.
- More than one band per hub, for a care home or ward.
- Tune the thresholds with more people and more conditions.
