#!/bin/sh
set -eu

# Run the authentic INTRO/FILEPLAY/CAPPO chain without DOSBox-X debugger mode.
# A temporary guest TSR queues the original INTRO BIOS keys and stays resident
# through startup; all original Captive data remains in its local data folder.
data_dir=${1:?usage: $0 CAPTIVE_DATA_DIR}
profile_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
repo_root=$(CDPATH= cd -- "$profile_dir/.." && pwd)
profile="$profile_dir/dosbox-x-captive.conf"
dosbox_x_bin=${DOSBOX_X_BIN:-}
read_only=${CAPPO_DOSBOX_READ_ONLY:-0}
intro_delay_ticks=${CAPPO_INTRO_DELAY_TICKS:-600}

case "$read_only" in
    0) mount_c="mount c $data_dir" ;;
    1) mount_c="mount -ro c $data_dir" ;;
    *) echo "CAPPO_DOSBOX_READ_ONLY must be 0 or 1" >&2; exit 2 ;;
esac

if [ -z "$dosbox_x_bin" ]; then
    if [ -x /opt/homebrew/bin/dosbox-x ]; then
        dosbox_x_bin=/opt/homebrew/bin/dosbox-x
    else
        dosbox_x_bin=$(command -v dosbox-x || true)
    fi
fi

[ -d "$data_dir" ] && [ -f "$data_dir/CAPTIVE.BAT" ] || {
    echo "original Captive data directory with CAPTIVE.BAT is required: $data_dir" >&2
    exit 2
}
[ -f "$profile" ] || { echo "DOSBox-X profile is missing: $profile" >&2; exit 2; }
[ -n "$dosbox_x_bin" ] && [ -x "$dosbox_x_bin" ] || {
    echo "DOSBox-X executable not found; set DOSBOX_X_BIN explicitly" >&2
    exit 2
}
command -v nasm >/dev/null 2>&1 || { echo "nasm is required" >&2; exit 2; }
case "$intro_delay_ticks" in
    ''|*[!0-9]*) echo "CAPPO_INTRO_DELAY_TICKS must be a non-negative integer" >&2; exit 2 ;;
esac
[ "$intro_delay_ticks" -ge 1 ] && [ "$intro_delay_ticks" -le 3600 ] || {
    echo "CAPPO_INTRO_DELAY_TICKS must be between 1 and 3600" >&2
    exit 2
}

case "$data_dir" in
    *[!A-Za-z0-9_./-]*)
        echo "DOSBox mount path contains unsupported shell metacharacters: $data_dir" >&2
        exit 2
        ;;
esac

tmp_dir=$(mktemp -d "${TMPDIR:-/tmp}/opencaptive-intro-normal.XXXXXX")
cleanup() { rm -rf "$tmp_dir"; }
trap cleanup EXIT HUP INT TERM
case "$tmp_dir" in
    *[!A-Za-z0-9_./-]*)
        echo "temporary path contains unsupported DOSBox command characters: $tmp_dir" >&2
        exit 2
        ;;
esac
case "$tmp_dir/" in
    "$repo_root/"*)
        echo "temporary TSR directory must be outside the repository" >&2
        exit 2
        ;;
esac
nasm -w-reloc-abs-word -D "INTRO_DELAY_TICKS=$intro_delay_ticks" \
    -f bin "$profile_dir/captive_dos_intro_probe_tsr.asm" \
    -o "$tmp_dir/INTRO.COM"

echo "Using DOSBox-X: $($dosbox_x_bin -version 2>&1 | sed -n '2p')" >&2
echo "Using local Captive data: $data_dir" >&2
echo "Waiting $intro_delay_ticks guest timer ticks before the first INTRO key." >&2
if [ "$read_only" = 1 ]; then
    echo "The Captive data drive is mounted read-only." >&2
fi
echo "The temporary INTRO.COM is outside the repository and is removed on exit." >&2
"$dosbox_x_bin" -conf "$profile" \
    -c "$mount_c" \
    -c "mount d $tmp_dir" \
    -c "d:" \
    -c "INTRO.COM" \
    -c "c:" \
    -c "CAPTIVE.BAT 1"
