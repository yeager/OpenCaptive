#!/bin/sh
set -eu

# Real-data-only CAPPO guest-I/O mouse probe. A temporary TSR emits DOSBox-X
# integration-device events from the guest timer while CAPPO is running; it
# never writes CAPPO memory. This does not claim physical mouse parity.
data_dir=${1:?usage: $0 DATA_DIR [build_dir] [mouse_dx] [mouse_dy]}
build_dir=${2:-build}
delta_x=${3:-40}
delta_y=${4:-20}
pointer_x=${CAPPO_MOUSE_POINTER_X:-}
pointer_y=${CAPPO_MOUSE_POINTER_Y:-}
[ -f "$data_dir/CAPTIVE.BAT" ] || { echo "original Captive data required" >&2; exit 2; }
command -v expect >/dev/null 2>&1 || { echo "expect is required" >&2; exit 2; }
command -v dosbox-x >/dev/null 2>&1 || { echo "DOSBox-X is required" >&2; exit 2; }
command -v nasm >/dev/null 2>&1 || { echo "nasm is required" >&2; exit 2; }
[ -x "$build_dir/captive_runtime_render" ] || { echo "missing runtime renderer" >&2; exit 2; }
python3 - "$delta_x" "$delta_y" <<'PY'
import re
import sys
for value in sys.argv[1:]:
    if not re.fullmatch(r"-?[0-9]+", value) or not -127 <= int(value) <= 127:
        raise SystemExit("mouse dx/dy must be integers in -127..127")
PY
if [ -n "$pointer_x$pointer_y" ]; then
    [ -n "$pointer_x" ] && [ -n "$pointer_y" ] || {
        echo "CAPPO_MOUSE_POINTER_X and CAPPO_MOUSE_POINTER_Y must be set together" >&2
        exit 2
    }
    python3 - "$pointer_x" "$pointer_y" <<'PY'
import re
import sys
# Match tools/dosbox-x-captive.conf's INT 33h coordinate limits. The host
# window is 640x400, but DOSBox-X exposes a 320x200 DOS mouse range here.
limits = (320, 200)
for value, limit in zip(sys.argv[1:], limits):
    if not re.fullmatch(r"[0-9]+", value) or int(value) > limit:
        raise SystemExit("INT 33h mouse position must be within 0..320 by 0..200")
PY
fi

tmp_dir=$(mktemp -d "${TMPDIR:-/tmp}/opencaptive-captive-mouse.XXXXXX")
trap 'rm -rf "$tmp_dir"' EXIT HUP INT TERM
mkdir "$tmp_dir/out"
mkfifo "$tmp_dir/commands"
if [ -n "$pointer_x" ]; then
    nasm -D "MOUSE_DX=$delta_x" -D "MOUSE_DY=$delta_y" \
        -D "MOUSE_POINTER_X=$pointer_x" -D "MOUSE_POINTER_Y=$pointer_y" \
        -f bin tools/captive_dos_mouse_probe_tsr.asm \
        -o "$tmp_dir/MOUSE.COM"
else
    nasm -D "MOUSE_DX=$delta_x" -D "MOUSE_DY=$delta_y" \
        -f bin tools/captive_dos_mouse_probe_tsr.asm \
        -o "$tmp_dir/MOUSE.COM"
fi
CAPPO_MOUSE_PROBE_TSR="$tmp_dir/MOUSE.COM" CAPPO_TRACE_MOUSE=1 \
CAPPO_TRACE_92CE=1 expect tools/captive_dosbox_sequence.expect \
    "$data_dir" - 240 "$tmp_dir/out" 8 \
    "$tmp_dir/commands" >"$tmp_dir/session.log" 2>&1 &
harness_pid=$!
exec 3>"$tmp_dir/commands"
while [ ! -s "$tmp_dir/out/MEMDUMP.BIN" ]; do
    kill -0 "$harness_pid" 2>/dev/null || { cat "$tmp_dir/session.log" >&2; exit 1; }
    sleep 1
done

cp "$tmp_dir/out/MEMDUMP.BIN" "$tmp_dir/start.bin"
send_and_capture() {
    command=$1
    marker=$2
    name=${3:-$command}
    printf '%s\n' "$command" >&3
    while ! rg -q "$marker" "$tmp_dir/session.log"; do
        kill -0 "$harness_pid" 2>/dev/null || { cat "$tmp_dir/session.log" >&2; exit 1; }
        sleep 1
    done
    cp "$tmp_dir/out/MEMDUMP.BIN" "$tmp_dir/$name.bin"
}
send_and_capture WAIT:90 "CAPPO mouse wait checkpoint 1" mouse_x
send_and_capture WAIT:20 "CAPPO mouse wait checkpoint 2" mouse_y
send_and_capture WAIT:20 "CAPPO mouse wait checkpoint 3" button_down
send_and_capture WAIT:20 "CAPPO mouse wait checkpoint 4" button_up
printf 'quit\n' >&3
exec 3>&-
wait "$harness_pid" || true
rg 'CAPPO mouse observation' "$tmp_dir/session.log" >&2 || true

# Report the candidate CS-relative pointer words for analysis. They are not
# treated as the pointer source until their storage is authenticated against
# CAPPO's input routine and normal interactive mouse behavior.
python3 - "$tmp_dir" "$delta_x" "$delta_y" "$pointer_x" "$pointer_y" <<'PY'
from pathlib import Path
import re
import struct
import sys

root = Path(sys.argv[1])
delta_x, delta_y = int(sys.argv[2]), int(sys.argv[3])
pointer_x = int(sys.argv[4]) if sys.argv[4] else None
pointer_y = int(sys.argv[5]) if sys.argv[5] else None
log = (root / "session.log").read_text(errors="replace")
matches = re.findall(
    r"CAPPO mouse observation \(WAIT:[0-9]+\): CS=([0-9A-Fa-f]+) DS=([0-9A-Fa-f]+)",
    log)
if matches:
    cs_segment, observed_ds = (int(value, 16) for value in matches[-1])
else:
    # Current DOSBox-X versions print EV registers as an ordered value list,
    # e.g. "LOG: 0891 4404 16D0 ..." for EV CS IP DS AX BX CX DX SI DI.
    # Keep accepting the older labelled format above for other versions.
    positional = re.findall(
        r"CAPPO mouse observation \(WAIT:[0-9]+\):\s*(?:LOG:\s*)?"
        r"([0-9A-Fa-f]{1,4})\s+([0-9A-Fa-f]{1,4})\s+"
        r"([0-9A-Fa-f]{1,4})(?:\s|$)", log)
    if not positional:
        print("DOSBox-X did not return positional or labelled CAPPO CS/DS registers:",
              file=sys.stderr)
        for line in log.splitlines():
            if "CAPPO mouse observation" in line:
                print(line, file=sys.stderr)
        raise SystemExit(1)
    cs_segment = int(positional[-1][0], 16)
    observed_ds = int(positional[-1][2], 16)
if not matches and not positional:
    raise SystemExit("live CAPPO CS was not reported after guest-timer input")
# CAPPO's active Mission 0001 DGROUP is exactly 0x0E3F paragraphs after CS.
# The observed DS in EV can be a temporary video-work segment at the sample IP.
ds_segment = cs_segment + 0x0E3F
if ds_segment > 0xFFFF:
    raise SystemExit("derived CAPPO navigation DS overflows a real-mode segment")
base = cs_segment * 16 + 0x1C
ds_base = ds_segment * 16
memory_marker = b"OCMOUSE1"
print(f"CAPPO navigation DS derived from active CS: {ds_segment:04X} (EV DS ended at {observed_ds:04X})", file=sys.stderr)
snapshots = ("start", "mouse_x", "mouse_y", "button_down", "button_up")
expected_masks = {"start": 0, "mouse_x": 1, "mouse_y": 3,
                  "button_down": 7, "button_up": 15}
transforms = {}
for name in snapshots:
    image = (root / f"{name}.bin").read_bytes()
    if len(image) != 0x100000:
        raise SystemExit(f"incomplete local dump: {name}")
    x, y = struct.unpack_from("<HH", image, base)
    print(f"CAPPO CS:{cs_segment:04X}:001C/001E observation ({name}): {x},{y}", file=sys.stderr)
    hits = [m.start() for m in re.finditer(memory_marker, image)]
    if len(hits) != 1:
        raise SystemExit(f"expected one diagnostic TSR marker in {name} dump, found {len(hits)}")
    timer_ticks = struct.unpack_from("<H", image, hits[0] - 2)[0]
    probe_state = image[hits[0] + len(memory_marker)]
    print(f"guest mouse TSR ({name}): timer_ticks={timer_ticks} sent_mask=0x{probe_state:02X}", file=sys.stderr)
    int33_buttons, int33_x, int33_y = struct.unpack_from(
        "<HHH", image, hits[0] + len(memory_marker) + 1)
    if pointer_x is not None:
        print(f"DOS INT 33h function 3 ({name}): buttons=0x{int33_buttons:04X} "
              f"position=({int33_x},{int33_y})", file=sys.stderr)
        if name in ("button_down", "button_up") and not (int33_buttons & 1):
            raise SystemExit(f"DOS INT 33h did not report left button held at {name}")
        if name in ("button_down", "button_up") and \
                (int33_x != pointer_x or int33_y != pointer_y):
            raise SystemExit(f"DOS INT 33h returned ({int33_x},{int33_y}), "
                             f"expected ({pointer_x},{pointer_y}) at {name}")
    expected = expected_masks[name]
    if probe_state != expected:
        raise SystemExit(f"guest mouse TSR {name} mask 0x{probe_state:02X}, expected 0x{expected:02X}")
    transform = struct.unpack_from("<HHHH", image, ds_base + 0x92DA)
    transforms[name] = transform
    event_word = struct.unpack_from("<H", image, ds_base + 0x92CE)[0]
    discovery_mask = struct.unpack_from("<H", image, ds_base + 0x92F2)[0]
    landing = struct.unpack_from("<HH", image, ds_base + 0x92E6)
    print(f"CAPPO DS:{ds_segment:04X} ({name}): nav={transform} "
          f"event=0x{event_word:04X} discovery=0x{discovery_mask:04X} "
          f"landing={landing}", file=sys.stderr)
if pointer_x is not None:
    print(f"CAPPO INT 33h pointer request: ({pointer_x},{pointer_y}) "
          "in DOS mouse coordinates", file=sys.stderr)
if (delta_x, delta_y) == (40, 20) and pointer_x is None:
    if not (transforms["start"] == transforms["mouse_x"] == transforms["mouse_y"]):
        raise SystemExit("CAPPO map transform changed before the injected mouse click")
    if transforms["button_down"] == transforms["mouse_y"]:
        raise SystemExit("CAPPO did not change its map transform after guest mouse button-down")
    if transforms["button_up"] != transforms["button_down"]:
        raise SystemExit("CAPPO map transform changed again on mouse button-up")
    print("CAPPO changed the original navigation transform at guest mouse button-down", file=sys.stderr)
elif pointer_x is not None:
    if not (transforms["start"] == transforms["mouse_x"] == transforms["mouse_y"]):
        raise SystemExit("CAPPO map transform changed before the positioned mouse click")
    print("CAPPO positioned-pointer click checkpoint captured; interpret the "
          "pointer, event, discovery, and landing fields above", file=sys.stderr)
PY

for name in start mouse_x mouse_y button_down button_up; do
    [ "$(wc -c < "$tmp_dir/$name.bin" | tr -d ' ')" -eq 1048576 ] || exit 1
done

changed=0
for name in mouse_x mouse_y button_down button_up; do
    if ! cmp "$tmp_dir/start.bin" "$tmp_dir/$name.bin" >/dev/null 2>&1; then
        changed=$((changed + 1))
    fi
done
if [ "$delta_x" -eq 40 ] && [ "$delta_y" -eq 20 ] && [ -z "$pointer_x" ]; then
    echo "CAPPO guest-I/O mouse input verified ($changed runtime dumps changed); physical mouse parity remains unverified"
else
    echo "CAPPO guest-I/O mouse target probe completed at delta ($delta_x,$delta_y); physical mouse parity remains unverified"
fi
