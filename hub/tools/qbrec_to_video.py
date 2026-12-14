#!/usr/bin/env python3
"""Turn a qb_display --record file into a video.

    python3 qbrec_to_video.py screen.qbrec screen.mp4 [--fps 30] [--index frames.csv]

Each recorded frame is held until the next one, so the video plays in real time.
--index writes one line per recorded frame: video_time_s, monitor_ms (same clock as
qb.log), epoch_ms. Needs numpy and ffmpeg.
"""
import argparse
import struct
import subprocess
import sys

import numpy as np

HDR = struct.Struct("<4sIIQQI")


def frames(path):
    with open(path, "rb") as f:
        data = f.read()
    at = 0
    while at + HDR.size <= len(data):
        magic, w, h, t_ms, wall, runs = HDR.unpack_from(data, at)
        if magic != b"QBF1":
            raise ValueError(f"bad frame header at byte {at}")
        at += HDR.size
        end = at + runs * 5
        if end > len(data):
            break  # last frame cut short (recording was killed while writing)
        rec = np.frombuffer(data, dtype=np.uint8, count=runs * 5, offset=at).reshape(runs, 5)
        at = end
        counts = rec[:, 0].astype(np.int64) | (rec[:, 1].astype(np.int64) << 8)
        if counts.sum() != w * h:
            raise ValueError(f"frame at {t_ms} ms has {counts.sum()} pixels, expected {w * h}")
        img = np.repeat(rec[:, 2:5], counts, axis=0).reshape(h, w, 3)
        yield t_ms, wall, img


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("src")
    ap.add_argument("dst")
    ap.add_argument("--fps", type=int, default=30)
    ap.add_argument("--index")
    a = ap.parse_args()

    it = frames(a.src)
    try:
        t0, wall0, img = next(it)
    except StopIteration:
        sys.exit("no frames in the recording")
    h, w = img.shape[:2]
    ff = subprocess.Popen(
        ["ffmpeg", "-v", "error", "-y", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{w}x{h}",
         "-r", str(a.fps), "-i", "-", "-c:v", "libx264", "-preset", "veryfast", "-crf", "16",
         "-pix_fmt", "yuv420p", "-movflags", "+faststart", a.dst],
        stdin=subprocess.PIPE)
    idx = open(a.index, "w") if a.index else None
    if idx:
        idx.write("video_s,monitor_ms,epoch_ms\n")
    written = 0
    cur_t, cur_wall, cur_img, n = t0, wall0, img, 1
    for t, wall, nxt in list(it) + [(None, None, None)]:
        if idx:
            idx.write(f"{(cur_t - t0) / 1000:.3f},{cur_t},{cur_wall}\n")
        stop_t = t if t is not None else cur_t + 1000  # hold the last frame for 1 s
        while written * 1000 / a.fps < stop_t - t0:
            ff.stdin.write(cur_img.tobytes())
            written += 1
        if t is None:
            break
        cur_t, cur_wall, cur_img = t, wall, nxt
        n += 1
    ff.stdin.close()
    ff.wait()
    if idx:
        idx.close()
    print(f"{a.dst}: {written} video frames, {written / a.fps:.1f} s, from {n} recorded frames")


if __name__ == "__main__":
    main()
