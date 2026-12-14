#!/bin/sh
# Demo: an alarm survives a crash of the process that raised it.
#
#   sh demo_crash.sh [analyzer|alarm]        (default: analyzer)
#
# Run it in the bin folder while the monitor is running (sh run.sh 5555).
# 1. It waits until the alarm is up (take the band off now).
# 2. It crashes the chosen process with kill -9.
# 3. It checks that the alarm never dropped back to OK, and that the supervisor started the process again.
HERE=$(cd "$(dirname "$0")" && pwd)
QBCTL=${QBCTL:-$HERE/qbctl}
LOG=${QB_LOG_FILE:-/tmp/qb.log}
WHO=${1:-analyzer}
case "$WHO" in analyzer|alarm) ;; *) echo "usage: sh demo_crash.sh [analyzer|alarm]"; exit 2 ;; esac

last_pid() { grep "child_start name=$WHO " "$LOG" 2>/dev/null | tail -1 | sed 's/.*pid=\([0-9]*\).*/\1/'; }

echo "== crash demo: the $WHO process =="
LEVEL=$("$QBCTL" level)
if [ "$LEVEL" = "UNREACHABLE" ]; then
    echo "The monitor is not running. Start it first:  sh run.sh 5555"
    exit 1
fi
echo "Alarm level now: $LEVEL"
echo
echo ">>> TAKE THE BAND OFF NOW <<<   (waiting up to 60 s for ALARM)"
if ! "$QBCTL" wait ALARM 60000; then
    echo "FAIL: the alarm never went up, so there is nothing to test."
    exit 1
fi
echo "ALARM is up: $("$QBCTL" status | grep '^alarm')"
echo
echo "Crashing the $WHO process in 3 seconds..."
sleep 3
OLD=$(last_pid)
if [ -z "$OLD" ] || ! kill -0 "$OLD" 2>/dev/null; then
    echo "FAIL: cannot find a running $WHO process (log: $LOG)"
    exit 1
fi
echo "kill -9 $OLD   ($WHO)"
kill -9 "$OLD"
echo
echo "Watching for 5 seconds. The alarm must not fall back to OK..."
if "$QBCTL" wait OK 5000; then
    echo
    echo "RESULT: FAIL. The alarm cleared after the crash."
    exit 1
fi
echo "...it stayed up."
echo
NEW=$(last_pid)
if [ -n "$NEW" ] && [ "$NEW" != "$OLD" ] && kill -0 "$NEW" 2>/dev/null; then
    echo "Supervisor restarted $WHO: pid $OLD -> $NEW"
    RESTARTED=yes
else
    echo "The $WHO process was NOT restarted"
    RESTARTED=no
fi
echo
echo "From the log:"
grep -E "child_died name=$WHO |child_start name=$WHO " "$LOG" | tail -3
echo
"$QBCTL" status
echo
if [ "$RESTARTED" = yes ] && [ "$("$QBCTL" level)" = "ALARM" ]; then
    echo "RESULT: PASS. The $WHO process crashed, the alarm stayed up, and the supervisor brought it back."
    exit 0
fi
echo "RESULT: FAIL."
exit 1
