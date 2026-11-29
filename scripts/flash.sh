#!/usr/bin/env bash
# Copy a built firmware image to a board in UF2 bootloader mode.
# Finds the NICENANO drive wherever the distro mounts it
# (/media/$USER on Ubuntu and Pop!_OS, /run/media/$USER on Fedora and Arch).
#
# Usage: scripts/flash.sh APP [VARIANT...]   (the same words as for scripts/build.sh)
#   e.g. scripts/flash.sh ot-node monitor
set -euo pipefail
source "$(dirname "$0")/lib.sh"

case "${1:-}" in
-h | --help)
	echo "Usage: scripts/flash.sh APP [VARIANT...]"
	echo "Flash the build made by scripts/build.sh with the same APP and VARIANTs ($FIRMWARE_APPS)."
	echo "Example: scripts/flash.sh ot-node monitor"
	exit 0
	;;
esac

app="${1:-}"
[[ " $FIRMWARE_APPS " == *" $app "* ]] || die "unknown app '${app}'. Usage: scripts/flash.sh APP [VARIANT...]"
shift
variants=("$@")
out="$(build_dir "$app" "${variants[@]}")"

uf2=""
# <build>/<app>/... with sysbuild (the NCS default), <build>/... without
for f in "$out/$app/zephyr/zephyr.uf2" "$out/zephyr/zephyr.uf2"; do
	if [[ -f "$f" ]]; then
		uf2="$f"
		break
	fi
done
[[ -n "$uf2" ]] || die "no firmware in ${out#"$REPO_ROOT"/}. Build it first: scripts/build.sh $app${variants[*]:+ ${variants[*]}}"

find_drive() {
	local dev=/dev/disk/by-label/NICENANO
	# Not every desktop mounts it automatically
	if [[ -e "$dev" ]] && ! findmnt -rn -S LABEL=NICENANO >/dev/null; then
		udisksctl mount -b "$dev" >/dev/null 2>&1 || true
	fi
	findmnt -rn -S LABEL=NICENANO -o TARGET 2>/dev/null | head -1 || true
}

drive="$(find_drive)"
if [[ -z "$drive" ]]; then
	info "Double-tap RST to GND on the board. Waiting for the NICENANO drive..."
	for _ in $(seq 1 30); do
		sleep 1
		drive="$(find_drive)"
		[[ -n "$drive" ]] && break
	done
fi
[[ -n "$drive" ]] ||
	die "NICENANO drive not found. If it shows up but is not mounted: udisksctl mount -b /dev/disk/by-label/NICENANO"

info "Copying $(basename "$uf2") to $drive"
cp "$uf2" "$drive/"
sync 2>/dev/null || true # the drive may already be gone
info "Done. The board reboots into the new firmware."
