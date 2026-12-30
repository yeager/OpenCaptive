#!/bin/sh
set -eu

data_dir=${1:?usage: $0 CAPTIVE_DATA_DIR_OR_ROOT [build_dir]}
build_dir=${2:-build}
app="$build_dir/opencaptive"

if [ ! -x "$app" ]; then
    echo "missing OpenCaptive executable: $app" >&2
    exit 2
fi
if [ ! -d "$data_dir" ]; then
    echo "Captive data directory does not exist: $data_dir" >&2
    exit 2
fi

test_home=$(mktemp -d "${TMPDIR:-/tmp}/opencaptive-continue.XXXXXX")
cleanup() {
    rm -rf "$test_home"
}
trap cleanup EXIT HUP INT TERM

# The probe restart scenario deliberately leaves a resumable dungeon save.
# The comprehensive verifier also covers transit and other save locations.
echo "Running the native probe save flow with an isolated home directory"
HOME="$test_home" OPEN_CAPTIVE_SAVE_DIR="$test_home" OPEN_CAPTIVE_ISOLATED_FLOW_CHECK=1 OPEN_CAPTIVE_PROBE_RESTART_CHECK=1 \
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
    "$app" --data "$data_dir" --captive-flow-check

echo "Starting a fresh process and selecting Continue from that save"
HOME="$test_home" OPEN_CAPTIVE_SAVE_DIR="$test_home" OPEN_CAPTIVE_ISOLATED_FLOW_CHECK=1 OPEN_CAPTIVE_PROBE_RESTART_CHECK=1 \
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
    "$app" --data "$data_dir" --captive-continue-check

echo "Captive save/resume across process restart verified; temporary profile removed"
