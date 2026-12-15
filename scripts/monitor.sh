#!/usr/bin/env bash
# Show the Thread mesh topology reported by the monitor board (ot-node built with extra_conf/monitor.conf).
# Starts monitor/monitor.py; open http://localhost:8000 in a browser.
#
# Usage: scripts/monitor.sh [--port PORT] [--record FILE] [--replay FILE [--speed N]]
#   scripts/monitor.sh --record mesh.jsonl     also save everything received
#   scripts/monitor.sh --replay mesh.jsonl     play back a recording, no board needed
set -euo pipefail
source "$(dirname "$0")/lib.sh"
print_help_if_asked "$@"

# Live mode reads the board with pyserial; replay does not need it
if [[ " $* " != *" --replay "* ]]; then
	python3 -c 'import serial' 2>/dev/null || die "pyserial missing. Install it: sudo apt install python3-serial"
fi
exec python3 "$REPO_ROOT/monitor/monitor.py" "$@"
