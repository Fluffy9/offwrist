#!/usr/bin/env python3
"""Turn the app's debug log (lines containing 'rx <hex>') into a replay file.

Output lines:  <milliseconds since the first packet> <hex of one 25-byte band packet>
Optional --from/--to (HH:MM:SS, the clock inside the log lines) cut an excerpt.

  python3 -I tools/log_to_replay.py debug.log > session.replay
  python3 -I tools/log_to_replay.py debug.log --from 20:00:00 --to 20:03:30 > excerpt.replay
"""
import argparse
import re
import sys

LINE = re.compile(r" (\d\d):(\d\d):(\d\d)\.(\d{3}) rx ([0-9a-f]+)\s*$")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("log")
    ap.add_argument("--from", dest="start", default="00:00:00")
    ap.add_argument("--to", dest="end", default="23:59:59")
    a = ap.parse_args()

    def secs(s):
        h, m, sec = (int(x) for x in s.split(":"))
        return h * 3600 + m * 60 + sec

    lo, hi = secs(a.start), secs(a.end)
    first = None
    n = 0
    with open(a.log, errors="replace") as f:
        for line in f:
            m = LINE.search(line)
            if not m:
                continue
            h, mi, s, ms = (int(x) for x in m.groups()[:4])
            t = h * 3600 + mi * 60 + s
            if t < lo or t > hi:
                continue
            hexs = m.group(5)
            if len(hexs) != 50 or not hexs.startswith("09"):
                continue  # only the 25-byte real-time packets
            t_ms = t * 1000 + ms
            if first is None:
                first = t_ms
            print(f"{t_ms - first} {hexs}")
            n += 1
    print(f"{n} packets", file=sys.stderr)


if __name__ == "__main__":
    main()
