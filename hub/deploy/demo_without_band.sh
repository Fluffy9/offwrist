#!/bin/sh
# Walks through the demo using injected readings instead of a real band, to check the Pi side
# (the monitor must have been started with QB_ALLOW_INJECT=1, e.g.  QB_ALLOW_INJECT=1 sh run.sh 5555;
#  injected readings are refused by default so a stray test loop cannot mix into the phone data)
# works before the phone is involved. Needs the system running (deploy/run.sh in another shell).
Q=${QB_BIN:-$(cd "$(dirname "$0")" && pwd)}/qbctl
say() { echo; echo "== $1"; }
say "band on the wrist: warm skin, changing heart rate, 8 seconds"
i=0; while [ $i -lt 32 ]; do $Q inject $((70 + i % 5)) 36.2 100; sleep 0.25; i=$((i+1)); done
$Q status
say "band taken off: skin cools, heart rate frozen (as measured on the real band)"
i=0; while [ $i -lt 12 ]; do $Q inject 73 32.1 100; sleep 0.25; i=$((i+1)); done
$Q status
say "alarm should say ALARM above. Putting it back on."
i=0; while [ $i -lt 32 ]; do $Q inject $((70 + i % 5)) 36.2 100; sleep 0.25; i=$((i+1)); done
$Q status
