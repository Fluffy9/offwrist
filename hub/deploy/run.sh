#!/bin/sh
# Starts the whole system on the target. Copy the build-pi directory and this file over, then:
#   sh run.sh [port]            (default port 5555)
# Environment you can change: QB_RT_PRIO (real-time priority, e.g. 20), QB_ALARM_CMD (script run
# on every alarm level change as "cmd LEVEL REASON"), QB_LOG_LEVEL=debug for every reading,
# QB_ALLOW_INJECT=1 to accept test readings from "qbctl inject" (off by default; only the signed phone link is trusted).
HERE=$(cd "$(dirname "$0")" && pwd)
BIN=${QB_BIN:-$HERE}
PORT=${1:-5555}
export QB_RUN_DIR=${QB_RUN_DIR:-/tmp/qb-run}
export QB_LOG_FILE=${QB_LOG_FILE:-/tmp/qb.log}
KEY=${QB_KEY_FILE:-$HERE/key.txt}
[ -f "$KEY" ] || { echo "put the shared key (same text as in the phone app) in $KEY"; exit 1; }
chmod 600 "$KEY"
echo "log: $QB_LOG_FILE   status: $BIN/qbctl status   screen: $BIN/qbctl screen"
HTTP=${QB_HTTP_PORT:-8080}
echo "status page: http://<this box>:$HTTP  (open it in a browser on the same network)"
exec "$BIN/qb_super" --bin "$BIN" --key-file "$KEY" --listen "$PORT" --http "$HTTP"
