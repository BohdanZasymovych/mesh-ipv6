#!/usr/bin/env bash
# Manage thread.dataset: the Thread network settings that scripts/build.sh builds into every board.
# The whole team must use the same file, so create it once and share it privately.
# It contains the network key: it is gitignored, do not commit or post it.
#
# Usage: scripts/dataset.sh new          # generate a random network (no hardware needed)
#        scripts/dataset.sh import HEX   # use a dataset someone sent you (hex from `ot dataset active -x`)
#        scripts/dataset.sh show         # print the file and its network name
set -euo pipefail
source "$(dirname "$0")/lib.sh"
print_help_if_asked "$@"

rand_hex() { openssl rand -hex "$1"; }

# Same TLV layout as `ot dataset init new` (OpenThread defaults for timestamp, mask and policy).
generate() {
	local channel
	channel="$(printf '%04x' "$THREAD_CHANNEL")"
	printf '%s' \
		"0e08000000000001000" "0" \
		"000300${channel}" \
		"3506000407fff800" \
		"0208$(rand_hex 8)" \
		"0708fd$(rand_hex 7)" \
		"0510$(rand_hex 16)" \
		"03084d65736849507636" \
		"0102$(rand_hex 2)" \
		"0410$(rand_hex 16)" \
		"0c0402a0f7f8"
	echo
}

check() { [[ "$1" =~ ^([0-9a-fA-F]{2})+$ ]] || die "not a hex string"; }

show() {
	[[ -s "$DATASET_FILE" ]] || die "no ${DATASET_FILE#"$REPO_ROOT"/}. Run: scripts/dataset.sh new"
	local hex name
	hex="$(tr -d '[:space:]' <"$DATASET_FILE")"
	name="$(grep -oE '0308[0-9a-f]{16}' <<<"$hex" | head -1 | cut -c5- | xxd -r -p || true)"
	info "$DATASET_FILE (secret)"
	echo "network name: ${name:-?}"
	echo "dataset:      $hex"
}

save() {
	[[ ! -e "$DATASET_FILE" ]] || {
		warn "${DATASET_FILE#"$REPO_ROOT"/} already exists. Boards built with it would leave their network."
		read -r -p "Replace it? [y/N] " answer
		[[ "$answer" == [yY] ]] || exit 1
	}
	(umask 077 && printf '%s\n' "$1" >"$DATASET_FILE")
	info "Saved ${DATASET_FILE#"$REPO_ROOT"/}. Rebuild and reflash the boards with scripts/build.sh"
}

case "${1:-}" in
new) save "$(generate)" ;;
import)
	[[ -n "${2:-}" ]] || die "usage: scripts/dataset.sh import HEX"
	check "$2"
	save "$2"
	;;
show) show ;;
*) die "usage: scripts/dataset.sh new | import HEX | show" ;;
esac
