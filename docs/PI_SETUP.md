# Raspberry Pi 4 setup (QNX 8.0 Quick Start image, headless over a phone hotspot)

Sources: QNX "Quick Start Target Image" guide and the QNX "headless Raspberry Pi" article. This is how the demo Pi was set up; the notes at the end say what differed from the guides.

1. **Get the image.** QNX Software Center -> install `com.qnx.qnx800` (SDP 8.0) and `com.qnx.qnx800.quickstart.rpi4`. The `.img` is under `C:\Users\<you>\qnx80x\images` (Windows) or `~/qnx80x/images` (Linux).
2. **Write it to a microSD card.** Raspberry Pi Imager -> Raspberry Pi 4 -> Use custom -> the `.img` -> the SD card (check the size; this erases it). Booting this image from a USB flash drive did not work (see the notes).
3. **Add two files to the boot partition** (a small FAT partition that shows up as a drive):
   - `wpa_supplicant.conf` (network block with your hotspot name; `key_mgmt=NONE` for an open hotspot, or `key_mgmt=WPA-PSK` and `psk="password"`).
   - `qnx_config.txt` containing `HOSTNAME=qnxpi`.
4. **Boot.** Insert the SD card, power on, wait about a minute. Put the PC on the same hotspot.
5. **Find and log in.** `ping qnxpi.local`, then `ssh -m hmac-sha2-256 qnxuser@qnxpi.local` from Windows (`ssh qnxuser@qnxpi.local` from Linux). Default password `qnxuser`. Change it.
6. **Build and copy.** In a shell with the SDP environment: `cd hub && make pi`, then copy `build-pi/*` and `deploy/*.sh` into one folder on the Pi, for example `~/projects/qnx/bin/` (`scp`, or `pscp` from Windows).
7. **Run.** On the Pi, in that folder: put the shared key (same text as in the phone app's gateway key) in `key.txt`, then `sh run.sh 5555`. In a second SSH session: `./qbctl status`, `sh demo_crash.sh`, or `sh demo_record.sh` for a guided demo take.
8. **Point the phone app** at the Pi: gateway host = the Pi's IP (`ifconfig`), port 5555, same key.

## Notes from the real board

- **USB boot:** the Pi's firmware started from a USB flash drive with this image but QNX did not come up (Raspberry Pi OS from the same drive booted fine). It works from microSD, which is what the QNX guide describes. Without an SD card reader on the PC, one way is to boot Raspberry Pi OS from a USB drive with the SD card removed, insert the card, and write the QNX image onto it with `dd` over SSH.
- **Network:** an open phone hotspot (`key_mgmt=NONE`) worked, and the phone could reach the Pi on port 5555.
- **`make pi`** built cleanly with `-lsocket` and `-lscreen`.
- **Supervisor:** on QNX the supervisor can inherit `SIGCHLD` set to ignore, in which case it never sees children exit. `qb_super` now resets it at start; this was found and fixed on the Pi.
