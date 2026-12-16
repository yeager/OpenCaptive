#!/bin/sh
set -eu

# Verify native scale-8 point panning against two frames from one real CAPPO
# session. Dumps and decoded media remain in a private temporary directory.
data_dir=${1:?usage: $0 CAPTIVE_DATA_DIR [build_dir]}
build_dir=${2:-build}
reference_dir=${CAPTIVE_REFERENCE_DIR:-"$data_dir/reference-frames"}
[ -f "$data_dir/CAPTIVE.BAT" ] || {
    echo "original Captive data directory with CAPTIVE.BAT is required: $data_dir" >&2
    exit 2
}
[ -x "$build_dir/captive_holamap_pan_check" ] || {
    echo "missing captive_holamap_pan_check: $build_dir" >&2
    exit 2
}
[ -x "$build_dir/captive_navigation_exe_check" ] || {
    echo "missing captive_navigation_exe_check: $build_dir" >&2
    exit 2
}
command -v expect >/dev/null 2>&1 || { echo "expect is required" >&2; exit 2; }
command -v dosbox-x >/dev/null 2>&1 || { echo "DOSBox-X is required" >&2; exit 2; }
export CAPPO_DOSBOX_READ_ONLY=1

tmp_dir=$(mktemp -d "${TMPDIR:-/tmp}/opencaptive-holamap-pan.XXXXXX")
trap 'status=$?; trap - EXIT HUP INT TERM; if [ -n "${harness_pid:-}" ] && kill -0 "$harness_pid" 2>/dev/null; then printf "quit\n" >&3 2>/dev/null || true; exec 3>&- 2>/dev/null || true; wait "$harness_pid" 2>/dev/null || true; fi; rm -rf "$tmp_dir"; exit "$status"' EXIT HUP INT TERM
mkdir "$tmp_dir/out"
mkfifo "$tmp_dir/commands"
expect tools/captive_dosbox_sequence.expect "$data_dir" - 240 \
    "$tmp_dir/out" 8 "$tmp_dir/commands" >"$tmp_dir/session.log" 2>&1 &
harness_pid=$!
exec 3<>"$tmp_dir/commands"

for _ in $(seq 1 120); do
    if rg -q 'CAPPO live FIFO ready' "$tmp_dir/session.log" 2>/dev/null; then break; fi
    kill -0 "$harness_pid" 2>/dev/null || {
        cat "$tmp_dir/session.log" >&2
        echo "CAPPO startup harness exited early" >&2
        exit 1
    }
    sleep 0.5
done
[ -f "$tmp_dir/out/MEMDUMP.BIN" ] || {
    cat "$tmp_dir/session.log" >&2
    echo "CAPPO startup did not produce a memory dump" >&2
    exit 1
}

wait_for_changed_dump() {
    dump=$1
    previous=$2
    previous_hash=$(shasum -a 256 "$previous" | awk '{print $1}')
    stable_hash=
    stable_count=0
    for _ in $(seq 1 120); do
        if [ -f "$dump" ] && [ "$(wc -c < "$dump" | tr -d ' ')" -eq 1048576 ]; then
            current_hash=$(shasum -a 256 "$dump" | awk '{print $1}')
            if [ "$current_hash" != "$previous_hash" ]; then
                if [ "$current_hash" = "$stable_hash" ]; then
                    stable_count=$((stable_count + 1))
                    [ "$stable_count" -ge 2 ] && return 0
                else
                    stable_hash=$current_hash
                    stable_count=0
                fi
            else
                stable_hash=
                stable_count=0
            fi
        fi
        sleep 0.25
    done
    echo "CAPPO did not produce a changed complete runtime dump" >&2
    return 1
}

# Wait for the opening frame, then preserve it before sending one real left-arrow
# scan through DOSBox-X's AT keyboard controller and CAPPO's IRQ1 path.
cp "$tmp_dir/out/MEMDUMP.BIN" "$tmp_dir/before-opening-frame.BIN"
printf 'WAIT:8\n' >&3
wait_for_changed_dump "$tmp_dir/out/MEMDUMP.BIN" \
    "$tmp_dir/before-opening-frame.BIN"
cp "$tmp_dir/out/MEMDUMP.BIN" "$tmp_dir/opening.BIN"
"$build_dir/captive_navigation_exe_check" "$data_dir/CAPPO.EXE" \
    "$tmp_dir/opening.BIN" 1663
cp "$tmp_dir/opening.BIN" "$tmp_dir/before-pan.BIN"
printf '4B\n' >&3
wait_for_changed_dump "$tmp_dir/out/MEMDUMP.BIN" "$tmp_dir/before-pan.BIN"
cp "$tmp_dir/out/MEMDUMP.BIN" "$tmp_dir/panned.BIN"
"$build_dir/captive_navigation_exe_check" "$data_dir/CAPPO.EXE" \
    "$tmp_dir/panned.BIN" 1663

"$build_dir/captive_holamap_pan_check" "$data_dir/CAPPO.EXE" \
    "$tmp_dir/opening.BIN" "$tmp_dir/panned.BIN" \
    "$reference_dir/holamap-initial.png" 1663
