#!/usr/bin/env python3
"""Stand-in gateway for testing the phone app before the QNX gateway exists.

Listens for QB1 frames, verifies each signature, rejects replays, and raises
alarms for: (1) band taken off, judged by skin temperature (a real band keeps
repeating its last heart rate after removal, so heart rate alone cannot show it;
same rule as qnx/src/wear_detector.c), and (2) no valid heart rate (> 0) for
--timeout seconds, which means "not measuring", not "off wrist".
Staleness is measured with THIS machine's clock, never the phone's timestamps.
Also a readable reference for the QNX implementation.

  python3 -I tools/gateway_stub.py --key demo-key --port 9000
"""
import argparse
import hashlib
import hmac
import socket
import threading
import time


def sign(key, payload):
    return hmac.new(key, payload.encode("utf-8"), hashlib.sha256).hexdigest()


class State:
    def __init__(self, timeout):
        self.lock = threading.Lock()
        self.last_valid = None   # monotonic time of last HR > 0
        self.alarm = False
        self.timeout = timeout
        self.cold = 0
        self.warm = 0
        self.off = False
        self.last_hr = None
        self.hr_changed_after_off = False

    def reading(self, hr, temp):
        with self.lock:
            if hr != self.last_hr:
                self.last_hr = hr
                self.hr_changed_after_off = True
            self.cold = self.cold + 1 if temp is not None and temp < 34.0 else 0
            self.warm = self.warm + 1 if temp is not None and temp >= 35.0 else 0
            if not self.off and self.cold >= 3:
                self.off = True
                self.hr_changed_after_off = False
                print("\a[ALARM] OFF WRIST: skin temperature fell below 34 C")
            elif self.off and self.warm >= 5 and hr > 0 and self.hr_changed_after_off:
                self.off = False
                print("[ok] band back on wrist")
            if hr > 0:
                self.last_valid = time.monotonic()
                if self.alarm:
                    self.alarm = False
                    print("[ok] signal restored")

    def watchdog(self):
        while True:
            time.sleep(0.2)
            with self.lock:
                if self.last_valid is None or self.alarm:
                    continue
                age = time.monotonic() - self.last_valid
                if age > self.timeout:
                    self.alarm = True
                    print(f"\a[ALARM] NO SIGNAL: no valid heart rate for {age:.1f} s")


def handle(conn, addr, key, state):
    print(f"[net] connection from {addr[0]}")
    session, last_seq = None, 0
    buf = b""
    with conn:
        while True:
            data = conn.recv(4096)
            if not data:
                break
            buf += data
            while b"\n" in buf:
                raw, buf = buf.split(b"\n", 1)
                line = raw.decode("utf-8", "replace")
                parts = line.split(",")
                if len(parts) != 9 or parts[0] != "QB1":
                    print("[drop] malformed frame")
                    continue
                payload = line[: line.rfind(",")]
                if not hmac.compare_digest(sign(key, payload), parts[8]):
                    print("[drop] bad signature")
                    continue
                sid, seq = parts[1], int(parts[2])
                if sid == session and seq <= last_seq:
                    print(f"[drop] replay or reorder (seq {seq})")
                    continue
                session, last_seq = sid, seq
                kind = parts[4]
                if kind == "RT":
                    hr = int(parts[5])
                    try:
                        temp = float(parts[7])
                    except ValueError:
                        temp = None
                    print(f"[rt] hr={hr} steps={parts[6]} temp={parts[7]}")
                    state.reading(hr, temp)
                elif kind == "LK":
                    print(f"[link] band {'up' if parts[5] == '1' else 'DOWN'}")
    print(f"[net] {addr[0]} disconnected")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--key", required=True)
    ap.add_argument("--port", type=int, default=9000)
    ap.add_argument("--host", default="0.0.0.0")
    ap.add_argument("--timeout", type=float, default=3.0, help="seconds without valid HR before alarm")
    args = ap.parse_args()
    key = args.key.encode("utf-8")
    state = State(args.timeout)
    threading.Thread(target=state.watchdog, daemon=True).start()

    srv = socket.socket()
    srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    srv.bind((args.host, args.port))
    srv.listen(4)
    print(f"[net] listening on {args.host}:{args.port}")
    while True:
        conn, addr = srv.accept()
        threading.Thread(target=handle, args=(conn, addr, key, state), daemon=True).start()


if __name__ == "__main__":
    main()
