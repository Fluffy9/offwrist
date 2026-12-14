#!/usr/bin/env python3
"""Check and summarise QB1 frames (recordings from the app, or a captured stream).

  python3 -I tools/verify_frames.py --key demo-key session-20261126-150000.qb1.txt
  python3 -I tools/verify_frames.py --key demo-key --make-sample sample.qb1.txt

Frame: QB1,<session>,<seq>,<epoch_ms>,<kind>,<a>,<b>,<c>,<hmac_hex>
The HMAC-SHA256 covers every byte of the line before the final comma.
"""
import argparse
import hashlib
import hmac
import sys


def sign(key: bytes, payload: str) -> str:
    return hmac.new(key, payload.encode("utf-8"), hashlib.sha256).hexdigest()


def make_frame(key, session, seq, t_ms, kind, a, b, c):
    payload = f"QB1,{session},{seq},{t_ms},{kind},{a},{b},{c}"
    return payload + "," + sign(key, payload) + "\n"


def make_sample(path, key):
    """SYNTHETIC data for developing the gateway without a band.

    Worn for 30 s at ~70 bpm, then a removal modelled on what a real band did when
    measured: the heart rate stays frozen at the last value while skin temperature
    drops from ~36 C to ~32 C within a couple of seconds.
    """
    t0, seq, lines = 1_700_000_000_000, 0, []

    def add(t, kind, a, b, c):
        nonlocal seq
        seq += 1
        lines.append(make_frame(key, "synthetic", seq, t, kind, a, b, c))

    add(t0, "LK", 1, 0, "-")
    steps = 100
    for i in range(30):
        add(t0 + 1000 * (i + 1), "RT", 68 + (i * 7) % 9, steps + i // 5, "36.4")
    last_hr = 68 + (29 * 7) % 9
    for i in range(30):
        add(t0 + 1000 * (31 + i), "RT", last_hr, steps + 6, "32.4" if i < 2 else "31.6")
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.writelines(lines)
    print(f"wrote {len(lines)} synthetic frames to {path}")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("file", nargs="?", help="recording to check (default: stdin)")
    ap.add_argument("--key", required=True)
    ap.add_argument("--make-sample", metavar="OUT", help="write a synthetic recording and exit")
    args = ap.parse_args()
    key = args.key.encode("utf-8")

    if args.make_sample:
        make_sample(args.make_sample, key)
        return 0

    src = open(args.file, encoding="utf-8") if args.file else sys.stdin
    total = bad = gaps = out_of_order = 0
    last = {}  # session -> last seq
    rt = 0
    hr_values = []
    for n, raw in enumerate(src, 1):
        line = raw.rstrip("\n")
        if not line:
            continue
        total += 1
        parts = line.split(",")
        if len(parts) != 9 or parts[0] != "QB1":
            print(f"line {n}: malformed")
            bad += 1
            continue
        payload = line[: line.rfind(",")]
        if not hmac.compare_digest(sign(key, payload), parts[8]):
            print(f"line {n}: BAD SIGNATURE")
            bad += 1
            continue
        session, seq = parts[1], int(parts[2])
        prev = last.get(session)
        if prev is not None:
            if seq <= prev:
                out_of_order += 1
                print(f"line {n}: seq {seq} not greater than {prev} (replay or reorder)")
            elif seq != prev + 1:
                gaps += 1
                print(f"line {n}: gap, seq jumped {prev} -> {seq}")
        last[session] = max(seq, prev or 0)
        if parts[4] == "RT":
            rt += 1
            try:
                hr_values.append(int(parts[5]))
            except ValueError:
                pass
    print(f"frames: {total}  bad: {bad}  gaps: {gaps}  out-of-order: {out_of_order}  readings: {rt}")
    if hr_values:
        valid = [h for h in hr_values if h > 0]
        print(f"heart rate: {len(valid)} valid, {len(hr_values) - len(valid)} zero/absent"
              + (f", min {min(valid)} max {max(valid)}" if valid else ""))
    return 0 if bad == 0 and out_of_order == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
