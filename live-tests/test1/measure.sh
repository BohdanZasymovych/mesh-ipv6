#!/usr/bin/env bash
# One measurement point of test 1: sends the commands to the shell of board Y,
# waits for the ping to finish, appends the whole output to a log and prints a summary.
#
# Usage: live-tests/test1/measure.sh LABEL [COUNT]
#   e.g. live-tests/test1/measure.sh "12 steps"
set -euo pipefail

case "${1:-}" in
"" | -h | --help)
	echo "Usage: $0 LABEL [COUNT]"
	echo "Run one test 1 point on board Y: a few warm-up pings, counters reset, ping X COUNT times"
	echo "(default 100, every 0.2 s), then counters, EID cache, neighbor and router tables."
	echo "Output is appended to the log; a summary (target address, RLOC16, ext MAC, loss, RSSI) is printed."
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

echo "Pinging $target from $(basename "$port")"

out="$(mktemp)"
trap 'kill "$reader" 2>/dev/null || true; rm -f "$out"' EXIT

stty -F "$port" 115200 raw -echo
cat "$port" >"$out" &
reader=$!

send() {
	printf '%s\r\n' "$1" >"$port"
}

# Warm-up: the first packets to an ML-EID wait for address resolution; keep them out of the counted ping
send "ot ping $target 16 5 0.5"
sleep 6
send "ot counters mac reset"
sleep 0.5
send "ot ping $target 16 $count $interval"
# ping lasts COUNT * interval, plus its 3 s timeout for the last reply
sleep "$(awk -v n="$count" -v i="$interval" 'BEGIN { print n * i + 4 }')"
for cmd in "ot counters mac" "ot eidcache" "ot neighbor table" "ot router table"; do
	send "$cmd"
	sleep 1
done
sleep 0.5

# Remove colour codes and the shell prompt that the shell redraws in the middle of async ping lines
clean="$(sed 's/\x1b\[[0-9;]*[a-zA-Z]//g; s/uart:~\$ \{0,1\}//g' "$out" | tr -d '\r')"

summary="$(awk -v target="$target" '
	/packets transmitted/ { match($0, /[0-9]+ packets transmitted.*/); loss = substr($0, RSTART) }
	/TxTotal:/ { tx = $2 }
	/TxRetry:/ { retry = $2 }
	index($0, target) == 1 && $3 == "cache" { rloc = "0x" $2 }
	/^\|/ {
		n = split($0, f, "|")
		for (i = 1; i <= n; i++) gsub(/ /, "", f[i])
		if (f[2] ~ /^[RC]$/) { ext_of[f[3]] = f[10]; rssi_of[f[3]] = f[5]; role_of[f[3]] = f[2] }
	}
	END {
		ext = ext_of[rloc]; rssi = rssi_of[rloc]; role = role_of[rloc]
		print "target:  " target
		print "rloc16:  " (rloc != "" ? rloc : "unknown (not in the EID cache)")
		print "ext MAC: " (ext != "" ? ext " (role " role ")" : "unknown (not a direct neighbour of Y)")
		print "ping:    " (loss != "" ? loss : "no summary line")
		if (tx > 0) printf "MAC:     TxTotal %d, TxRetry %d, retry ratio %.2f\n", tx, retry, retry / tx
		if (rssi != "") print "RSSI:    " rssi " dBm (avg)"
	}' <<<"$clean")"

{
	echo "=== $label | $(date '+%F %T') | target $target"
	echo "$clean"
	echo "--- summary"
	echo "$summary"
	echo
} >>"$log"

echo "$summary"
echo "(full output appended to $log)"
