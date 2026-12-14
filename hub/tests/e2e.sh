#!/bin/sh
# End to end: the real processes, real signed frames over TCP, real kills.
# usage: sh tests/e2e.sh BUILD_DIR
B=$(cd "${1:-build}" && pwd)
T=$(cd "$(dirname "$0")" && pwd)
RUN=$(mktemp -d /tmp/qbe2e.XXXXXX)
export QB_RUN_DIR=$RUN/run QB_LOG_FILE=$RUN/log QB_LOG_LEVEL=info
PORT=$((20000 + $$ % 20000))
HPORT=$((PORT + 1))
echo "e2e-test-key" > $RUN/key
fails=0; issued=0
ok()   { echo "  ok    $1"; }
bad()  { echo "  FAIL  $1"; fails=$((fails+1)); }
expect_level() { # level timeout_ms description
    if "$B/qbctl" wait "$1" "$2"; then ok "$3"; else bad "$3 (level is $("$B/qbctl" level))"; fi; }
pid_of() { grep "child_start name=$1 " $RUN/log | tail -1 | sed 's/.*pid=\([0-9]*\).*/\1/'; }
send() { echo "$1" >&3; issued=$((issued+1)); }          # start a sender command, do not wait
idle() { n=0; while [ "$(grep -c '^done' $RUN/sender.out)" -lt $issued ] && [ $n -lt 400 ]; do sleep 0.1; n=$((n+1)); done; }
never() { # level duration_in_tenths_of_a_second description : the level must not appear for the whole time
    i=0; seen=0; while [ $i -lt $2 ]; do [ "$("$B/qbctl" level)" = "$1" ] && seen=1; sleep 0.1; i=$((i+1)); done
    [ $seen = 0 ] && ok "$3" || bad "$3"; }

"$B/qb_super" --bin "$B" --key-file $RUN/key --listen $PORT --http $HPORT 2> $RUN/super.err &
SUPER=$!
mkfifo $RUN/cmd
python3 -I "$T/send_frames.py" $PORT $RUN/key $RUN/cmd > $RUN/sender.out &
SENDER=$!
exec 3> $RUN/cmd
sleep 1

echo "1. start up"
expect_level WAITING 3000 "starts waiting for the band, not alarming"

echo "2. band worn"
send "warm 8"
expect_level OK 12000 "worn band shows OK"
idle

echo "3. band taken off"
send "cold 5"
expect_level ALARM 4000 "alarm within 4 s of taking it off"
"$B/qbctl" status | grep -q "off-wrist-temperature" && ok "reason is temperature" || bad "reason is temperature"
idle

echo "4. back on the wrist"
send "warm 8"
expect_level OK 12000 "alarm clears when worn again"
idle

echo "5. analyzer hangs (SIGSTOP) while the band is worn"
send "warm 6"
sleep 1
AN=$(pid_of analyzer)
kill -STOP $AN
expect_level ALARM 2500 "silent analyzer is an alarm, not a quiet OK"
"$B/qbctl" status | grep -q "analyzer-lost" && ok "reason is analyzer-lost" || bad "reason is analyzer-lost"
kill -CONT $AN
expect_level OK 5000 "analyzer wakes up, alarm recovers"
idle

echo "6. analyzer is killed (SIGKILL) while the band is worn"
send "warm 8"
sleep 1
kill -9 $(pid_of analyzer)
sleep 0.6
never OK 15 "never shows OK while the analyzer has lost its state"
expect_level OK 12000 "supervisor restarted it, readings resume, OK again"
idle

echo "7. analyzer killed while the band is OFF: alarm must not clear"
send "cold 8"
expect_level ALARM 4000 "alarm is up"
kill -9 $(pid_of analyzer)
never OK 20 "off-wrist alarm survives the analyzer dying"
"$B/qbctl" level | grep -q ALARM && ok "still ALARM after restart" || bad "still ALARM after restart"
idle

echo "8. alarm process killed while the band is OFF"
send "cold 6"
sleep 1
kill -9 $(pid_of alarm)
expect_level ALARM 3000 "restarted alarm is ALARM again from the analyzer's state"
idle

echo "9. forged and wrongly signed frames"
send "warm 8"
expect_level OK 14000 "worn again"
send "badsig 20"
idle
[ "$("$B/qbctl" level)" = OK ] && ok "forged frames change nothing" || bad "forged frames change nothing"
grep -q "refused .*signature=" $RUN/log && ok "refusals are logged" || bad "refusals are logged"

echo "10. input process killed while the band is worn"
send "warm 4"
sleep 1
kill -9 $(pid_of input)
expect_level WARN 9000 "lost signal is a warning, not a false off-wrist alarm"
idle
send "warm 8"
expect_level OK 14000 "input restarted, sender reconnected, OK again"
idle

echo "10b. status page"
page() { python3 -I -c "import sys,urllib.request as u; print(u.urlopen('http://127.0.0.1:$HPORT'+sys.argv[1],timeout=2).read().decode())" "$1" 2>/dev/null; }
code() { python3 -I -c "import sys,urllib.request as u,urllib.error as e
try: u.urlopen(u.Request('http://127.0.0.1:$HPORT'+sys.argv[1],data=b'x' if sys.argv[2]=='POST' else None),timeout=2)
except e.HTTPError as x: print(x.code)
else: print(200)" "$1" "$2" 2>/dev/null; }
page / | grep -q "<!doctype html>" && ok "page is served" || bad "page is served"
page /status | grep -q '"level":"OK"' && ok "status shows OK while worn" || bad "status shows OK while worn"
[ "$(code /status POST)" = 405 ] && ok "page is read only (POST refused)" || bad "page is read only (POST refused)"
[ "$(code /nope GET)" = 404 ] && ok "unknown path is 404" || bad "unknown path is 404"
send "cold 6"
expect_level ALARM 4000 "alarm is up for the page test"
page /status | grep -q '"level":"ALARM"' && ok "status shows ALARM" || bad "status shows ALARM"
page /status | grep -q '"sounding":true' && ok "status says sounding" || bad "status says sounding"
page /status | grep -q '"events":\[{"ago_ms":[0-9]*,"level":"ALARM"' && ok "history lists the alarm as newest event" || bad "history lists the alarm as newest event"
page /status | grep -q '"level":"OK"' && ok "history also remembers the earlier OK" || bad "history also remembers the earlier OK"
page /status | grep -q '"reason":"off-wrist-temperature"' && ok "status gives the reason" || bad "status gives the reason"
kill -9 $(pid_of http)
"$B/qbctl" level | grep -q ALARM && ok "alarm unaffected when the page process dies" || bad "alarm unaffected when the page process dies"
n=0; while [ $n -lt 30 ] && ! page /status | grep -q '"level":"ALARM"'; do sleep 0.2; n=$((n+1)); done
page /status | grep -q '"level":"ALARM"' && ok "page process restarted and serves again" || bad "page process restarted and serves again"
idle
send "warm 8"
expect_level OK 14000 "back to OK after the page test"
idle

echo "10c. local test readings are refused unless test mode is on"
send "warm 8"
expect_level OK 14000 "worn and OK before the injection test"
i=0; while [ $i -lt 8 ]; do "$B/qbctl" inject 150 20.0 10; sleep 0.2; i=$((i+1)); done
never ALARM 15 "cold injected readings cannot raise or fake anything next to the phone"
"$B/qbctl" status | grep -q "hr=150" && bad "injected heart rate reached the analyzer" || ok "injected heart rate did not get through"
grep -q "reading_refused" $RUN/log && ok "refusals are logged" || bad "refusals are logged"
idle

echo "10d. screen recording"
"$B/qb_display" --record $RUN/screen.qbrec --fps 10 --seconds 2 2>/dev/null
[ -s $RUN/screen.qbrec ] && ok "recording written" || bad "recording written"
[ "$(head -c 4 $RUN/screen.qbrec)" = "QBF1" ] && ok "recording starts with a frame header" || bad "recording starts with a frame header"
"$B/qbctl" level | grep -qE "OK|ALARM|WARN|WAITING" && ok "monitor unaffected by the recorder" || bad "monitor unaffected by the recorder"

echo "11. logs"
n=$(grep -c "child_died" $RUN/log)
[ "$n" = 5 ] && ok "five deliberate kills, five restarts logged" || bad "expected 5 child_died, got $n"
grep -q "peer_refused" $RUN/log && bad "no peer should have been refused" || ok "no private-network peer refused"

echo "12. shutdown"
echo quit >&3; exec 3>&-
kill -TERM $SUPER; wait $SUPER 2>/dev/null
sleep 0.5
pgrep -f "$B/qb_(alarm|analyzer|input|http)" >/dev/null && bad "processes left running" || ok "all processes stopped"
kill $SENDER 2>/dev/null

if [ $fails -ne 0 ]; then echo "e2e: $fails FAILED, logs kept in $RUN"; tail -40 $RUN/log; exit 1; fi
echo "e2e: all passed"
rm -rf $RUN
