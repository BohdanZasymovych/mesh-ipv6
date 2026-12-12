#!/usr/bin/env bash
# One measurement point of test 1: sends the commands to the shell of board Y,
# waits for the ping to finish and appends the whole output to a log.
#
# Usage: live-tests/test1/measure.sh LABEL [COUNT]
#   e.g. live-tests/test1/measure.sh "12 steps"
set -euo pipefail

case "${1:-}" in
"" | -h | --help)
	echo "Usage: $0 LABEL [COUNT]"
	echo "Run one test 1 point on board Y: counters reset, ping X COUNT times (default 100, every 0.2 s),"
	echo "then counters, neighbor and router tables. Output goes to the screen and is appended to the log."
	echo "Env: PORT (default: the Thread_Monitor shell port), TARGET (ML-EID of X), LOG (default: raw.log here)."
	echo "Close picocom on that port first."
	exit 0
	;;
esac

label="$1"
count="${2:-100}"
interval=0.2
port="${PORT:-$(ls /dev/serial/by-id/*Thread_Monitor*-if00 2>/dev/null | head -1)}"
target="${TARGET:-fd6d:1436:1a71:e26f:f144:4839:6eec:d1de}" # board 2
log="${LOG:-$(dirname "$0")/raw.log}"

[[ -e "$port" ]] || {
	echo "error: shell port of board Y not found; set PORT" >&2
	exit 1
}

out="$(mktemp)"
trap 'kill "$reader" 2>/dev/null || true; rm -f "$out"' EXIT

stty -F "$port" 115200 raw -echo
cat "$port" >"$out" &
reader=$!

send() {
	printf '%s\r\n' "$1" >"$port"
}

send "ot counters mac reset"
sleep 0.5
send "ot ping $target 16 $count $interval"
# ping lasts COUNT * interval, plus its 3 s timeout for the last reply
sleep "$(awk -v n="$count" -v i="$interval" 'BEGIN { print n * i + 4 }')"
send "ot counters mac"
sleep 1
send "ot neighbor table"
sleep 1
send "ot router table"
sleep 1.5

{
	echo "=== $label | $(date '+%F %T')"
	sed 's/\x1b\[[0-9;]*[a-zA-Z]//g' "$out" | tr -d '\r'
	echo
} | tee -a "$log"
