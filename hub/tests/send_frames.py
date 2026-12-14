#!/usr/bin/env python3
"""Test sender that behaves like the phone app: signed QB1 lines over TCP, driven by commands
read from a FIFO. Commands: warm SEC | cold SEC | badsig N | quit.
Reconnects when the connection is gone (the test kills the receiving process on purpose)."""
import hashlib, hmac, os, socket, sys, time

port = int(sys.argv[1]); key = open(sys.argv[2], 'rb').read().strip(); fifo = sys.argv[3]
session = "e2e0"; seq = 0; sock = None

def line(kind, a, b, c, k=key):
    global seq
    seq += 1
    body = f"QB1,{session},{seq},{int(time.time()*1000)},{kind},{a},{b},{c}"
    return (body + "," + hmac.new(k, body.encode(), hashlib.sha256).hexdigest() + "\n").encode()

def send(data):
    global sock
    for _ in range(2):
        try:
            if sock is None:
                sock = socket.create_connection(("127.0.0.1", port), timeout=2)
            sock.sendall(data)
            return
        except OSError:
            try: sock.close()
            except Exception: pass
            sock = None
            time.sleep(0.3)

def run(sec, hr_fn, temp):
    n = int(sec * 4)
    for i in range(n):
        send(line("RT", hr_fn(i), 100, temp))
        time.sleep(0.25)

with open(fifo) as f:
    for cmd in f:
        p = cmd.split()
        if not p: continue
        if p[0] == "warm": run(float(p[1]), lambda i: 70 + (i % 5), "36.2")
        elif p[0] == "cold": run(float(p[1]), lambda i: 73, "32.1")
        elif p[0] == "badsig":
            for _ in range(int(p[1])): send(line("RT", 99, 1, "36.0", k=b"wrong-key")); time.sleep(0.05)
        elif p[0] == "quit": break
        print("done", cmd.strip(), flush=True)
