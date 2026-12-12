#!/usr/bin/env bash
# One measurement point of test 1: sends the commands to the shell of board Y,
# waits for the ping to finish, appends the whole output to a log and prints a summary.
#
# Usage: live-tests/test1/measure.sh TARGET LABEL [COUNT]
#   e.g. live-tests/test1/measure.sh fd6d:1436:1a71:e26f:f144:4839:6eec:d1de "12 steps"
set -euo pipefail

usage() {
	echo "Usage: $0 TARGET LABEL [COUNT]"
	echo "  TARGET  ML-EID of board X (on X: ot ipaddr mleid)"
	echo "  LABEL   name of the point, e.g. \"12 steps\""
	echo "  COUNT   number of pings, default 100 (every 0.2 s)"
	echo "Run one test 1 point on board Y: a few warm-up pings, counters reset, ping X COUNT times,"
	echo "then counters, EID cache, neighbor and router tables."
	echo "Output is appended to the log; a summary (target address, RLOC16, ext MAC, loss, RSSI) is printed."
	echo "The main numbers are also added as one row to a CSV table."
	echo "Env: PORT (default: the Thread_Monitor shell port), LOG (default: raw.log here)."
	echo "     CSV (default: results.csv here)."
	echo "Close picocom on that port first."
}

case "${1:-}" in
-h | --help)
	usage
	exit 0
	;;
esac
if [[ $# -lt 2 ]]; then
	usage >&2
	exit 1
fi

target="$1"
label="$2"
count="${3:-100}"
[[ "$target" == *:*:* ]] || {
	echo "error: TARGET '$target' does not look like an IPv6 address (first argument is the ML-EID of X)" >&2
	exit 1
}
interval=0.2
port="${PORT:-$(ls /dev/serial/by-id/*Thread_Monitor*-if00 2>/dev/null | head -1)}"
log="${LOG:-$(dirname "$0")/raw.log}"
csv="${CSV:-$(dirname "$0")/results.csv}"

[[ -e "$port" ]] || {
	echo "error: shell port of board Y not found; set PORT" >&2
	exit 1
}

# Two programs reading one serial port each get only part of the bytes: refuse to run alongside picocom
if users="$(fuser "$port" 2>/dev/null)" && [[ -n "${users// /}" ]]; then
	echo "error: $port is already open (PID:$users), probably picocom. Close it and run again." >&2
	exit 1
fi

echo "Pinging $target from $(basename "$port")"

out="$(mktemp)"
trap 'kill $(jobs -p) 2>/dev/null || true; rm -f "$out"' EXIT

stty -F "$port" 115200 raw -echo
cat "$port" >"$out" &

send() {
	printf '%s\r\n' "$1" >"$port"
}

# Remove colour codes and the shell prompt that the shell redraws in the middle of async ping lines
clean_output() {
	sed 's/\x1b\[[0-9;]*[a-zA-Z]//g; s/uart:~\$ \{0,1\}//g' "$out" | tr -d '\r'
}

summarize() {
	clean_output | awk -v target="$target" '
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
	}'
}

# Live view: one short line per ping reply (lost pings print nothing: watch for gaps in seq)
tail -n0 -f "$out" | grep --line-buffered -ao 'icmp_seq=[0-9]* hlim=[0-9]* time=[0-9]*ms' |
	sed -u 's/^/  reply  /' &

# Conditions of the run: role and TX power of Y
send "ot state"
sleep 0.5
send "ot txpower"
sleep 0.5

# Warm-up: the first packets to an ML-EID wait for address resolution; keep them out of the counted ping
echo "warm-up: 5 pings"
send "ot ping $target 16 5 0.5"
sleep 6
send "ot eidcache"
sleep 1
send "ot neighbor table"
sleep 1
echo "who answers:"
summarize | grep -E '^(rloc16|ext MAC|RSSI):' | sed 's/^/  /'

echo "measuring: $count pings, every $interval s"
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

summary="$(summarize)"
{
	echo "=== $label | $(date '+%F %T') | target $target"
	clean_output
	echo "--- summary"
	echo "$summary"
	echo
} >>"$log"

echo "--- summary"
echo "$summary"
echo "(full output appended to $log)"

# One CSV row per point. The last match is taken: the warm-up ping prints a summary line too.
field() {
	clean_output | sed -nE "s/$1/\1/p" | tail -1
}

state="$(field '^(disabled|detached|child|router|leader) *$')"
txpower="$(field '^(-?[0-9]+) dBm *$')"
sent="$(field '^ *([0-9]+) packets transmitted.*')"
received="$(field '.*transmitted, ([0-9]+) packets received.*')"
loss="$(field '.*Packet loss = ([0-9.]+)%.*')"
rtt_avg="$(field '.*min\/avg\/max = [0-9.]+\/([0-9.]+)\/.*')"
[[ "${received:-0}" != 0 ]] || rtt_avg="" # no replies: the only RTT in the output is the warm-up's
tx_total="$(field '^ *TxTotal: ([0-9]+).*')"
tx_retry="$(field '^ *TxRetry: ([0-9]+).*')"
ext="$(sed -nE 's/^ext MAC: ([0-9a-f]{16}) .*/\1/p' <<<"$summary")"
rssi="$(sed -nE 's/^RSSI: +(-?[0-9]+) dBm.*/\1/p' <<<"$summary")"

[[ -s "$csv" ]] ||
	echo "time,label,y_state,txpower_dbm,sent,received,loss_pct,rtt_avg_ms,avg_rssi_dbm,tx_total,tx_retry,x_ext_mac" >"$csv"
echo "$(date '+%F %T'),\"${label//\"/\"\"}\",$state,$txpower,$sent,$received,$loss,$rtt_avg,$rssi,$tx_total,$tx_retry,$ext" >>"$csv"
echo "TX power: ${txpower:-?} dBm, Y is ${state:-?} (row added to $csv)"
