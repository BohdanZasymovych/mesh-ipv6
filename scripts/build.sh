#!/usr/bin/env bash
# Build a firmware image with the nRF Connect SDK (NCS).
# Run it from a shell where `west` works: the NCS v3.4.2 toolchain environment
# (nRF Connect for VS Code terminal, or nrfutil sdk-manager).
# Run scripts/build.sh --help for usage.
set -euo pipefail
source "$(dirname "$0")/lib.sh"

usage() {
	cat <<EOF
Usage: scripts/build.sh [--flash] APP [VARIANT...] [-- CMAKE_ARGS...]

Build APP ($FIRMWARE_APPS) for the nice!nano board.

  VARIANT      adds APP/extra_conf/VARIANT.conf and, if it exists, VARIANT.overlay.
               Each combination is built in its own folder (build/APP-VARIANT...),
               so building a variant does not overwrite the plain build.
  CMAKE_ARGS   passed to CMake after the variants, e.g. -DCONFIG_...=value
  --flash      flash the board right after a successful build (scripts/flash.sh)
  -h, --help   show this help

Examples:
  scripts/build.sh ot-node                   plain mesh node
  scripts/build.sh ot-node monitor           topology monitor board
  scripts/build.sh ot-node monitor debug     monitor with Zephyr logs in the shell
  scripts/build.sh ot-sed low_power
  scripts/build.sh --flash ot-sed low_power  build, then flash a board in UF2 mode
  scripts/build.sh ot-node monitor -- -DCONFIG_OT_NODE_MONITOR_SWEEP_INTERVAL_SEC=20

Then flash with the same words: scripts/flash.sh APP [VARIANT...]

Variants:
EOF
	local app
	for app in $FIRMWARE_APPS; do
		printf '  %-10s %s\n' "$app" "$(list_variants "$app" | paste -sd " " -)"
	done
}

app=""
variants=()
cmake_args=()
flash=0
while (($#)); do
	case "$1" in
	-h | --help)
		usage
		exit 0
		;;
	--flash) flash=1 ;;
	--)
		shift
		cmake_args=("$@")
		break
		;;
	-*) die "unknown option $1 (CMake arguments go after --). See: scripts/build.sh --help" ;;
	*)
		if [[ -z "$app" ]]; then app="$1"; else variants+=("$1"); fi
		;;
	esac
	shift
done

[[ " $FIRMWARE_APPS " == *" $app "* ]] || die "unknown app '${app}'. Usage: scripts/build.sh APP [VARIANT...], see --help"

# Variant -> its .conf and .overlay files (absolute paths, so it does not matter where west runs)
conf_files=()
overlay_files=()
extra_conf="$REPO_ROOT/$app/extra_conf"
for v in "${variants[@]}"; do
	[[ -f "$extra_conf/$v.conf" || -f "$extra_conf/$v.overlay" ]] ||
		die "unknown variant '$v' for $app. Available: $(list_variants "$app" | paste -sd " " -)"
	[[ -f "$extra_conf/$v.conf" ]] && conf_files+=("$extra_conf/$v.conf")
	[[ -f "$extra_conf/$v.overlay" ]] && overlay_files+=("$extra_conf/$v.overlay")
done

variant_args=()
((${#conf_files[@]})) && variant_args+=("-DEXTRA_CONF_FILE=$(IFS=';' && echo "${conf_files[*]}")")
((${#overlay_files[@]})) && variant_args+=("-DEXTRA_DTC_OVERLAY_FILE=$(IFS=';' && echo "${overlay_files[*]}")")

# Every board is built with the team's network (thread.dataset), so it joins on first boot.
# The border router radio (ot-rcp) has no Thread stack of its own.
if [[ "$app" != ot-rcp ]]; then
	if [[ -s "$DATASET_FILE" ]]; then
		variant_args+=("-DCONFIG_MESH_DATASET_HEX=\"$(tr -d '[:space:]' <"$DATASET_FILE")\"")
	else
		warn "No ${DATASET_FILE#"$REPO_ROOT"/}: the board will not join a network by itself. Create or import one with scripts/dataset.sh"
	fi
fi

command -v west >/dev/null || die "west not found. Open the NCS v3.4.2 toolchain environment first (see README)"
[[ -d "$NCS_DIR" ]] || die "NCS not found at $NCS_DIR. Set NCS_DIR in .env"

out="$(build_dir "$app" "${variants[@]}")"
info "Building $app${variants[*]:+ with ${variants[*]}} into ${out#"$REPO_ROOT"/}"

# west only works inside the NCS workspace. Sources and build output stay in this repo.
# The user's CMake arguments come last, so they override the variants.
cd "$NCS_DIR"
west build -p always -b "$BOARD" -d "$out" "$REPO_ROOT/$app" -- "${variant_args[@]}" "${cmake_args[@]}"
if ((flash)); then
	exec "$REPO_ROOT/scripts/flash.sh" "$app" "${variants[@]}"
fi
info "Built. Flash with: scripts/flash.sh $app${variants[*]:+ ${variants[*]}}"
