#!/usr/bin/env bash
# Show the Thread radio traffic in Wireshark (or save it to a pcap file).
# Needs a second board flashed with ot-rcp (scripts/flash.sh ot-rcp) as the sniffer: the
# Border Router's own RCP is busy with OTBR. The first run installs pyspinel into build/sniffer-venv.
#
# Usage: scripts/sniffer.sh [--port PORT] [--channel N] [--write FILE.pcap] [-- SNIFFER_ARGS]
#        scripts/sniffer.sh --key    print the network key to enter in Wireshark (see docs/sniffer.md)
#   --port     serial port of the sniffer board (default: SNIFFER_DEVICE from .env, else the only
#              Thread_Co-Processor that is not RCP_DEVICE)
#   --channel  Thread channel (default THREAD_CHANNEL, 25)
#   --write    save to a file instead of opening Wireshark
#   --         pass the rest to pyspinel's sniffer.py (e.g. -- --rssi)
set -euo pipefail
source "$(dirname "$0")/lib.sh"
print_help_if_asked "$@"

VENV="$REPO_ROOT/build/sniffer-venv"
port="${SNIFFER_DEVICE:-}" channel="$THREAD_CHANNEL" out="" extra=()

# network_key: the 16-byte network key from DATASET_FILE (TLV type 5), as hex.
network_key() {
	[[ -s "$DATASET_FILE" ]] || die "$DATASET_FILE not found. Run scripts/thread-form.sh or scripts/dataset.sh new"
	python3 -I -c '
import sys
b = bytes.fromhex(sys.stdin.read().strip())
i = 0
while i + 2 <= len(b):
    t, n = b[i], b[i + 1]
    if t == 5 and n == 16:
        print(b[i + 2:i + 2 + n].hex())
        sys.exit(0)
    i += 2 + n
sys.exit("no network key in the dataset")
' <"$DATASET_FILE"
}

while [[ $# -gt 0 ]]; do
	case "$1" in
	--port) port="${2:?--port needs a value}"; shift 2 ;;
	--channel) channel="${2:?--channel needs a value}"; shift 2 ;;
	--write) out="${2:?--write needs a value}"; shift 2 ;;
	--key) network_key; exit 0 ;;
	--) shift; extra=("$@"); break ;;
	*) die "unknown option '$1' (see --help)" ;;
	esac
done

# Sniffer board: a Thread_Co-Processor port other than the Border Router's
if [[ -z "$port" ]]; then
	own="$(readlink -f "${RCP_DEVICE:-/nonexistent}" 2>/dev/null || true)"
	found=()
	for p in /dev/serial/by-id/*Thread_Co-Processor*-if00; do
		[[ -e "$p" && "$(readlink -f "$p")" != "$own" ]] && found+=("$p")
	done
	case ${#found[@]} in
	1) port="${found[0]}" ;;
	0) die "no sniffer board found. Flash a second board with ot-rcp (scripts/flash.sh ot-rcp), or pass --port" ;;
	*) die "several sniffer boards found, pick one with --port: ${found[*]}" ;;
	esac
fi
# A bare name from ls /dev/serial/by-id is fine too
[[ -e "$port" || ! -e "/dev/serial/by-id/$port" ]] || port="/dev/serial/by-id/$port"
[[ -e "$port" ]] || die "port $port not found"

if [[ ! -x "$VENV/bin/sniffer.py" ]]; then
	info "Installing pyspinel into ${VENV#"$REPO_ROOT"/} (once)"
	python3 -m venv "$VENV" || die "python3 venv missing: sudo apt install python3-venv"
	"$VENV/bin/pip" install -q pyspinel==1.0.3
fi

sniff=("$VENV/bin/python" "$VENV/bin/sniffer.py" -u "$port" -b 1000000 -c "$channel" --crc --no-reset "${extra[@]}")

if [[ -n "$out" ]]; then
	info "Sniffing channel $channel on $port into $out (Ctrl+C to stop)"
	exec "${sniff[@]}" >"$out"
fi

command -v wireshark >/dev/null || die "wireshark not found: sudo apt install wireshark"
mkdir -p -m 700 "$LOG_DIR"
save="$LOG_DIR/sniffer-$(date +%Y%m%d-%H%M%S).pcap"
info "Sniffing channel $channel on $port. In Wireshark, set the network key once (scripts/sniffer.sh --key, docs/sniffer.md)"
info "Also saved to ${save#"$REPO_ROOT"/}. Do not use Reload (Ctrl+R) in the live window: it breaks the pipe. Open the file instead"
"${sniff[@]}" | tee "$save" | wireshark -k -i -
