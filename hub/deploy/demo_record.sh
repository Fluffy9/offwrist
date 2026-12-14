#!/bin/sh
# Guided demo take: records the hub screen while telling you what to do with the band.
#
#   sh demo_record.sh [--no-crash] [OUTPUT_FILE]      (default output: ~/screen.qbrec)
#
# Run it in the bin folder while the monitor is running (sh run.sh 5555).
# Steps: band on -> OK, band off -> ALARM, (crash the analyzer: alarm must stay up),
# band back on -> OK. Every step prints the time since the recording started, so the
# recording, the camera and qb.log can be lined up afterwards.
HERE=$(cd "$(dirname "$0")" && pwd)
QBCTL=${QBCTL:-$HERE/qbctl}
LOG=${QB_LOG_FILE:-/tmp/qb.log}
CRASH=yes
OUT=
for a in "$@"; do
    case "$a" in
    --no-crash) CRASH=no ;;
    -*) echo "usage: sh demo_record.sh [--no-crash] [OUTPUT_FILE]"; exit 2 ;;
    *) OUT=$a ;;
    esac
done
OUT=${OUT:-$HOME/screen.qbrec}

T0=$(date +%s)
mark() { echo "[t+$(( $(date +%s) - T0 ))s] $*"; }
say() {
    echo
    echo "################################################"
    echo "   $*"
    echo "################################################"
}
last_pid() { grep "child_start name=analyzer " "$LOG" 2>/dev/null | tail -1 | sed 's/.*pid=\([0-9]*\).*/\1/'; }
analyzer_off() { "$QBCTL" status | grep '^analyzer' | grep -q 'OFF-WRIST'; }

if [ "$("$QBCTL" level)" = "UNREACHABLE" ]; then
    echo "The monitor is not running. Start it first:  sh run.sh 5555"
    exit 1
fi

"$HERE/qb_display" --record "$OUT" --seconds 900 2>"$OUT.log" &
REC=$!
stop_rec() {
    if kill -0 "$REC" 2>/dev/null; then
        kill -INT "$REC" 2>/dev/null
        wait "$REC" 2>/dev/null
    fi
}
trap 'stop_rec; echo; echo "Stopped. Partial recording kept in $OUT"; exit 1' INT TERM
sleep 1
if ! kill -0 "$REC" 2>/dev/null; then
    echo "The screen recorder did not start:"
    cat "$OUT.log"
    exit 1
fi
T0=$(date +%s)
mark "recording the hub screen into $OUT"

say "START THE CAMERA, then press Enter here"
read dummy
mark "camera rolling"

if [ "$("$QBCTL" level)" != "OK" ]; then
    say "PUT THE BAND ON  (waiting up to 2 min for OK)"
    if ! "$QBCTL" wait OK 120000; then
        say "Never reached OK. Check the phone relay, then run this again."
        stop_rec
        exit 1
    fi
fi
mark "OK: band on the wrist"
say "HOLD STILL with the band on  (5 s)"
sleep 5

say "TAKE THE BAND OFF NOW  (waiting up to 60 s for ALARM)"
OFF_AT=$(date +%s)
if ! "$QBCTL" wait ALARM 60000; then
    say "The alarm never went up. Stopping."
    stop_rec
    exit 1
fi
mark "ALARM, $(( $(date +%s) - OFF_AT ))s after the prompt"
say "LEAVE THE BAND OFF  (4 s)"
sleep 4

if [ "$CRASH" = yes ]; then
    OLD=$(last_pid)
    if [ -n "$OLD" ] && kill -0 "$OLD" 2>/dev/null; then
        say "CRASHING THE ANALYZER in 3 s  (keep the band off)"
        sleep 3
        kill -9 "$OLD"
        mark "kill -9 analyzer (pid $OLD)"
        if "$QBCTL" wait OK 5000; then
            mark "FAIL: the alarm cleared after the crash"
        else
            mark "alarm stayed up for 5 s after the crash"
        fi
        NEW=$(last_pid)
        if [ -n "$NEW" ] && [ "$NEW" != "$OLD" ]; then
            mark "supervisor restarted the analyzer: pid $OLD -> $NEW"
        else
            mark "the analyzer was NOT restarted"
        fi
        i=0
        while [ $i -lt 15 ] && ! analyzer_off; do sleep 1; i=$((i + 1)); done
        if analyzer_off; then
            mark "new analyzer confirmed the band is off"
        else
            mark "new analyzer has not confirmed the band is off yet"
        fi
    else
        mark "cannot find the analyzer process in $LOG, skipping the crash"
    fi
fi

say "PUT THE BAND BACK ON NOW  (waiting up to 2 min for OK)"
ON_AT=$(date +%s)
if "$QBCTL" wait OK 120000; then
    mark "OK again, $(( $(date +%s) - ON_AT ))s after the prompt"
else
    mark "did not return to OK within 2 min"
fi
say "HOLD STILL with the band on  (5 s)"
sleep 5

stop_rec
trap - INT TERM
mark "recording stopped"
say "DONE. You can stop the camera."
echo
cat "$OUT.log"
ls -l "$OUT"
echo
echo "Copy it to the PC, for example from Windows:"
echo "  pscp -scp qnxuser@<pi address>:$OUT ."
