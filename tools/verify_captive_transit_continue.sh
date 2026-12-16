#!/bin/sh
set -eu

data_dir=${1:?usage: $0 CAPTIVE_DATA_DIR [build_dir]}
build_dir=${2:-build}
app="$build_dir/opencaptive"
[ -x "$app" ] && [ -d "$data_dir" ] || {
    echo "A built OpenCaptive and local Captive data are required" >&2
    exit 2
}

test_home=$(mktemp -d "${TMPDIR:-/tmp}/opencaptive-transit.XXXXXX")
trap 'rm -rf "$test_home"' EXIT

export HOME="$test_home" OPEN_CAPTIVE_SAVE_DIR="$test_home"
export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy OPEN_CAPTIVE_TRANSIT_CHECK=1
"$app" --data "$data_dir" --captive-flow-check
"$app" --data "$data_dir" --captive-continue-check
echo "Native transit save, restart, orbit and landing verified"
