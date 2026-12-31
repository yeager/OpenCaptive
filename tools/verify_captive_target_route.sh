#!/bin/sh
set -eu

# Real-data-only CAPPO route check. It authenticates the initial target frame,
# delivers keypad 7 through the normal live FIFO, and checks the internal point
# lookup. Arrival and LAND remain separate runtime states.
# Failed-run diagnostics are removed unless CAPPO_KEEP_FAILED_TEMP=1 is set.
data_dir=${1:?usage: $0 DATA_DIR_OR_OPENCAPTIVE_ROOT [build_dir] [transit_ticks] [orbit_sweep_ticks]}
build_dir=${2:-build}
reference_dir=${CAPTIVE_REFERENCE_DIR:-"$data_dir/reference-frames"}
# The DOS directory may be nested below the data root. Frame verification
# needs the root containing reference-frames, even after the mount path is
# resolved to the directory containing CAPTIVE.BAT.
verification_data_dir=$data_dir
if [ "$(basename "$reference_dir")" = reference-frames ] && [ -d "$reference_dir" ]; then
    verification_data_dir=$(dirname "$reference_dir")
fi
transit_ticks=${3:-0}
orbit_sweep_ticks=${4:-0}
repeat_route_ticks=${CAPPO_PROBE_REPEAT_ROUTE_AFTER_PHASE6_TICKS:-0}
orbit_mouse_ticks=${CAPPO_PROBE_ORBIT_MOUSE_TICKS:-0}
route_point_index=${CAPPO_ROUTE_POINT_INDEX:-1}
unselected_land_probe_ticks=${CAPPO_PROBE_ORBIT_LAND_TICKS:-0}
post_land_ticks=${CAPPO_POST_LAND_TICKS:-1920}
post_land_scans=${CAPPO_PROBE_POST_LAND_SCANS:-}
post_land_hwscans=${CAPPO_PROBE_POST_LAND_HWSCANS:-}
post_land_mouse=${CAPPO_PROBE_POST_LAND_MOUSE:-}
post_land_steps=${CAPPO_PROBE_POST_LAND_STEPS:-}
post_scan_ticks=${CAPPO_POST_SCAN_TICKS:-8}
post_land_scan_ticks=${CAPPO_POST_LAND_SCAN_TICKS:-$post_scan_ticks}
post_land_scan_timeout=${CAPPO_POST_LAND_SCAN_TIMEOUT_SECONDS:-150}
probe_orbit_scans_batch=${CAPPO_PROBE_ORBIT_SCANS_BATCH:-0}
script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
repo_root=$(CDPATH= cd -- "$script_dir/.." && pwd)
navigation_ds=${CAPPO_NAVIGATION_DS:-}
source_bank=${CAPPO_SOURCE_BANK:-}
trace_mouse_dispatch=${CAPPO_TRACE_MOUSE_DISPATCH:-${CAPPO_TRACE_MOUSE_HITTEST:-0}}
trace_mouse_dispatch_offset=${CAPPO_TRACE_MOUSE_DISPATCH_OFFSET:-DC42}
trace_gm_exec=${CAPPO_TRACE_GM_EXEC:-0}
trace_exec_int=${CAPPO_TRACE_EXEC_INT:-0}
trace_landing_transition=${CAPPO_TRACE_LANDING_TRANSITION:-0}
landing_transition_offset=${CAPPO_LANDING_TRANSITION_OFFSET:-E240}
gm_exec_offset=${CAPPO_GM_EXEC_OFFSET:-CA36}
gm_exec_cs=${CAPPO_GM_EXEC_CS:-0824}
keep_failed_temp=${CAPPO_KEEP_FAILED_TEMP:-0}
require_landing=${CAPPO_REQUIRE_LANDING:-0}
case "${CAPPO_COMPARE_LANDED_WALK:-0}" in
    0) ;;
    1)
        if [ "$require_landing" != 1 ] || [ -z "${CAPPO_PROBE_LANDED_SCANS:-}" ]; then
            echo "CAPPO_COMPARE_LANDED_WALK requires CAPPO_REQUIRE_LANDING=1 and landed scans" >&2
            exit 2
        fi
        ;;
    *) echo "CAPPO_COMPARE_LANDED_WALK must be 0 or 1" >&2; exit 2 ;;
esac
case "$require_landing" in
    0|1) ;;
    *) echo "CAPPO_REQUIRE_LANDING must be 0 or 1" >&2; exit 2 ;;
esac
# A strict landing check needs the original DDEF marker selected at orbit.
# Keep an explicit caller choice intact for diagnostic experiments.
if [ "$require_landing" -eq 1 ] && [ -z "${CAPPO_PROBE_ORBIT_PROJECTED+x}" ]; then
    CAPPO_PROBE_ORBIT_PROJECTED=1
    export CAPPO_PROBE_ORBIT_PROJECTED
fi
case "$keep_failed_temp" in
    0|1) ;;
    *) echo "CAPPO_KEEP_FAILED_TEMP must be 0 or 1" >&2; exit 2 ;;
esac
if [ -n "${CAPPO_MOUSE_PROBE_TSR:-}" ] &&
   [ -z "${CAPPO_TRACE_REGISTERS:-}" ]; then
    CAPPO_TRACE_REGISTERS=1
fi
export CAPPO_TRACE_REGISTERS

case "$trace_gm_exec" in
    0|1) ;;
    *) echo "CAPPO_TRACE_GM_EXEC must be 0 or 1" >&2; exit 2 ;;
esac
case "$trace_exec_int" in
    0|1) ;;
    *) echo "CAPPO_TRACE_EXEC_INT must be 0 or 1" >&2; exit 2 ;;
esac
case "$trace_landing_transition" in
    0|1) ;;
    *) echo "CAPPO_TRACE_LANDING_TRANSITION must be 0 or 1" >&2; exit 2 ;;
esac
case "$probe_orbit_scans_batch" in
    0|1) ;;
    *) echo "CAPPO_PROBE_ORBIT_SCANS_BATCH must be 0 or 1" >&2; exit 2 ;;
esac
if [ -n "$post_land_steps" ] &&
   [ -n "$post_land_scans$post_land_hwscans$post_land_mouse" ]; then
    echo "CAPPO_PROBE_POST_LAND_STEPS cannot be combined with the separate post-LAND scan/mouse probes" >&2
    exit 2
fi
case "$gm_exec_offset" in
    [0-9A-Fa-f][0-9A-Fa-f][0-9A-Fa-f][0-9A-Fa-f]) ;;
    *) echo "CAPPO_GM_EXEC_OFFSET must be four hexadecimal digits" >&2; exit 2 ;;
esac
gm_exec_cs_remaining=$gm_exec_cs
while [ -n "$gm_exec_cs_remaining" ]; do
    gm_exec_cs_candidate=${gm_exec_cs_remaining%%,*}
    case "$gm_exec_cs_candidate" in
        [0-9A-Fa-f][0-9A-Fa-f][0-9A-Fa-f][0-9A-Fa-f]) ;;
        *) echo "CAPPO_GM_EXEC_CS must be comma-separated four-digit hexadecimal segments" >&2; exit 2 ;;
    esac
    if [ "$gm_exec_cs_remaining" = "$gm_exec_cs_candidate" ]; then
        break
    fi
    gm_exec_cs_remaining=${gm_exec_cs_remaining#*,}
done
case "$landing_transition_offset" in
    [0-9A-Fa-f][0-9A-Fa-f][0-9A-Fa-f][0-9A-Fa-f]) ;;
    *) echo "CAPPO_LANDING_TRANSITION_OFFSET must be four hexadecimal digits" >&2; exit 2 ;;
esac

case "$transit_ticks" in
    ''|*[!0-9]*) echo "transit_observation_ticks must be a non-negative integer" >&2; exit 2 ;;
esac
case "$orbit_sweep_ticks" in
    ''|*[!0-9]*) echo "orbit_sweep_ticks must be a non-negative integer" >&2; exit 2 ;;
esac
case "$repeat_route_ticks" in
    ''|*[!0-9]*) echo "CAPPO_PROBE_REPEAT_ROUTE_AFTER_PHASE6_TICKS must be a non-negative integer" >&2; exit 2 ;;
esac
case "$orbit_mouse_ticks" in
    ''|*[!0-9]*) echo "CAPPO_PROBE_ORBIT_MOUSE_TICKS must be a non-negative integer" >&2; exit 2 ;;
esac
case "$route_point_index" in
    ''|*[!0-9]*) echo "CAPPO_ROUTE_POINT_INDEX must be an integer from 1 to 150" >&2; exit 2 ;;
esac
if [ "$route_point_index" -lt 1 ] || [ "$route_point_index" -gt 150 ]; then
    echo "CAPPO_ROUTE_POINT_INDEX must be an integer from 1 to 150" >&2
    exit 2
fi
case "${CAPPO_PROBE_REPEAT_ROUTE_AFTER_PHASE6:-0}" in
    0|1) ;;
    *) echo "CAPPO_PROBE_REPEAT_ROUTE_AFTER_PHASE6 must be 0 or 1" >&2; exit 2 ;;
esac
if [ "$transit_ticks" -gt 10000 ]; then
    echo "transit_observation_ticks must not exceed 10000" >&2
    exit 2
fi
if [ "$orbit_sweep_ticks" -gt 5000 ]; then
    echo "orbit_sweep_ticks must not exceed 5000" >&2
    exit 2
fi
if [ "$repeat_route_ticks" -gt 30000 ]; then
    echo "CAPPO_PROBE_REPEAT_ROUTE_AFTER_PHASE6_TICKS must not exceed 30000" >&2
    exit 2
fi
if [ "$orbit_mouse_ticks" -gt 30000 ]; then
    echo "CAPPO_PROBE_ORBIT_MOUSE_TICKS must not exceed 30000" >&2
    exit 2
fi
case "$unselected_land_probe_ticks" in
    ''|*[!0-9]*) echo "CAPPO_PROBE_ORBIT_LAND_TICKS must be a non-negative integer" >&2; exit 2 ;;
esac
if [ "$unselected_land_probe_ticks" -gt 10000 ]; then
    echo "CAPPO_PROBE_ORBIT_LAND_TICKS must not exceed 10000" >&2
    exit 2
fi
case "$post_scan_ticks" in
    ''|*[!0-9]*) echo "CAPPO_POST_SCAN_TICKS must be a non-negative integer" >&2; exit 2 ;;
esac
if [ "$post_scan_ticks" -lt 1 ] || [ "$post_scan_ticks" -gt 2000 ]; then
    echo "CAPPO_POST_SCAN_TICKS must be between 1 and 2000" >&2
    exit 2
fi
case "$post_land_scan_ticks" in
    ''|*[!0-9]*) echo "CAPPO_POST_LAND_SCAN_TICKS must be a non-negative integer" >&2; exit 2 ;;
esac
if [ "$post_land_scan_ticks" -lt 1 ] || [ "$post_land_scan_ticks" -gt 2000 ]; then
    echo "CAPPO_POST_LAND_SCAN_TICKS must be between 1 and 2000" >&2
    exit 2
fi
case "$post_land_scan_timeout" in ''|*[!0-9]*)
    echo "CAPPO_POST_LAND_SCAN_TIMEOUT_SECONDS must be an integer" >&2
    exit 2 ;;
esac
if [ "$post_land_scan_timeout" -lt 5 ] || [ "$post_land_scan_timeout" -gt 300 ]; then
    echo "CAPPO_POST_LAND_SCAN_TIMEOUT_SECONDS must be between 5 and 300" >&2
    exit 2
fi
case "$post_land_ticks" in
    ''|*[!0-9]*) echo "CAPPO_POST_LAND_TICKS must be a non-negative integer" >&2; exit 2 ;;
esac
if [ "$post_land_ticks" -gt 30000 ]; then
    echo "CAPPO_POST_LAND_TICKS must not exceed 30000" >&2
    exit 2
fi
post_land_scans_remaining=$post_land_scans
while [ -n "$post_land_scans_remaining" ]; do
    post_land_scan=${post_land_scans_remaining%%,*}
    case "$post_land_scan" in
        [0-9A-Fa-f][0-9A-Fa-f]) ;;
        *) echo "CAPPO_PROBE_POST_LAND_SCANS must be comma-separated two-digit hexadecimal scan bytes" >&2; exit 2 ;;
    esac
    if [ "$post_land_scans_remaining" = "$post_land_scan" ]; then
        break
    fi
    post_land_scans_remaining=${post_land_scans_remaining#*,}
    if [ -z "$post_land_scans_remaining" ]; then
        echo "CAPPO_PROBE_POST_LAND_SCANS must not end with an empty scan" >&2
        exit 2
    fi
done
post_land_hwscans_remaining=$post_land_hwscans
while [ -n "$post_land_hwscans_remaining" ]; do
    post_land_hwscan=${post_land_hwscans_remaining%%,*}
    case "$post_land_hwscan" in
        [0-9A-Fa-f][0-9A-Fa-f]) ;;
        *) echo "CAPPO_PROBE_POST_LAND_HWSCANS must be comma-separated two-digit hexadecimal scan bytes" >&2; exit 2 ;;
    esac
    if [ "$post_land_hwscans_remaining" = "$post_land_hwscan" ]; then
        break
    fi
    post_land_hwscans_remaining=${post_land_hwscans_remaining#*,}
    if [ -z "$post_land_hwscans_remaining" ]; then
        echo "CAPPO_PROBE_POST_LAND_HWSCANS must not end with an empty scan" >&2
        exit 2
    fi
done
if [ "$unselected_land_probe_ticks" -gt 0 ] && \
   [ "${CAPPO_PROBE_ORBIT_PROJECTED:-0}" = 1 ]; then
    echo "CAPPO_PROBE_ORBIT_LAND_TICKS cannot be combined with CAPPO_PROBE_ORBIT_PROJECTED: the diagnostic unselected LAND action changes CAPPO's dispatcher before projected zooming" >&2
    exit 2
fi

if [ ! -f "$data_dir/CAPTIVE.BAT" ] && \
   [ -f "$data_dir/captivedebug/captive/CAPTIVE.BAT" ]; then
    data_dir="$data_dir/captivedebug/captive"
fi
[ -f "$data_dir/CAPTIVE.BAT" ] || {
    echo "original Captive data directory or .opencaptive root with the documented captivedebug/captive layout is required: $data_dir" >&2
    exit 2
}
[ -x "$build_dir/captive_runtime_render" ] || {
    echo "missing captive_runtime_render: $build_dir" >&2
    exit 2
}
[ -x "$build_dir/captive_dos_frame_check" ] || {
    echo "missing captive_dos_frame_check: $build_dir" >&2
    exit 2
}
[ -x "$build_dir/captive_navigation_exe_check" ] || {
    echo "missing captive_navigation_exe_check: $build_dir" >&2
    exit 2
}
command -v expect >/dev/null 2>&1 || { echo "expect is required" >&2; exit 2; }
command -v dosbox-x >/dev/null 2>&1 || { echo "DOSBox-X is required" >&2; exit 2; }

wait_for_complete_dump() {
    dump=$1
    previous_hash=
    for _ in $(seq 1 60); do
        dump_size=$(wc -c "$dump" 2>/dev/null | awk 'NR == 1 {print $1}')
        if [ "$dump_size" = 1048576 ]; then
            current_hash=$(shasum -a 256 "$dump" 2>/dev/null |
                awk 'NR == 1 {print $1}')
            if [ -n "$current_hash" ] && \
               [ "$current_hash" = "$previous_hash" ]; then
                return 0
            fi
            previous_hash=$current_hash
        else
            previous_hash=
        fi
        sleep 0.1
    done
    echo "DOSBox-X did not produce a stable complete 1 MiB dump: $dump" >&2
    return 1
}

wait_for_scan_batch_ack() {
    scan=$1
    previous_ack_count=$2
    timeout_seconds=$3
    for _ in $(seq 1 "$((timeout_seconds * 2))"); do
        current_ack_count=$(rg -F -c "CAPPO live scan batch delivered: $scan" \
            "$tmp_dir/session.log" 2>/dev/null || true)
        case "$current_ack_count" in ''|*[!0-9]*) current_ack_count=0 ;; esac
        if [ "$current_ack_count" -gt "$previous_ack_count" ]; then
            return 0
        fi
        if rg -q 'DOSBox-X did not (write MEMDUMP.BIN|produce a complete 1 MiB dump|start)' \
            "$tmp_dir/session.log" 2>/dev/null; then
            echo "CAPPO emulator reported a failure before acknowledging scan batch $scan" >&2
            return 1
        fi
        sleep 0.5
    done
    echo "CAPPO did not acknowledge raw scan batch $scan within $timeout_seconds seconds" >&2
    return 1
}

wait_for_changed_dump() {
    dump=$1
    previous=$2
    timeout_seconds=${3:-150}
    previous_hash=$(shasum -a 256 "$previous" | awk '{print $1}')
    stable_hash=
    stable_count=0
    unchanged_count=0
    # A single scan includes debugger-driven VRT ticks. DOSBox-X may take up
    # to 120 seconds to return from that observation on a busy host, so don't
    # abandon the live harness at the old 30-second dump-change deadline.
    for _ in $(seq 1 "$((timeout_seconds * 2))"); do
        dump_size=$(wc -c "$dump" 2>/dev/null | awk 'NR == 1 {print $1}')
        if [ "$dump_size" = 1048576 ]; then
            current_hash=$(shasum -a 256 "$dump" 2>/dev/null | awk '{print $1}')
            if [ -z "$current_hash" ]; then
                stable_hash=
                stable_count=0
            elif [ "$current_hash" != "$previous_hash" ]; then
                unchanged_count=0
                if [ "$current_hash" = "$stable_hash" ]; then
                    stable_count=$((stable_count + 1))
                    if [ "$stable_count" -ge 2 ]; then return 0; fi
                else
                    stable_hash=$current_hash
                    stable_count=0
                fi
            else
                stable_hash=
                stable_count=0
                unchanged_count=$((unchanged_count + 1))
                if [ "$unchanged_count" -ge 6 ]; then
                    echo "CAPPO produced a complete but unchanged runtime dump after input: $dump" >&2
                    return 2
                fi
            fi
        else
            stable_hash=
            stable_count=0
        fi
        if rg -q 'DOSBox-X did not (write MEMDUMP.BIN|produce a complete 1 MiB dump|start)' \
            "$tmp_dir/session.log" 2>/dev/null; then
            echo "CAPPO emulator reported a dump/startup failure while waiting for a changed dump" >&2
            return 1
        fi
        sleep 0.5
    done
    echo "CAPPO did not produce a changed complete runtime dump within $timeout_seconds seconds: $dump" >&2
    return 1
}

# WAIT is acknowledged only after the harness has advanced the requested
# number of original DOSBox-X VRT frames and written a complete memory dump.
# Requiring an unrelated byte somewhere in all 1 MiB to change can reject a
# valid stationary/orbit interval; callers inspect the authoritative phase,
# route and landing fields after this acknowledgement.
wait_for_timer_dump() {
    ticks=$1
    dump=$2
    previous_count=$(rg -c "CAPPO live timer advanced: $ticks elapsed_ms=[0-9]+$" \
        "$tmp_dir/session.log" 2>/dev/null || true)
    case "$previous_count" in ''|*[!0-9]*) previous_count=0 ;; esac
    # captive_dosbox_sequence.expect can spend up to 120 seconds in one
    # debugger/VRT observation. Keep the shell-side acknowledgement wait
    # longer than that so it does not abandon a live emulator first.
    for _ in $(seq 1 1500); do
        current_count=$(rg -c "CAPPO live timer advanced: $ticks elapsed_ms=[0-9]+$" \
            "$tmp_dir/session.log" 2>/dev/null || true)
        case "$current_count" in ''|*[!0-9]*) current_count=0 ;; esac
        if [ "$current_count" -gt "$previous_count" ]; then
            wait_for_complete_dump "$dump"
            if [ "${CAPPO_TRACE_TIMER_RATE:-0}" = 1 ]; then
                timer_line=$(rg "CAPPO live timer advanced: $ticks elapsed_ms=[0-9]+$" \
                    "$tmp_dir/session.log" | tail -n 1)
                echo "DOSBox-X timer measurement: $timer_line"
            fi
            return 0
        fi
        if rg -q 'DOSBox-X did not (write MEMDUMP.BIN|produce a complete 1 MiB dump|start)' \
            "$tmp_dir/session.log" 2>/dev/null; then
            echo "CAPPO emulator reported a dump/startup failure before acknowledging WAIT:$ticks" >&2
            return 1
        fi
        if ! kill -0 "$harness_pid" 2>/dev/null; then
            echo "CAPPO harness exited before acknowledging WAIT:$ticks" >&2
            return 1
        fi
        sleep 0.1
    done
    echo "CAPPO did not acknowledge WAIT:$ticks or write its runtime dump within 150 seconds" >&2
    return 1
}

# Mouse commands are acknowledged by the Expect harness after it injects the
# DOSBox-X integration event, advances the requested VRT frames, and writes a
# dump.  The dump may legitimately be byte-identical when CAPPO ignores an
# event, so do not use global RAM change as the acknowledgement condition.
wait_for_mouse_command_dump() {
    mouse_command=$1
    case "$mouse_command" in
        MOUSE_DX:*)
            expected_ack="CAPPO live mouse dx delivered: ${mouse_command#MOUSE_DX:}"
            ;;
        MOUSE_DY:*)
            expected_ack="CAPPO live mouse dy delivered: ${mouse_command#MOUSE_DY:}"
            ;;
        MOUSE_DOWN|MOUSE_UP)
            expected_ack="CAPPO live mouse button delivered: $mouse_command"
            ;;
        MOUSE_BUTTON:[0-2]:DOWN|MOUSE_BUTTON:[0-2]:UP)
            button=${mouse_command#MOUSE_BUTTON:}
            button=${button%%:*}
            edge=${mouse_command##*:}
            expected_ack="CAPPO live mouse button delivered: button=$button edge=$edge"
            ;;
        *)
            echo "cannot wait for an acknowledgement for mouse command: $mouse_command" >&2
            return 2
            ;;
    esac

    previous_ack_count=$(rg -F -c "$expected_ack" "$tmp_dir/session.log" 2>/dev/null || true)
    case "$previous_ack_count" in ''|*[!0-9]*) previous_ack_count=0 ;; esac
    printf '%s\n' "$mouse_command" >&3
    for _ in $(seq 1 1500); do
        current_ack_count=$(rg -F -c "$expected_ack" "$tmp_dir/session.log" 2>/dev/null || true)
        case "$current_ack_count" in ''|*[!0-9]*) current_ack_count=0 ;; esac
        if [ "$current_ack_count" -gt "$previous_ack_count" ]; then
            wait_for_complete_dump "$tmp_dir/out/MEMDUMP.BIN"
            return 0
        fi
        if rg -q 'DOSBox-X did not (write MEMDUMP.BIN|produce a complete 1 MiB dump|start)' \
            "$tmp_dir/session.log" 2>/dev/null; then
            echo "CAPPO emulator reported a failure before acknowledging mouse command $mouse_command" >&2
            return 1
        fi
        if ! kill -0 "$harness_pid" 2>/dev/null; then
            echo "CAPPO harness exited before acknowledging mouse command $mouse_command" >&2
            return 1
        fi
        sleep 0.1
    done
    echo "CAPPO did not acknowledge mouse command $mouse_command or write its runtime dump within 150 seconds" >&2
    return 1
}

copy_runtime_dump() {
    destination=$1
    for _ in $(seq 1 60); do
        dump_size=$(wc -c "$tmp_dir/out/MEMDUMP.BIN" 2>/dev/null |
            awk 'NR == 1 {print $1}')
        if [ "$dump_size" = 1048576 ]; then
            if cp "$tmp_dir/out/MEMDUMP.BIN" "$destination" 2>/dev/null && \
                [ "$(wc -c "$destination" 2>/dev/null | awk 'NR == 1 {print $1}')" = 1048576 ]; then
                return 0
            fi
        fi
        sleep 0.1
    done
    echo "CAPPO runtime dump disappeared while copying: $tmp_dir/out/MEMDUMP.BIN" >&2
    return 1
}

preserve_runtime_snapshot() {
    source_path=$1
    destination=$2
    case "$destination" in
        /*) ;;
        *) echo "CAPPO snapshot preservation path must be absolute: $destination" >&2
            return 2 ;;
    esac
    case "$destination" in
        "$repo_root"|"$repo_root"/*)
            echo "refusing to preserve CAPPO runtime data inside the repository" >&2
            return 2 ;;
    esac
    cp "$source_path" "$destination"
    [ "$(wc -c "$destination" | awk 'NR == 1 {print $1}')" = 1048576 ] || {
        echo "preserved CAPPO snapshot is not a complete 1 MiB dump: $destination" >&2
        return 1
    }
    echo "CAPPO runtime snapshot preserved outside the repository: $destination"
}

send_live_scan() {
    scan=$1
    copy_runtime_dump "$tmp_dir/before-scan.BIN"
    printf '%s\n' "$scan" >&3
    wait_for_changed_dump "$tmp_dir/out/MEMDUMP.BIN" "$tmp_dir/before-scan.BIN"
}

send_live_hwscan() {
    scan=$1
    copy_runtime_dump "$tmp_dir/before-scan.BIN"
    printf 'HWSCAN:%s\n' "$scan" >&3
    wait_for_changed_dump "$tmp_dir/out/MEMDUMP.BIN" "$tmp_dir/before-scan.BIN"
}

read_live_map_cursor() {
    current_cursor=$(CAPPO_NAVIGATION_DS=$navigation_ds \
        python3 tools/check_captive_navigation_phase.py \
        "$tmp_dir/out/MEMDUMP.BIN")
    cursor_pair=${current_cursor#*map_cursor=}
    cursor_pair=${cursor_pair#(}
    cursor_pair=${cursor_pair%%)*}
    current_x=${cursor_pair%%,*}
    current_y=${cursor_pair#*,}
}

pan_axis_to() {
    pan_axis=$1
    pan_target=$2
    pan_positive=$3
    pan_negative=$4
    if [ "$pan_axis" = x ]; then pan_current=$current_x; else pan_current=$current_y; fi
    if [ $(((pan_target - pan_current) % 4)) -ne 0 ]; then
        echo "CAPPO pan target is outside the current four-pixel lattice" >&2
        return 1
    fi
    while [ "$pan_current" -ne "$pan_target" ]; do
        if [ "$pan_current" -lt "$pan_target" ]; then
            pan_scan=$pan_positive
            pan_step=4
        else
            pan_scan=$pan_negative
            pan_step=-4
        fi
        pan_batch=
        pan_expected=$pan_current
        pan_count=0
        # Deliver short batches through the same guest keyboard path, then
        # verify the actual cursor before issuing the next batch.
        while [ "$pan_expected" -ne "$pan_target" ] && [ "$pan_count" -lt 32 ]; do
            pan_batch=${pan_batch}${pan_batch:+,}${pan_scan}
            pan_expected=$((pan_expected + pan_step))
            pan_count=$((pan_count + 1))
        done
        send_live_scans "$pan_batch" || return 1
        read_live_map_cursor
        if [ "$pan_axis" = x ]; then pan_current=$current_x; else pan_current=$current_y; fi
        if [ "$pan_current" -ne "$pan_expected" ]; then
            echo "CAPPO pan batch did not reach expected cursor on axis $pan_axis: $pan_current (expected $pan_expected)" >&2
            return 1
        fi
    done
}

send_live_scans() (
    scans=$1
    [ -n "$scans" ] || return 0
    ack_before=$(rg -F -c "CAPPO live scan batch delivered: $scans" \
        "$tmp_dir/session.log" 2>/dev/null || true)
    case "$ack_before" in ''|*[!0-9]*) ack_before=0 ;; esac
    printf 'SCANS:%s\n' "$scans" >&3
    # The harness acknowledges after delivering every edge and writing its
    # dump. A batch can take time and may leave memory unchanged.
    wait_for_scan_batch_ack "$scans" "$ack_before" 300 || return 1
    wait_for_complete_dump "$tmp_dir/out/MEMDUMP.BIN"
)

send_live_mouse_command() {
    command=$1
    case "$command" in
        WAIT:*)
            wait_ticks=${command#WAIT:}
            case "$wait_ticks" in ''|*[!0-9]*)
                echo "WAIT requires a decimal timer-tick count: $command" >&2
                return 2 ;;
            esac
            [ "$wait_ticks" -ge 1 ] && [ "$wait_ticks" -le 2000 ] || {
                echo "WAIT ticks must be between 1 and 2000: $command" >&2
                return 2
            }
            ;;
        HOST_CLICK:*)
            coordinates=${command#HOST_CLICK:}
            case "$coordinates" in
                *x*) ;;
                *) echo "HOST_CLICK requires decimal DOS mouse coordinates XxY: $coordinates" >&2
                    return 2 ;;
            esac
            host_x=${coordinates%%x*}
            host_y=${coordinates#*x}
            case "$host_x:$host_y" in
                *[!0-9:]*|:*|*::*)
                    echo "HOST_CLICK requires decimal DOS mouse coordinates XxY: $coordinates" >&2
                    return 2
                    ;;
            esac
            [ "$host_x" -le 320 ] && [ "$host_y" -le 200 ] || {
                echo "HOST_CLICK coordinates must be within 0..320 by 0..200: $coordinates" >&2
                return 2
            }
            ;;
        MOUSE_DX:*|MOUSE_DY:*)
            delta=${command#*:}
            case "$delta" in
                -*) digits=${delta#-} ;;
                +*) digits=${delta#+} ;;
                *) digits=$delta ;;
            esac
            case "$digits" in ''|*[!0-9]*) echo "invalid mouse delta: $delta" >&2; return 2 ;; esac
            [ "$delta" -ge -127 ] && [ "$delta" -le 127 ] || {
                echo "mouse delta must be in -127..127: $delta" >&2
                return 2
            }
            ;;
        MOUSE_DOWN|MOUSE_UP|MOUSE_BUTTON:[0-2]:DOWN|MOUSE_BUTTON:[0-2]:UP) ;;
        *) echo "invalid CAPPO mouse probe command: $command" >&2; return 2 ;;
    esac
    copy_runtime_dump "$tmp_dir/before-mouse.BIN"
    case "$command" in
        WAIT:*)
            printf '%s\n' "$command" >&3
            wait_for_timer_dump "$wait_ticks" "$tmp_dir/out/MEMDUMP.BIN"
            echo "CAPPO timer advanced by $wait_ticks original ticks"
            ;;
        HOST_CLICK:*)
            dosbox_pid=$(sed -nE \
                's/.*CAPPO DOSBox-X process: ([0-9]+).*/\1/p' \
                "$tmp_dir/session.log" | head -n 1)
            case "$dosbox_pid" in
                ''|*[!0-9]*)
                    echo "CAPPO DOSBox-X process id is missing from the live harness" >&2
                    return 1
                    ;;
            esac
            tools/captive_dosbox_host_click.sh "$dosbox_pid" "$host_x" "$host_y"
            printf 'WAIT:%s\n' "$post_land_scan_ticks" >&3
            wait_for_timer_dump "$post_land_scan_ticks" "$tmp_dir/out/MEMDUMP.BIN"
            echo "CAPPO host click sent at DOS coordinates ($coordinates); guest dispatch is checked separately"
            ;;
        *)
            wait_for_mouse_command_dump "$command"
            ;;
    esac
}

# The phase checker prints several key/value fields; extracting the last `=`
# from that line reads marker_pair, not the action state. Keep this selector
# tied to the named field so the timed LAND progression loop actually runs.
read_land_action_state() {
    value=$(printf '%s\n' "$1" | sed -n \
        's/.*action state DS:[0-9A-Fa-f][0-9A-Fa-f]*:98BA=\([0-9][0-9]*\);.*/\1/p')
    [ -n "$value" ] || {
        echo "could not parse CAPPO LAND action state from phase probe" >&2
        return 1
    }
    printf '%s\n' "$value"
}

landing_marker_is_valid() {
    [ "$marker_type" -ge 1 ] && [ "$marker_type" -le 11 ] &&
        [ "$marker_flags" -ne 65535 ]
}

read_landing_marker() {
    marker_pair=${land_state_line##*marker_pair=}
    marker_pair=${marker_pair#(}
    marker_pair=${marker_pair%%)*}
    marker_type=${marker_pair%%,*}
    marker_flags=${marker_pair#*,}
}

probe_live_map_points() {
    current_scale=$(printf '%s\n' "$land_state_line" |
        sed -E 's/.*map_scale=([0-9]+);.*/\1/')
    marker_pair=${land_state_line##*marker_pair=}
    marker_pair=${marker_pair#(}
    marker_pair=${marker_pair%%)*}
    marker_type=${marker_pair%%,*}
    marker_flags=${marker_pair#*,}
    if landing_marker_is_valid; then
        return 0
    fi
    echo "Enumerating reachable cursor positions against CAPPO's original 151-point lookup table at scale $current_scale"
    python3 tools/check_captive_landing_candidates.py \
        "$tmp_dir/out/MEMDUMP.BIN" > "$tmp_dir/landing-candidates.txt"
    cursor_pair=${land_state_line#*map_cursor=}
    cursor_pair=${cursor_pair#(}
    cursor_pair=${cursor_pair%%)*}
    cursor_x=${cursor_pair%%,*}
    cursor_y=${cursor_pair#*,}
    if [ "${CAPPO_PROBE_ORBIT_PROJECTED:-0}" = 1 ]; then
        echo "Searching CAPPO's logical map coordinates for point-table[$route_point_index] with a valid DDEF landing projection"
        while [ "$current_scale" -gt 0 ]; do
            previous_scale=$current_scale
            send_live_scan 51
            land_state_line=$(python3 tools/check_captive_navigation_phase.py \
                "$tmp_dir/out/MEMDUMP.BIN")
            current_scale=$(printf '%s\n' "$land_state_line" |
                sed -E 's/.*map_scale=([0-9]+);.*/\1/')
            if [ "$current_scale" -ne $((previous_scale - 1)) ]; then
                echo "CAPPO did not accept original zoom-in scan 51 from scale $previous_scale; stopped projected-point search"
                return 1
            fi
            cursor_pair=${land_state_line#*map_cursor=}
            cursor_pair=${cursor_pair#(}
            cursor_pair=${cursor_pair%%)*}
            cursor_x=${cursor_pair%%,*}
            cursor_y=${cursor_pair#*,}
            echo "Original CAPPO zoomed to scale $current_scale at ($cursor_x,$cursor_y)"
        done
        python3 tools/check_captive_landing_candidates.py \
            "$tmp_dir/out/MEMDUMP.BIN" --projected "$current_scale" \
            > "$tmp_dir/projected-candidates.txt"
        route_cursor=$(awk -v wanted="$route_point_index" \
            '$1 == wanted { print $2 "," $3; exit }' \
            "$tmp_dir/projected-candidates.txt")
        if [ -z "$route_cursor" ]; then
            echo "No logical CAPPO cursor cell passes DDEF for point-table[$route_point_index] at scale $current_scale"
            return 1
        fi
        target_x=${route_cursor%%,*}
        target_y=${route_cursor#*,}
        scans=
        while [ "$cursor_x" -lt "$target_x" ]; do
            scans=${scans}${scans:+,}4B
            cursor_x=$((cursor_x + 4))
        done
        while [ "$cursor_x" -gt "$target_x" ]; do
            scans=${scans}${scans:+,}4D
            cursor_x=$((cursor_x - 4))
        done
        while [ "$cursor_y" -lt "$target_y" ]; do
            scans=${scans}${scans:+,}48
            cursor_y=$((cursor_y + 4))
        done
        while [ "$cursor_y" -gt "$target_y" ]; do
            scans=${scans}${scans:+,}50
            cursor_y=$((cursor_y - 4))
        done
        if [ -z "$scans" ]; then
            scans=4B,4D
        fi
        send_live_scans "$scans"
        land_state_line=$(python3 tools/check_captive_navigation_phase.py \
            "$tmp_dir/out/MEMDUMP.BIN")
        echo "DDEF-projected point-table[$route_point_index] cursor ($target_x,$target_y): $land_state_line"
        read_landing_marker
        if landing_marker_is_valid; then
            echo "CAPPO accepted the original DDEF landing projection"
            return 0
        fi
        echo "CAPPO did not retain landing metadata after the projected cursor selection"
        return 1
    fi
    candidate_count=0
    while read -r candidate_index target_x target_y; do
        [ -n "$candidate_index" ] || continue
        candidate_count=$((candidate_count + 1))
        scans=
        while [ "$cursor_x" -lt "$target_x" ]; do
            scans=${scans}${scans:+,}4B
            cursor_x=$((cursor_x + 4))
        done
        while [ "$cursor_x" -gt "$target_x" ]; do
            scans=${scans}${scans:+,}4D
            cursor_x=$((cursor_x - 4))
        done
        while [ "$cursor_y" -lt "$target_y" ]; do
            scans=${scans}${scans:+,}48
            cursor_y=$((cursor_y + 4))
        done
        while [ "$cursor_y" -gt "$target_y" ]; do
            scans=${scans}${scans:+,}50
            cursor_y=$((cursor_y - 4))
        done
        if [ -z "$scans" ]; then
            # The first candidate can equal CAPPO's current cursor. Move one
            # cell and back through the normal IRQ path so D933/DE31 refresh
            # the point metadata before the dump is inspected.
            if [ "$target_x" -lt 140 ]; then
                scans=4B,4D
            else
                scans=4D,4B
            fi
        fi
        send_live_scans "$scans"
        land_state_line=$(python3 tools/check_captive_navigation_phase.py \
            "$tmp_dir/out/MEMDUMP.BIN")
        echo "point-table[$candidate_index] cursor ($target_x,$target_y): $land_state_line"
        marker_pair=${land_state_line##*marker_pair=}
        marker_pair=${marker_pair#(}
        marker_pair=${marker_pair%%)*}
        marker_type=${marker_pair%%,*}
        marker_flags=${marker_pair#*,}
        if landing_marker_is_valid; then
            break
        fi
    done < "$tmp_dir/landing-candidates.txt"
    echo "Checked $candidate_count reachable original point-table matches at scale $current_scale"
    landing_marker_is_valid
}

tmp_dir=$(mktemp -d "${TMPDIR:-/tmp}/opencaptive-captive-target.XXXXXX")
cleanup_partial_harness() {
    status=$?
    trap - EXIT HUP INT TERM
    python3 - "$tmp_dir" <<'PY'
from pathlib import Path
import shutil
import sys

temporary = Path(sys.argv[1])
if temporary.name.startswith("opencaptive-captive-target.") and \
        temporary.is_dir():
    shutil.rmtree(temporary)
PY
    exit "$status"
}
trap cleanup_partial_harness EXIT HUP INT TERM
mkdir "$tmp_dir/out"
mkfifo "$tmp_dir/commands"
mouse_probe_tsr=
if [ -n "${CAPPO_MOUSE_PROBE_TSR:-}" ]; then
    [ -f "$CAPPO_MOUSE_PROBE_TSR" ] || {
        echo "CAPPO_MOUSE_PROBE_TSR is not a file: $CAPPO_MOUSE_PROBE_TSR" >&2
        exit 2
    }
    mkdir "$tmp_dir/tsr"
    cp "$CAPPO_MOUSE_PROBE_TSR" "$tmp_dir/tsr/MOUSE.COM"
    mouse_probe_tsr="$tmp_dir/tsr/MOUSE.COM"
fi

# Start the real CAPTIVE.BAT chain without a pre-delivered key. The startup
# frame proves the authentic green target/cursor alignment before any action.
if [ -n "$mouse_probe_tsr" ]; then
    CAPPO_MOUSE_PROBE_TSR="$mouse_probe_tsr" \
        expect tools/captive_dosbox_sequence.expect "$data_dir" \
        "-" 240 "$tmp_dir/out" "$post_scan_ticks" "$tmp_dir/commands" \
        >"$tmp_dir/session.log" 2>&1 &
else
    expect tools/captive_dosbox_sequence.expect "$data_dir" \
        "-" 240 "$tmp_dir/out" "$post_scan_ticks" "$tmp_dir/commands" \
        >"$tmp_dir/session.log" 2>&1 &
fi
harness_pid=$!
fifo_open=0

cleanup_harness() {
    status=$?
    trap - EXIT HUP INT TERM
    if [ "${CAPPO_TRACE_MOUSE_DISPATCH:-0}" = 1 ] && \
       [ -n "${CAPPO_PRESERVE_MOUSE_HIT_SNAPSHOT:-}" ]; then
        for _ in $(seq 1 300); do
            rg -q 'CAPPO mouse-dispatch hit snapshot:' "$tmp_dir/session.log" 2>/dev/null && break
            ! kill -0 "$harness_pid" 2>/dev/null && break
            sleep 0.1
        done
    fi
    if [ "${CAPPO_TRACE_LANDING_TRANSITION:-0}" = 1 ] && \
        [ -n "${CAPPO_PRESERVE_LAND_TRANSITION_DUMP:-}" ]; then
        # A code breakpoint can be reported just as the shell finishes its
        # last WAIT. Give Expect time to dump the paused guest before asking it
        # to quit or stopping its DOSBox-X child.
        for _ in $(seq 1 300); do
            rg -q 'CAPPO landing-state hit snapshot:' "$tmp_dir/session.log" 2>/dev/null && break
            ! kill -0 "$harness_pid" 2>/dev/null && break
            sleep 0.1
        done
    fi
    if [ -n "${CAPPO_PRESERVE_RUNTIME_DUMP:-}" ] && \
        [ -f "$tmp_dir/out/MEMDUMP.BIN" ]; then
        preserve_path=$CAPPO_PRESERVE_RUNTIME_DUMP
        case "$preserve_path" in
            /*) ;;
            *) echo "CAPPO_PRESERVE_RUNTIME_DUMP must be an absolute path" >&2
                status=2 ;;
        esac
        case "$preserve_path" in
            "$repo_root"|"$repo_root"/*)
                echo "refusing to preserve CAPPO runtime data inside the repository" >&2
                status=2 ;;
            *)
                if cp "$tmp_dir/out/MEMDUMP.BIN" "$preserve_path"; then
                    echo "CAPPO runtime dump preserved outside the repository: $preserve_path"
                else
                    status=1
                fi ;;
        esac
    fi
    if [ "$trace_gm_exec" -eq 1 ] && [ "$gm_exec_offset" = CA36 ] && \
       [ -f "$tmp_dir/out/CAPPO_GM_EXEC_HIT.BIN" ]; then
        "$build_dir/captive_navigation_exe_check" --gm-handoff \
            "$data_dir/CAPPO.EXE" "$tmp_dir/out/CAPPO_GM_EXEC_HIT.BIN" \
            "$navigation_ds" || status=1
    fi
    if [ -n "${CAPPO_PRESERVE_GM_EXEC_SNAPSHOT:-}" ] && \
        [ -f "$tmp_dir/out/CAPPO_GM_EXEC_HIT.BIN" ]; then
        preserve_path=$CAPPO_PRESERVE_GM_EXEC_SNAPSHOT
        case "$preserve_path" in
            /*) ;;
            *) echo "CAPPO_PRESERVE_GM_EXEC_SNAPSHOT must be an absolute path" >&2
                status=2 ;;
        esac
        case "$preserve_path" in
            "$repo_root"|"$repo_root"/*)
                echo "refusing to preserve CAPPO GM EXEC data inside the repository" >&2
                status=2 ;;
            *)
                if [ "$status" -eq 0 ]; then
                    cp "$tmp_dir/out/CAPPO_GM_EXEC_HIT.BIN" "$preserve_path" || status=1
                    if [ "$status" -eq 0 ]; then
                        echo "CAPPO GM EXEC hit snapshot preserved outside the repository: $preserve_path"
                    fi
                fi ;;
        esac
    fi
    if [ -n "${CAPPO_PRESERVE_MOUSE_HIT_SNAPSHOT:-}" ] && \
       [ -f "$tmp_dir/out/CAPPO_MOUSE_HIT.BIN" ]; then
        preserve_runtime_snapshot \
            "$tmp_dir/out/CAPPO_MOUSE_HIT.BIN" \
            "$CAPPO_PRESERVE_MOUSE_HIT_SNAPSHOT" || status=$?
    fi
    if [ -n "${CAPPO_PRESERVE_EXEC_INT_SNAPSHOT:-}" ] && \
        [ -f "$tmp_dir/out/CAPPO_DOS_EXEC_INT_HIT.BIN" ]; then
        preserve_path=$CAPPO_PRESERVE_EXEC_INT_SNAPSHOT
        if [ "$status" -eq 0 ]; then
            preserve_runtime_snapshot \
                "$tmp_dir/out/CAPPO_DOS_EXEC_INT_HIT.BIN" "$preserve_path" || status=$?
        fi
    fi
    if [ -n "${harness_pid:-}" ] && kill -0 "$harness_pid" 2>/dev/null; then
        if [ "${fifo_open:-0}" -eq 1 ]; then
            printf 'quit\n' >&3 2>/dev/null || true
            exec 3>&- 2>/dev/null || true
            fifo_open=0
        fi
        for _ in 1 2 3 4 5 6 7 8 9 10; do
            kill -0 "$harness_pid" 2>/dev/null || break
            sleep 0.1
        done
        if kill -0 "$harness_pid" 2>/dev/null; then
            pkill -P "$harness_pid" 2>/dev/null || true
            kill "$harness_pid" 2>/dev/null || true
        fi
        wait "$harness_pid" 2>/dev/null || true
    fi
    # The Expect process writes a paused-breakpoint dump asynchronously after
    # the shell route has begun exiting. Preserve that file only after the
    # harness has completed its FIFO shutdown and exited.
    if [ -n "${CAPPO_PRESERVE_LAND_TRANSITION_DUMP:-}" ] && \
        [ -f "$tmp_dir/out/CAPPO_LAND_TRANSITION_HIT.BIN" ]; then
        preserve_path=$CAPPO_PRESERVE_LAND_TRANSITION_DUMP
        preserve_runtime_snapshot \
            "$tmp_dir/out/CAPPO_LAND_TRANSITION_HIT.BIN" "$preserve_path" || status=$?
    fi
    if { [ -n "${CAPPO_TRACE_92CF:-}${CAPPO_TRACE_92CE:-}${CAPPO_TRACE_92D6:-}${CAPPO_TRACE_COMPONENT:-}${CAPPO_TRACE_DGROUP:-}${CAPPO_TRACE_DISPATCH:-}${CAPPO_TRACE_MOUSE:-}${CAPPO_TRACE_MOUSE_DISPATCH:-}${CAPPO_TRACE_MOUSE_HITTEST:-}" ] || \
        [ "${CAPPO_TRACE_GM_EXEC:-0}" = 1 ] || [ "${CAPPO_TRACE_EXEC_INT:-0}" = 1 ] || \
        [ "${CAPPO_TRACE_LANDING_TRANSITION:-0}" = 1 ]; } && [ -f "$tmp_dir/session.log" ]; then
        rg 'CAPPO (DS:.*(memory-change watch enabled|changed|writer registers)|scan-dispatch|dispatcher (after live scan|registers)|mouse observation|mouse-dispatch (breakpoint reached|breakpoint armed|registers)|startup handoff registers|EFLAGS at)' \
            "$tmp_dir/session.log" >&2 || true
        if [ "${CAPPO_TRACE_GM_EXEC:-0}" = 1 ]; then
            rg 'CAPPO GM EXEC (breakpoint (armed|reached)|registers|hit snapshot)' \
                "$tmp_dir/session.log" >&2 || true
            if ! rg -q 'CAPPO GM EXEC breakpoint reached:' "$tmp_dir/session.log"; then
                echo "CAPPO GM EXEC breakpoint was armed but not reached during this route" >&2
            fi
        fi
        if [ "${CAPPO_TRACE_LANDING_TRANSITION:-0}" = 1 ]; then
            rg 'CAPPO landing-state (breakpoint (armed|reached)|registers|hit snapshot)' \
                "$tmp_dir/session.log" >&2 || true
            if ! rg -q 'CAPPO landing-state breakpoint reached:' "$tmp_dir/session.log"; then
                echo "CAPPO landing-state breakpoint was armed but not reached during this route" >&2
            fi
        fi
        if [ "${CAPPO_TRACE_MOUSE_DISPATCH:-0}" = 1 ]; then
            rg 'CAPPO mouse-dispatch (breakpoint (armed|reached)|registers|hit snapshot)' \
                "$tmp_dir/session.log" >&2 || true
            if ! rg -q 'CAPPO mouse-dispatch breakpoint reached:' "$tmp_dir/session.log"; then
                echo "CAPPO mouse-dispatch breakpoint was armed but no guest-dispatch hit was captured" >&2
            fi
        fi
        if [ "${CAPPO_TRACE_EXEC_INT:-0}" = 1 ]; then
            rg 'CAPPO DOS EXEC INT .*' \
                "$tmp_dir/session.log" >&2 || true
            if ! rg -q 'CAPPO DOS EXEC INT 21h/AH=4Bh hit snapshot:' \
                "$tmp_dir/session.log"; then
                echo "DOSBox-X BPINT diagnostic did not report INT 21h/AH=4Bh; this is not proof that the instruction did not run"
            fi
        fi
    fi
    if [ "$status" -ne 0 ] && [ -f "$tmp_dir/session.log" ]; then
        if [ "$keep_failed_temp" = 1 ]; then
            echo "CAPPO diagnostic session log retained at $tmp_dir/session.log" >&2
        else
            echo "CAPPO diagnostic session log (temporary files will be removed):" >&2
        fi
        tail -n 100 "$tmp_dir/session.log" >&2 || true
    fi
    if [ "$status" -ne 0 ] && [ "$keep_failed_temp" = 1 ]; then
        echo "CAPPO temporary diagnostics retained at $tmp_dir" >&2
        exit "$status"
    fi
    python3 - "$tmp_dir" <<'PY'
from pathlib import Path
import shutil
import sys

temporary = Path(sys.argv[1])
if temporary.name.startswith("opencaptive-captive-target.") and \
        temporary.is_dir():
    shutil.rmtree(temporary)
PY
    exit "$status"
}
trap cleanup_harness EXIT HUP INT TERM
exec 3<>"$tmp_dir/commands"
fifo_open=1

while ! rg -q 'CAPPO live FIFO ready' "$tmp_dir/session.log" 2>/dev/null; do
    if rg -q 'DOSBox-X did not write MEMDUMP.BIN|DOSBox-X did not produce a complete 1 MiB dump|DOSBox-X debugger did not start' \
        "$tmp_dir/session.log" 2>/dev/null; then
        wait "$harness_pid" || true
        echo "CAPPO harness failed before live route was ready; see the diagnostic log above" >&2
        exit 1
    fi
    kill -0 "$harness_pid" 2>/dev/null || {
        echo "CAPPO harness exited before live route was ready" >&2
        exit 1
    }
    sleep 1
done

# A guest TSR changes DOS's load layout. Read the actual CS and DS from this
# session's CAPPO handoff instead of reusing another run's segment values.
if [ -z "$navigation_ds" ] || [ -z "$source_bank" ]; then
    if [ -n "${CAPPO_MOUSE_PROBE_TSR:-}" ]; then
        code_segment=$(sed -nE \
            's/.*CAPPO startup handoff registers: CS=([0-9A-Fa-f]{1,4}).*/\1/p' \
            "$tmp_dir/session.log" | head -n 1)
        data_segment=$(sed -nE \
            's/.*CAPPO startup handoff registers: CS=[0-9A-Fa-f]{1,4} DS=([0-9A-Fa-f]{1,4}).*/\1/p' \
            "$tmp_dir/session.log" | head -n 1)
        for segment in "$code_segment" "$data_segment"; do
            case "$segment" in
                ''|*[!0-9A-Fa-f]*)
                    echo "could not read CAPPO handoff CS/DS for guest TSR layout" >&2
                    rg 'CAPPO startup handoff registers:|CAPPO live FIFO ready' \
                        "$tmp_dir/session.log" >&2 || true
                    exit 1
                    ;;
            esac
            if [ "${#segment}" -gt 4 ]; then
                echo "CAPPO handoff segment is wider than a real-mode segment" >&2
                exit 1
            fi
        done
        [ -n "$navigation_ds" ] ||
            navigation_ds=$(printf '%04X' "$((0x$data_segment))")
        [ -n "$source_bank" ] ||
            source_bank=$(printf '%04X' "$((0x$code_segment))")
        echo "CAPPO guest layout: CS=$source_bank DS=$navigation_ds source-bank=$source_bank"
    else
        [ -n "$navigation_ds" ] || navigation_ds=1663
        [ -n "$source_bank" ] || source_bank=0824
    fi
fi
export CAPPO_NAVIGATION_DS=$navigation_ds

if [ "${CAPPO_REPORT_RETURN_STATE:-0}" = 1 ]; then
    echo "CAPPO return state at initial navigation checkpoint (configured DS:$navigation_ds):"
    python3 tools/check_captive_navigation_phase.py --return-state \
        "$tmp_dir/out/MEMDUMP.BIN"
fi

# Capture the original pre-input frame and validate its real target marker.
if [ -n "$mouse_probe_tsr" ]; then
    printf 'TSRDS:%s\n' "$navigation_ds" >&3
    tsr_ds_ack="CAPPO guest mouse TSR navigation DS configured from this session: $(printf '%04X' "$((0x$navigation_ds))")"
    for _ in $(seq 1 60); do
        rg -Fq "$tsr_ds_ack" "$tmp_dir/session.log" 2>/dev/null && break
        kill -0 "$harness_pid" 2>/dev/null || {
            echo "CAPPO harness exited before configuring the guest TSR's data segment" >&2
            exit 1
        }
        sleep 0.1
    done
    rg -Fq "$tsr_ds_ack" "$tmp_dir/session.log" 2>/dev/null || {
        echo "CAPPO did not acknowledge the guest TSR navigation data segment" >&2
        exit 1
    }
fi
printf 'WAIT:8\n' >&3
wait_for_complete_dump "$tmp_dir/out/MEMDUMP.BIN"
if [ -n "$mouse_probe_tsr" ]; then
    python3 - "$tmp_dir/out/MEMDUMP.BIN" <<'PY'
from pathlib import Path
import sys

image = Path(sys.argv[1]).read_bytes()
marker = b"OCMOUSE1"
count = image.count(marker)
if len(image) != 0x100000 or count != 1:
    raise SystemExit("CAPPO mouse TSR did not load exactly once before route test")
print("CAPPO guest mouse TSR loaded and authenticated in the initial DOS dump")
PY
fi
"$build_dir/captive_navigation_exe_check" "$data_dir/CAPPO.EXE" \
    "$tmp_dir/out/MEMDUMP.BIN" "$navigation_ds"
"$build_dir/captive_runtime_render" \
    "$tmp_dir/out/MEMDUMP.BIN" "$tmp_dir/initial.ppm" \
    "$navigation_ds" "$source_bank"
python3 tools/check_captive_target_frame.py "$tmp_dir/initial.ppm"

# Select an original point-table entry from live Mission 0001 data. Every
# scan uses the emulated AT controller and CAPPO's original IRQ1 path. Search
# original scales 7..0 and compute the target cell from each live point table;
# never synthesize a destination coordinate or reuse another run's cursor.
send_live_scan 51
route_cursor=
for scale in 7 6 5 4 3 2 1 0; do
    if [ "$scale" -ne 7 ]; then send_live_scan 51; fi
    python3 tools/check_captive_landing_candidates.py \
        "$tmp_dir/out/MEMDUMP.BIN" --reachable-unbounded > "$tmp_dir/route-candidates.txt"
    route_cursor=$(awk -v wanted="$route_point_index" \
        '$1 == wanted { print $2 "," $3; exit }' \
        "$tmp_dir/route-candidates.txt")
    [ -n "$route_cursor" ] && break
done
if [ -z "$route_cursor" ]; then
    echo "CAPPO point-table index $route_point_index has no reachable cursor cell at scales 7..0" >&2
    exit 1
fi
cursor_x=$(printf '%s\n' "$route_cursor" | cut -d, -f1)
cursor_y=$(printf '%s\n' "$route_cursor" | cut -d, -f2)
read_live_map_cursor
pan_axis_to x "$cursor_x" 4B 4D || exit 1
pan_axis_to y "$cursor_y" 48 50 || exit 1
if [ "$current_x" -ne "$cursor_x" ] || [ "$current_y" -ne "$cursor_y" ]; then
    echo "CAPPO map cursor settled at ($current_x,$current_y), expected ($cursor_x,$cursor_y)" >&2
    exit 1
fi
echo "Targeting original point-table index $route_point_index at live cursor ($cursor_x,$cursor_y)"

# Optional local-only checkpoint for identifying the selected destination from
# CAPPO's own pre-flight panel. This snapshot is taken before the route command
# replaces that panel with FLIGHT PATH SET; it never enters the repository.
if [ -n "${CAPPO_PRESERVE_TARGET_DUMP:-}" ]; then
    preserve_runtime_snapshot "$tmp_dir/out/MEMDUMP.BIN" \
        "$CAPPO_PRESERVE_TARGET_DUMP"
fi

# The selected zoom level also changes CAPPO's vector style selector. Compare
# original glyph vectors at that live style before asking the point table for
# a route; the EXE checker reports glyph data parity without exporting it.
"$build_dir/captive_navigation_exe_check" "$data_dir/CAPPO.EXE" \
    "$tmp_dir/out/MEMDUMP.BIN" "$navigation_ds"

copy_runtime_dump "$tmp_dir/before-route.BIN"
send_live_scan 47
wait_for_changed_dump "$tmp_dir/out/MEMDUMP.BIN" "$tmp_dir/before-route.BIN"
CAPPO_NAVIGATION_DS=$navigation_ds tools/verify_captive_dos_dump.sh \
    "$tmp_dir/out/MEMDUMP.BIN" "$verification_data_dir" "$build_dir" \
    "$navigation_ds" "$source_bank"
tools/check_captive_runtime_transition.py \
    "$tmp_dir/before-route.BIN" "$tmp_dir/out/MEMDUMP.BIN" "route selection"

# The UI can display FLIGHT PATH SET even when the point lookup fails. Require
# the exact original table entry selected by the pan sequence above.
route_point_resolved=1
if ! CAPPO_NAVIGATION_DS=$navigation_ds python3 tools/check_captive_route_point.py \
    "$tmp_dir/out/MEMDUMP.BIN" "$route_point_index"; then
    route_point_resolved=0
fi
if [ "$route_point_resolved" -ne 1 ]; then
    echo "CAPPO did not resolve the requested point; withholding transit and landing probes" >&2
    exit 1
fi

# When tracing a timer-scheduled guest mouse probe, arm at CAPPO's live
# dispatcher before transit advances the TSR to its configured click tick.
# This captures CX/DX/button inputs at a selectable CS offset while debugger-managed VRT
# execution advances the guest timer; it is not a debugger-disabled mouse test.
if [ -n "${CAPPO_MOUSE_PROBE_TSR:-}" ] && \
   [ "$trace_mouse_dispatch" = 1 ] && \
   [ "${CAPPO_TRACE_MOUSE_DISPATCH_POST_LAND:-0}" != 1 ] && \
   [ "$transit_ticks" -gt 0 ]; then
    echo "Arming CAPPO's active mouse dispatcher before guest-timer transit"
    printf 'BREAK:%s:%s\n' "$source_bank" "$trace_mouse_dispatch_offset" >&3
    for _ in $(seq 1 60); do
        rg -q 'CAPPO mouse-dispatch breakpoint armed at' \
            "$tmp_dir/session.log" 2>/dev/null && break
        kill -0 "$harness_pid" 2>/dev/null || {
            echo "CAPPO harness exited before the mouse-dispatch breakpoint was armed" >&2
            exit 1
        }
        sleep 0.1
    done
    rg -q 'CAPPO mouse-dispatch breakpoint armed at' \
        "$tmp_dir/session.log" 2>/dev/null || {
        echo "CAPPO did not arm its mouse-dispatch breakpoint" >&2
        exit 1
    }
fi

orbital_phase_reached=0
landed_runtime=0
if [ "$transit_ticks" -gt 0 ]; then
    remaining=$transit_ticks
    copy_runtime_dump "$tmp_dir/previous.BIN"
    matched_checkpoint=
    while [ "$remaining" -gt 0 ]; do
        step=$remaining
        if [ "$step" -gt 240 ]; then step=240; fi
        printf 'WAIT:%s\n' "$step" >&3
        wait_for_timer_dump "$step" "$tmp_dir/out/MEMDUMP.BIN"
        copy_runtime_dump "$tmp_dir/previous.BIN"
        remaining=$((remaining - step))
        if python3 tools/check_captive_navigation_phase.py \
            "$tmp_dir/out/MEMDUMP.BIN" 6 >/dev/null 2>&1; then
            orbital_phase_reached=1
            matched_checkpoint=phase-6
            echo "CAPPO reached original navigation phase 6 after $((transit_ticks - remaining)) ticks"
            if [ -n "${CAPPO_PRESERVE_ORBIT_DUMP:-}" ]; then
                preserve_runtime_snapshot "$tmp_dir/out/MEMDUMP.BIN" \
                    "$CAPPO_PRESERVE_ORBIT_DUMP"
            fi
            break
        fi
        if [ "${CAPPO_TRACE_TRANSIT_POSITIONS:-0}" = 1 ]; then
            echo "Original transit checkpoint after $((transit_ticks - remaining))/$transit_ticks ticks:"
            python3 tools/check_captive_navigation_phase.py \
                "$tmp_dir/out/MEMDUMP.BIN"
        fi
        if "$build_dir/captive_dos_frame_check" \
            "$tmp_dir/out/MEMDUMP.BIN" "$reference_dir/orbit-reference.png"; then
            matched_checkpoint=orbit
            echo "CAPPO reached the authenticated original orbit frame"
            break
        fi
        if "$build_dir/captive_dos_frame_check" \
            "$tmp_dir/out/MEMDUMP.BIN" "$reference_dir/landing-transition-reference.png"; then
            matched_checkpoint=landing
            echo "CAPPO reached the authenticated original landing transition"
            break
        fi
    done
    if [ -z "$matched_checkpoint" ]; then
        echo "No checked-in full-frame orbit/landing reference matched after $transit_ticks original timer ticks"
    fi
    if [ "$orbital_phase_reached" -eq 1 ] && [ "$orbit_sweep_ticks" -gt 0 ]; then
        echo "Sampling CAPPO's live orbit for $orbit_sweep_ticks original timer ticks"
        swept=0
        while [ "$swept" -lt "$orbit_sweep_ticks" ]; do
            step=16
            if [ $((orbit_sweep_ticks - swept)) -lt "$step" ]; then
                step=$((orbit_sweep_ticks - swept))
            fi
            copy_runtime_dump "$tmp_dir/previous.BIN"
            printf 'WAIT:%s\n' "$step" >&3
            wait_for_timer_dump "$step" "$tmp_dir/out/MEMDUMP.BIN"
            swept=$((swept + step))
            land_state_line=$(python3 tools/check_captive_navigation_phase.py \
                "$tmp_dir/out/MEMDUMP.BIN")
            marker_pair=${land_state_line##*marker_pair=}
            marker_pair=${marker_pair#(}
            marker_pair=${marker_pair%%)*}
            marker_type=${marker_pair%%,*}
            marker_flags=${marker_pair#*,}
            if landing_marker_is_valid; then
                echo "CAPPO resolved orbit landing metadata after $swept ticks: $land_state_line"
                break
            fi
            if [ $((swept % 256)) -eq 0 ] || [ "$swept" -eq "$orbit_sweep_ticks" ]; then
                angle=$(python3 - "$tmp_dir/out/MEMDUMP.BIN" \
                    "$navigation_ds" <<'PY'
from pathlib import Path
import struct
import sys
memory = Path(sys.argv[1]).read_bytes()
ds = int(sys.argv[2], 16)
print(struct.unpack_from("<H", memory, ds * 16 + 0x98D8)[0])
PY
                )
                echo "orbit sweep $swept/$orbit_sweep_ticks ticks; angle=$angle; $land_state_line"
            fi
        done
    fi
    if [ "$orbital_phase_reached" -eq 1 ]; then
        if [ -n "$mouse_probe_tsr" ]; then
            echo "Advancing 16 original timer ticks after phase 6 for the guest mouse probe"
            printf 'WAIT:16\n' >&3
            wait_for_timer_dump 16 "$tmp_dir/out/MEMDUMP.BIN"
            land_state_line=$(python3 tools/check_captive_navigation_phase.py \
                "$tmp_dir/out/MEMDUMP.BIN")
            echo "CAPPO phase 6 after the guest mouse probe: $land_state_line"
        fi
    if "$build_dir/captive_dos_frame_check" \
        "$tmp_dir/out/MEMDUMP.BIN" "$reference_dir/orbit-reference.png"; then
        echo "CAPPO phase-6 frame matched the authenticated original orbit reference"
    else
        echo "CAPPO phase-6 frame did not match the authenticated original orbit reference"
    fi
        if [ "${CAPPO_PROBE_REPEAT_ROUTE_AFTER_PHASE6:-0}" = 1 ]; then
            echo "Sending original keypad-7 route command again after navigation phase 6"
            copy_runtime_dump "$tmp_dir/before-repeat-route.BIN"
            send_live_scan 47
            tools/check_captive_runtime_transition.py \
                "$tmp_dir/before-repeat-route.BIN" "$tmp_dir/out/MEMDUMP.BIN" \
                "repeated keypad-7 route input"
            echo "After repeated route input:"
            python3 tools/check_captive_navigation_phase.py \
                "$tmp_dir/out/MEMDUMP.BIN"
            if [ "$repeat_route_ticks" -gt 0 ]; then
                echo "Observing original CAPPO runtime for $repeat_route_ticks ticks after the second keypad-7 input"
                repeat_elapsed=0
                while [ "$repeat_elapsed" -lt "$repeat_route_ticks" ]; do
                    repeat_step=$((repeat_route_ticks - repeat_elapsed))
                    if [ "$repeat_step" -gt 240 ]; then repeat_step=240; fi
                    printf 'WAIT:%s\n' "$repeat_step" >&3
                    wait_for_timer_dump "$repeat_step" "$tmp_dir/out/MEMDUMP.BIN"
                    repeat_elapsed=$((repeat_elapsed + repeat_step))
                    land_state_line=$(python3 tools/check_captive_navigation_phase.py \
                        "$tmp_dir/out/MEMDUMP.BIN")
                    echo "After second keypad-7 observation $repeat_elapsed/$repeat_route_ticks ticks: $land_state_line"
                    if "$build_dir/captive_dos_frame_check" \
                        "$tmp_dir/out/MEMDUMP.BIN" "$reference_dir/orbit-reference.png"; then
                        echo "CAPPO runtime frame matched the authenticated orbit reference"
                    fi
                done
            fi
            if "$build_dir/captive_dos_frame_check" \
                "$tmp_dir/out/MEMDUMP.BIN" "$reference_dir/orbit-reference.png"; then
                echo "CAPPO runtime frame matched the authenticated orbit reference"
            fi
        fi
        land_state_line=$(python3 tools/check_captive_navigation_phase.py \
            "$tmp_dir/out/MEMDUMP.BIN")
        echo "$land_state_line"
        read_landing_marker
        marker_pair=${land_state_line##*marker_pair=}
        marker_pair=${marker_pair#(}
        marker_pair=${marker_pair%%)*}
        marker_type=${marker_pair%%,*}
        marker_flags=${marker_pair#*,}
        if [ "${CAPPO_PROBE_ORBIT_ENTER_SCAN:-0}" = 1 ]; then
            echo "Probing Enter scan 1C separately from the Pyramid control at authentic CAPPO orbit"
            copy_runtime_dump "$tmp_dir/before-enter.BIN"
            send_live_scan 1C
            land_state_line=$(python3 tools/check_captive_navigation_phase.py \
                "$tmp_dir/out/MEMDUMP.BIN")
            echo "After Enter scan 1C: $land_state_line"
            read_landing_marker
        fi
        if [ -n "${CAPPO_PROBE_ORBIT_SCANS:-}" ]; then
            old_ifs=$IFS
            IFS=,
            set -f
            set -- ${CAPPO_PROBE_ORBIT_SCANS}
            set +f
            IFS=$old_ifs
            if [ "$probe_orbit_scans_batch" = 1 ]; then
                for scan in "$@"; do
                    case "$scan" in
                        [0-9A-Fa-f][0-9A-Fa-f]) ;;
                        *) echo "invalid CAPPO_PROBE_ORBIT_SCANS byte: $scan" >&2; exit 2 ;;
                    esac
                done
                echo "Probing original CAPPO orbit keyboard scans as one input batch"
                send_live_scans "${CAPPO_PROBE_ORBIT_SCANS}"
                land_state_line=$(python3 tools/check_captive_navigation_phase.py \
                    "$tmp_dir/out/MEMDUMP.BIN")
                echo "After scan batch ${CAPPO_PROBE_ORBIT_SCANS}: $land_state_line"
                read_landing_marker
            else
            for scan in "$@"; do
                case "$scan" in
                    [0-9A-Fa-f][0-9A-Fa-f]) ;;
                    *) echo "invalid CAPPO_PROBE_ORBIT_SCANS byte: $scan" >&2; exit 2 ;;
                esac
                echo "Probing original CAPPO orbit keyboard scan $scan"
                send_live_scan "$scan"
                land_state_line=$(python3 tools/check_captive_navigation_phase.py \
                    "$tmp_dir/out/MEMDUMP.BIN")
                echo "After scan $scan: $land_state_line"
                read_landing_marker
                if [ "${CAPPO_PROBE_ORBIT_COMPONENTS_EACH_SCAN:-0}" = 1 ]; then
                    echo "CAPPO component hitboxes and event list after scan $scan:"
                    python3 tools/check_captive_landing_candidates.py \
                        "$tmp_dir/out/MEMDUMP.BIN" --components
                fi
            done
            fi
        fi
        if [ "${CAPPO_PROBE_ORBIT_COMPONENT_GROUPS:-0}" = 1 ]; then
            echo "CAPPO fixed component-group templates and records at orbit:"
            CAPPO_NAVIGATION_DS=$navigation_ds python3 \
                tools/check_captive_landing_candidates.py \
                "$tmp_dir/out/MEMDUMP.BIN" --component-groups
        fi
        if [ -n "${CAPPO_PROBE_ORBIT_MOUSE:-}" ]; then
            if [ "${CAPPO_TRACE_MOUSE_CURSOR:-0}" = 1 ]; then
                echo "Watching CAPPO's original map-cursor writer before live mouse input"
                printf 'WATCH:%s:92DC\n' "$navigation_ds" >&3
                for _ in $(seq 1 60); do
                    rg -q "CAPPO DS:$navigation_ds:92DC memory-change watch enabled" \
                        "$tmp_dir/session.log" 2>/dev/null && break
                    kill -0 "$harness_pid" 2>/dev/null || {
                        echo "CAPPO harness exited before cursor watch was installed" >&2
                        exit 1
                    }
                    sleep 0.1
                done
                rg -q "CAPPO DS:$navigation_ds:92DC memory-change watch enabled" \
                    "$tmp_dir/session.log" 2>/dev/null || {
                    echo "CAPPO did not install its map-cursor memory watch" >&2
                    exit 1
                }
            fi
            old_ifs=$IFS
            IFS=,
            set -f
            set -- ${CAPPO_PROBE_ORBIT_MOUSE}
            set +f
            IFS=$old_ifs
            for command in "$@"; do
                if [ "$trace_mouse_dispatch" = 1 ] &&
                    [ "$command" = "MOUSE_DOWN" ]; then
                    echo "Arming CAPPO's active mouse dispatcher before button down"
                    if [ -n "$mouse_probe_tsr" ]; then
                        printf 'BREAK:%s:%s\n' "$source_bank" "$trace_mouse_dispatch_offset" >&3
                    else
                        printf 'BREAK:%s:DC42\n' "$source_bank" >&3
                    fi
                    for _ in $(seq 1 60); do
                        rg -q 'CAPPO mouse-dispatch breakpoint armed at' \
                            "$tmp_dir/session.log" 2>/dev/null && break
                        kill -0 "$harness_pid" 2>/dev/null || {
                            echo "CAPPO harness exited before the mouse-dispatch breakpoint was armed" >&2
                            exit 1
                        }
                        sleep 0.1
                    done
                    rg -q 'CAPPO mouse-dispatch breakpoint armed at' \
                        "$tmp_dir/session.log" 2>/dev/null || {
                        echo "CAPPO did not arm its mouse-dispatch breakpoint" >&2
                        exit 1
                    }
                fi
                echo "Probing original CAPPO orbit mouse event $command"
                if [ -n "$mouse_probe_tsr" ] && [ "$command" = "MOUSE_DOWN" ]; then
                    # The guest TSR sends this click through DOSBox-X's mouse
                    # integration I/O at its configured timer tick. Wait for
                    # the original CAPPO handler to stop at the breakpoint.
                    for _ in $(seq 1 400); do
                        [ -f "$tmp_dir/out/CAPPO_MOUSE_HIT.BIN" ] && break
                        kill -0 "$harness_pid" 2>/dev/null || {
                            echo "CAPPO harness exited before the guest mouse hit" >&2
                            exit 1
                        }
                        sleep 0.1
                    done
                    [ -f "$tmp_dir/out/CAPPO_MOUSE_HIT.BIN" ] || {
                        echo "Guest mouse TSR did not hit the requested CAPPO dispatch breakpoint" >&2
                        exit 1
                    }
                    printf 'WAIT:1\n' >&3
                    wait_for_timer_dump 1 "$tmp_dir/out/MEMDUMP.BIN"
                else
                    send_live_mouse_command "$command"
                fi
                if [ "$trace_mouse_dispatch" = 1 ] && [ "$command" = "MOUSE_DOWN" ] && \
                   [ -f "$tmp_dir/out/CAPPO_MOUSE_HIT.BIN" ]; then
                    echo "CAPPO state at the paused mouse-dispatch hit:"
                    CAPPO_NAVIGATION_DS=$navigation_ds python3 \
                        tools/check_captive_navigation_phase.py \
                        "$tmp_dir/out/CAPPO_MOUSE_HIT.BIN"
                fi
                land_state_line=$(python3 tools/check_captive_navigation_phase.py \
                    "$tmp_dir/out/MEMDUMP.BIN")
                echo "After mouse event $command: $land_state_line"
                read_landing_marker
            done
            if [ "$orbit_mouse_ticks" -gt 0 ]; then
                echo "Observing original CAPPO runtime for $orbit_mouse_ticks ticks after orbit mouse input"
                orbit_mouse_elapsed=0
                while [ "$orbit_mouse_elapsed" -lt "$orbit_mouse_ticks" ]; do
                    orbit_mouse_step=$((orbit_mouse_ticks - orbit_mouse_elapsed))
                    if [ "$orbit_mouse_step" -gt 240 ]; then orbit_mouse_step=240; fi
                    printf 'WAIT:%s\n' "$orbit_mouse_step" >&3
                    wait_for_timer_dump "$orbit_mouse_step" "$tmp_dir/out/MEMDUMP.BIN"
                    orbit_mouse_elapsed=$((orbit_mouse_elapsed + orbit_mouse_step))
                    land_state_line=$(python3 tools/check_captive_navigation_phase.py \
                        "$tmp_dir/out/MEMDUMP.BIN")
                    echo "After orbit mouse observation $orbit_mouse_elapsed/$orbit_mouse_ticks ticks: $land_state_line"
                    if "$build_dir/captive_dos_frame_check" \
                        "$tmp_dir/out/MEMDUMP.BIN" "$reference_dir/orbit-reference.png"; then
                        echo "CAPPO runtime frame matched the authenticated orbit reference"
                    fi
                done
            fi
        fi
        if [ "$unselected_land_probe_ticks" -gt 0 ]; then
            read_landing_marker
            if landing_marker_is_valid; then
                echo "Unselected landing diagnostic skipped because CAPPO has a valid marker"
            else
                # Explicit diagnostic only: deliver the original Turn Right
                # scan despite the missing marker, then observe what CAPPO
                # itself does over original timer ticks. This never changes
                # the acceptance gate below or proves a valid landing.
                echo "Diagnostic: probing Turn Right with CAPPO's current marker state"
                send_live_scan 49
                land_state_line=$(python3 tools/check_captive_navigation_phase.py \
                    "$tmp_dir/out/MEMDUMP.BIN")
                echo "$land_state_line"
                read_landing_marker
                diagnostic_action_state=$(read_land_action_state "$land_state_line")
                if [ "$diagnostic_action_state" -ge 1 ] && \
                   [ "$diagnostic_action_state" -le 3 ]; then
                    diagnostic_elapsed=0
                    while [ "$diagnostic_elapsed" -lt "$unselected_land_probe_ticks" ]; do
                        diagnostic_step=240
                        if [ $((unselected_land_probe_ticks - diagnostic_elapsed)) -lt "$diagnostic_step" ]; then
                            diagnostic_step=$((unselected_land_probe_ticks - diagnostic_elapsed))
                        fi
                        printf 'WAIT:%s\n' "$diagnostic_step" >&3
                        wait_for_timer_dump "$diagnostic_step" "$tmp_dir/out/MEMDUMP.BIN"
                        diagnostic_elapsed=$((diagnostic_elapsed + diagnostic_step))
                        land_state_line=$(python3 tools/check_captive_navigation_phase.py \
                            "$tmp_dir/out/MEMDUMP.BIN")
                        echo "Unselected landing probe after $diagnostic_elapsed ticks: $land_state_line"
                        read_landing_marker
                        if "$build_dir/captive_dos_frame_check" \
                            "$tmp_dir/out/MEMDUMP.BIN" "$reference_dir/landing-transition-reference.png"; then
                            echo "Diagnostic matched the authenticated original landing transition frame"
                        elif "$build_dir/captive_dos_frame_check" \
                            "$tmp_dir/out/MEMDUMP.BIN" "$reference_dir/landed-dungeon-reference.png"; then
                            echo "Diagnostic matched the authenticated original landed dungeon frame"
                        fi
                        diagnostic_action_state=$(read_land_action_state "$land_state_line")
                        case "$diagnostic_action_state" in
                            1|2|3) ;;
                            *) echo "CAPPO ended the unselected Turn Right action at state $diagnostic_action_state"; break ;;
                        esac
                    done
                else
                    echo "CAPPO did not start a landing action without selected marker metadata"
                fi
            fi
        fi
        if [ -n "${CAPPO_PROBE_ORBIT_LAND_SCANS:-}" ] && \
           [ "$unselected_land_probe_ticks" -gt 0 ] && \
           [ "${diagnostic_action_state:-0}" -ge 1 ] && \
           [ "${diagnostic_action_state:-0}" -le 3 ]; then
            old_ifs=$IFS
            IFS=,
            set -f
            set -- ${CAPPO_PROBE_ORBIT_LAND_SCANS}
            set +f
            IFS=$old_ifs
            for scan in "$@"; do
                case "$scan" in
                    [0-9A-Fa-f][0-9A-Fa-f]) ;;
                    *) echo "invalid CAPPO_PROBE_ORBIT_LAND_SCANS byte: $scan" >&2; exit 2 ;;
                esac
                echo "Probing original CAPPO post-LAND screen with scan $scan"
                send_live_scan "$scan"
                land_state_line=$(python3 tools/check_captive_navigation_phase.py \
                    "$tmp_dir/out/MEMDUMP.BIN")
                echo "After post-LAND scan $scan: $land_state_line"
                for probe_ds in 1663 0E3F; do
                    if "$build_dir/captive_map_dump" \
                        "$tmp_dir/out/MEMDUMP.BIN" "$probe_ds" \
                        > "$tmp_dir/map-$probe_ds.txt" 2>/dev/null; then
                        sed -n '1,2p' "$tmp_dir/map-$probe_ds.txt"
                    else
                        echo "No bounded CAPPO map/player coordinates decoded at DS:$probe_ds"
                    fi
                done
            done
        fi
        if [ "${CAPPO_PROBE_ORBIT_COMPONENTS:-0}" = 1 ]; then
            echo "CAPPO's live component hitboxes and event words at orbit:"
            python3 tools/check_captive_landing_candidates.py \
                "$tmp_dir/out/MEMDUMP.BIN" --components
        fi
        # A table-coordinate match is not a landable marker. CAPPO's D5E2 path
        # also gates point metadata through DDEF's marker projection and type;
        # exhaustive scans are an explicit diagnostic probe, not the normal
        # route toward a landing attempt.
        read_landing_marker
        if ! landing_marker_is_valid && \
            { [ "${CAPPO_PROBE_ORBIT_POINT_TABLE:-0}" = 1 ] ||
              [ "${CAPPO_PROBE_ORBIT_PROJECTED:-0}" = 1 ]; }; then
            probe_live_map_points || true
            land_state_line=$(python3 tools/check_captive_navigation_phase.py \
                "$tmp_dir/out/MEMDUMP.BIN")
            marker_pair=${land_state_line##*marker_pair=}
            marker_pair=${marker_pair#(}
            marker_pair=${marker_pair%%)*}
            marker_type=${marker_pair%%,*}
            marker_flags=${marker_pair#*,}
        fi
        if ! landing_marker_is_valid; then
            echo "CAPPO has no selected landing marker; withheld keypad 9"
        fi
        if landing_marker_is_valid; then
            if [ -n "${CAPPO_PRESERVE_SELECTED_MARKER_DUMP:-}" ]; then
                # Preserve the live pre-LAND frame/state so the original panel
                # can distinguish a planet marker from a Land-Lev0 selection.
                # This is local diagnostic data, never a repository artifact.
                preserve_runtime_snapshot "$tmp_dir/out/MEMDUMP.BIN" \
                    "$CAPPO_PRESERVE_SELECTED_MARKER_DUMP"
            fi
            echo "CAPPO resolved marker type/flags ($marker_type,$marker_flags); sending keypad 9"
            if [ "$trace_gm_exec" -eq 1 ]; then
                echo "Arming CAPPO GM EXEC breakpoint at CS:$gm_exec_cs:$gm_exec_offset"
                printf 'GMEXECS:%s:%s\n' "$gm_exec_cs" "$gm_exec_offset" >&3
                gm_exec_cs_remaining=$gm_exec_cs
                while [ -n "$gm_exec_cs_remaining" ]; do
                    gm_exec_cs_candidate=${gm_exec_cs_remaining%%,*}
                    for _ in $(seq 1 60); do
                        rg -qi "CAPPO GM EXEC breakpoint armed at $gm_exec_cs_candidate:$gm_exec_offset" \
                            "$tmp_dir/session.log" 2>/dev/null && break
                        kill -0 "$harness_pid" 2>/dev/null || {
                            echo "CAPPO harness exited before the GM EXEC breakpoint was armed" >&2
                            exit 1
                        }
                        sleep 0.1
                    done
                    rg -qi "CAPPO GM EXEC breakpoint armed at $gm_exec_cs_candidate:$gm_exec_offset" \
                        "$tmp_dir/session.log" 2>/dev/null || {
                        echo "DOSBox-X did not arm GM EXEC breakpoint at $gm_exec_cs_candidate:$gm_exec_offset" >&2
                        exit 1
                    }
                    if [ "$gm_exec_cs_remaining" = "$gm_exec_cs_candidate" ]; then
                        break
                    fi
                    gm_exec_cs_remaining=${gm_exec_cs_remaining#*,}
                done
            fi
            if [ "$trace_exec_int" -eq 1 ]; then
                echo "Arming DOSBox-X interrupt breakpoint for INT 21h/AH=4Bh"
                printf 'EXECINT:21:4B\n' >&3
                for _ in $(seq 1 60); do
                    rg -qi 'CAPPO DOS EXEC INT breakpoint armed at INT 21h/AH=4Bh' \
                        "$tmp_dir/session.log" 2>/dev/null && break
                    kill -0 "$harness_pid" 2>/dev/null || {
                        echo "CAPPO harness exited before the DOS EXEC breakpoint was armed" >&2
                        exit 1
                    }
                    sleep 0.1
                done
                rg -qi 'CAPPO DOS EXEC INT breakpoint armed at INT 21h/AH=4Bh' \
                    "$tmp_dir/session.log" 2>/dev/null || {
                    echo "DOSBox-X did not arm the DOS EXEC interrupt breakpoint" >&2
                    exit 1
                }
            fi
            copy_runtime_dump "$tmp_dir/before-land.BIN"
            if [ "${CAPPO_REPORT_RETURN_STATE:-0}" = 1 ]; then
                echo "CAPPO return state before LAND (configured navigation DS):"
                python3 tools/check_captive_navigation_phase.py --return-state \
                    "$tmp_dir/before-land.BIN"
            fi
            # Install the breakpoint before sending the key. The input helper
            # advances the guest timer, so the continuation can run before it
            # returns to this shell.
            if [ "$trace_landing_transition" -eq 1 ]; then
                echo "Arming CAPPO landing continuation at CS:0824:$landing_transition_offset before LAND input"
                printf 'LANDTRACE:0824:%s\n' "$landing_transition_offset" >&3
                for _ in $(seq 1 60); do
                    rg -qi "CAPPO landing-state breakpoint armed at 0824:$landing_transition_offset" \
                        "$tmp_dir/session.log" 2>/dev/null && break
                    kill -0 "$harness_pid" 2>/dev/null || {
                        echo "CAPPO harness exited before the post-LAND breakpoint was armed" >&2
                        exit 1
                    }
                    sleep 0.1
                done
                rg -qi "CAPPO landing-state breakpoint armed at 0824:$landing_transition_offset" \
                    "$tmp_dir/session.log" 2>/dev/null || {
                    echo "DOSBox-X did not arm the post-LAND continuation breakpoint" >&2
                    exit 1
                }
            fi
            send_live_scan 49
            tools/check_captive_runtime_transition.py \
                "$tmp_dir/before-land.BIN" "$tmp_dir/out/MEMDUMP.BIN" "keypad-9 land input"
            land_state_line=$(python3 tools/check_captive_navigation_phase.py \
                "$tmp_dir/out/MEMDUMP.BIN")
            echo "$land_state_line"
            land_action_state=$(read_land_action_state "$land_state_line")
            observed_post_land_ticks=0
            while [ "$observed_post_land_ticks" -lt "$post_land_ticks" ]; do
                case "$land_action_state" in
                    1|2|3) ;;
                    *) break ;;
                esac
                wait_ticks=240
                if [ $((post_land_ticks - observed_post_land_ticks)) -lt "$wait_ticks" ]; then
                    wait_ticks=$((post_land_ticks - observed_post_land_ticks))
                fi
                copy_runtime_dump "$tmp_dir/previous.BIN"
                printf 'WAIT:%s\n' "$wait_ticks" >&3
                wait_for_timer_dump "$wait_ticks" "$tmp_dir/out/MEMDUMP.BIN"
                observed_post_land_ticks=$((observed_post_land_ticks + wait_ticks))
                copy_runtime_dump "$tmp_dir/previous.BIN"
                land_state_line=$(python3 tools/check_captive_navigation_phase.py \
                    "$tmp_dir/out/MEMDUMP.BIN")
                echo "$land_state_line"
                land_action_state=$(read_land_action_state "$land_state_line")
                if "$build_dir/captive_dos_frame_check" \
                    "$tmp_dir/out/MEMDUMP.BIN" "$reference_dir/landing-transition-reference.png"; then
                    echo "CAPPO matched the authenticated original landing transition"
                elif "$build_dir/captive_dos_frame_check" \
                    "$tmp_dir/out/MEMDUMP.BIN" "$reference_dir/landed-dungeon-reference.png"; then
                    echo "CAPPO matched the authenticated original landed dungeon frame"
                fi
            done
            case "$land_action_state" in
                1|2|3)
                    echo "CAPPO land action remains active after $observed_post_land_ticks additional original timer ticks"
                    ;;
                *)
                    echo "CAPPO land action advanced to original action state $land_action_state"
                    ;;
            esac
            if [ -n "$post_land_scans$post_land_hwscans$post_land_mouse" ]; then
                printf 'TICKS:%s\n' "$post_land_scan_ticks" >&3
            fi
            if [ "${CAPPO_REPORT_RETURN_STATE:-0}" = 1 ]; then
                python3 tools/check_captive_navigation_phase.py --return-state \
                    "$tmp_dir/out/MEMDUMP.BIN"
            fi
            if [ -n "${CAPPO_COMPARE_GM_PARAMS:-}" ]; then
                # Compare only the map payload. A match does not authenticate
                # the surrounding handoff or its runtime state.
                (
                    set -f
                    set -- $CAPPO_COMPARE_GM_PARAMS
                    if [ "$#" -ne 4 ]; then
                        echo "CAPPO_COMPARE_GM_PARAMS requires four words" >&2
                        exit 2
                    fi
                    "$build_dir/captive_map_dump" --compare-gm \
                        "$tmp_dir/out/MEMDUMP.BIN" "$navigation_ds" "$@"
                ) || echo "CAPPO/GM map comparison did not match"
            fi
            if [ -n "$post_land_steps" ]; then
                if [ "$landed_runtime" -ne 1 ] && \
                   "$build_dir/captive_map_dump" --dungeon-handoff-at \
                       "$tmp_dir/out/MEMDUMP.BIN" "$navigation_ds" \
                       > "$tmp_dir/landed-map.txt" 2>/dev/null; then
                    map_summary=$(sed -n '1p' "$tmp_dir/landed-map.txt")
                    case "$map_summary" in *"player=("*) landed_runtime=1 ;; esac
                fi
                if [ "$landed_runtime" -ne 1 ]; then
                    echo "Skipped ordered post-LAND steps: CAPPO has not produced an authenticated GM dungeon handoff"
                else
                    echo "Running ordered original CAPPO post-LAND steps: $post_land_steps"
                    old_ifs=$IFS
                    IFS=';'
                    set -f
                    set -- $post_land_steps
                    set +f
                    IFS=$old_ifs
                    for step in "$@"; do
                        case "$step" in
                            SCAN:*)
                                scan=${step#SCAN:}
                                case "$scan" in
                                    [0-9A-Fa-f][0-9A-Fa-f]) ;;
                                    *) echo "invalid scan in CAPPO_PROBE_POST_LAND_STEPS: $step" >&2; exit 2 ;;
                                esac
                                echo "Ordered post-LAND keyboard scan $scan"
                                send_live_scans "$scan"
                                ;;
                            MOUSE:*)
                                command=${step#MOUSE:}
                                echo "Ordered post-LAND mouse command $command"
                                send_live_mouse_command "$command"
                                ;;
                            *)
                                echo "invalid CAPPO_PROBE_POST_LAND_STEPS item: $step (expected SCAN:HH or MOUSE:COMMAND)" >&2
                                exit 2
                                ;;
                        esac
                        if [ "${CAPPO_REPORT_RETURN_STATE:-0}" = 1 ]; then
                            python3 tools/check_captive_navigation_phase.py --return-state \
                                "$tmp_dir/out/MEMDUMP.BIN"
                        fi
                        if [ "${CAPPO_COMPACT_POST_LAND:-0}" = 1 ]; then
                            land_state_line=$(python3 tools/check_captive_navigation_phase.py \
                                --compact "$tmp_dir/out/MEMDUMP.BIN")
                        else
                            land_state_line=$(python3 tools/check_captive_navigation_phase.py \
                                "$tmp_dir/out/MEMDUMP.BIN")
                        fi
                        echo "After ordered post-LAND step $step: $land_state_line"
                        if [ "${CAPPO_COMPACT_POST_LAND:-0}" = 1 ]; then
                            continue
                        fi
                        if "$build_dir/captive_map_dump" --raw-window \
                            "$tmp_dir/out/MEMDUMP.BIN" "$navigation_ds" \
                            > "$tmp_dir/active-map.txt" 2>/dev/null; then
                            echo "CAPPO active raw map window after $step:"
                            cat "$tmp_dir/active-map.txt"
                        fi
                        if "$build_dir/captive_map_dump" --dungeon-handoff-at \
                            "$tmp_dir/out/MEMDUMP.BIN" "$navigation_ds" \
                            > "$tmp_dir/landed-map.txt" 2>/dev/null; then
                            sed -n '1,2p' "$tmp_dir/landed-map.txt"
                        fi
                    done
                fi
            fi
            if [ -n "$post_land_scans" ]; then
                echo "Probing original CAPPO post-LAND scans at $post_land_scan_ticks ticks per key edge: $post_land_scans"
                post_land_tsr_break_armed=0
                if [ -n "$mouse_probe_tsr" ] && \
                   [ "$trace_mouse_dispatch" = 1 ] && \
                   [ "${CAPPO_TRACE_MOUSE_DISPATCH_POST_LAND:-0}" = 1 ] && \
                   [ "${CAPPO_TRACE_MOUSE_DISPATCH_AFTER_POST_LAND_SCANS:-0}" != 1 ]; then
                    echo "Arming CAPPO's mouse dispatcher before the post-LAND positioned-TSR scan trigger"
                    printf 'BREAK:%s:%s\n' "$source_bank" \
                        "$trace_mouse_dispatch_offset" >&3
                    for _ in $(seq 1 60); do
                        rg -q 'CAPPO mouse-dispatch breakpoint armed at' \
                            "$tmp_dir/session.log" 2>/dev/null && break
                        kill -0 "$harness_pid" 2>/dev/null || {
                            echo "CAPPO harness exited before the post-LAND TSR breakpoint was armed" >&2
                            exit 1
                        }
                        sleep 0.1
                    done
                    rg -q 'CAPPO mouse-dispatch breakpoint armed at' \
                        "$tmp_dir/session.log" 2>/dev/null || {
                        echo "CAPPO did not arm its post-LAND TSR breakpoint" >&2
                        exit 1
                    }
                    post_land_tsr_break_armed=1
                fi
                old_ifs=$IFS
                IFS=,
                set -f
                set -- $post_land_scans
                set +f
                IFS=$old_ifs
                for scan in "$@"; do
                    case "$scan" in
                        [0-9A-Fa-f][0-9A-Fa-f]) ;;
                        *) echo "invalid CAPPO_PROBE_POST_LAND_SCANS byte: $scan" >&2; exit 2 ;;
                    esac
                    echo "Probing original post-LAND CAPPO scan $scan"
                    copy_runtime_dump "$tmp_dir/before-scan.BIN"
                    # Route post-LAND scans through the harness's raw AT
                    # controller path, which delivers make/break bytes. A
                    # bare hex line is interpreted as printable DOS input and
                    # is not equivalent to a keypad scan.
                    ack_count_before=$(rg -F -c "CAPPO live scan batch delivered: $scan" \
                        "$tmp_dir/session.log" 2>/dev/null || true)
                    case "$ack_count_before" in ''|*[!0-9]*) ack_count_before=0 ;; esac
                    printf 'SCANS:%s\n' "$scan" >&3
                    if ! wait_for_scan_batch_ack "$scan" "$ack_count_before" \
                        "$post_land_scan_timeout"; then
                        echo "CAPPO post-LAND scan $scan was sent but not confirmed by the live harness" >&2
                        break
                    fi
                    if wait_for_changed_dump "$tmp_dir/out/MEMDUMP.BIN" \
                        "$tmp_dir/before-scan.BIN" "$post_land_scan_timeout"; then
                        scan_dump_changed=1
                    else
                        scan_wait_status=$?
                        if [ "$scan_wait_status" -eq 2 ]; then
                            scan_dump_changed=0
                        else
                            echo "CAPPO post-LAND scan $scan had no confirmed dump response" >&2
                            break
                        fi
                    fi
                    land_state_line=$(python3 tools/check_captive_navigation_phase.py \
                        "$tmp_dir/out/MEMDUMP.BIN")
                    if [ "$scan_dump_changed" -eq 1 ]; then
                        echo "After post-LAND scan $scan: $land_state_line"
                    else
                        echo "Post-LAND scan $scan was delivered, but CAPPO memory remained unchanged: $land_state_line"
                    fi
                    if "$build_dir/captive_map_dump" --raw-window \
                        "$tmp_dir/out/MEMDUMP.BIN" "$navigation_ds" \
                        > "$tmp_dir/active-map.txt" 2>/dev/null; then
                        echo "CAPPO active raw map window after scan $scan:"
                        cat "$tmp_dir/active-map.txt"
                    fi
                    if "$build_dir/captive_map_dump" --dungeon-handoff-at \
                        "$tmp_dir/out/MEMDUMP.BIN" "$navigation_ds" \
                        > "$tmp_dir/landed-map.txt" 2>/dev/null; then
                        map_summary=$(sed -n '1p' "$tmp_dir/landed-map.txt")
                        case "$map_summary" in
                            *"player=("*)
                                landed_runtime=1
                                echo "CAPPO produced an authenticated GM dungeon handoff after scan $scan: $map_summary"
                                break
                                ;;
                        esac
                    fi
                done
                if [ -n "$mouse_probe_tsr" ] && \
                   [ "$trace_mouse_dispatch" = 1 ] && \
                   [ "${CAPPO_TRACE_MOUSE_DISPATCH_POST_LAND:-0}" = 1 ] && \
                   [ "${CAPPO_TRACE_MOUSE_DISPATCH_AFTER_POST_LAND_SCANS:-0}" = 1 ]; then
                    # The selected-component scan can itself enter the shared
                    # input handler. Delay the synthetic click in the TSR and
                    # arm after all scans so the first breakpoint records the
                    # click path, not F1 selection's unrelated register state.
                    echo "Arming CAPPO's mouse dispatcher after post-LAND scans"
                    printf 'BREAK:%s:%s\n' "$source_bank" \
                        "$trace_mouse_dispatch_offset" >&3
                    for _ in $(seq 1 60); do
                        rg -q 'CAPPO mouse-dispatch breakpoint armed at' \
                            "$tmp_dir/session.log" 2>/dev/null && break
                        kill -0 "$harness_pid" 2>/dev/null || {
                            echo "CAPPO harness exited before the post-LAND mouse breakpoint was armed" >&2
                            exit 1
                        }
                        sleep 0.1
                    done
                    rg -q 'CAPPO mouse-dispatch breakpoint armed at' \
                        "$tmp_dir/session.log" 2>/dev/null || {
                        echo "CAPPO did not arm its post-LAND mouse breakpoint" >&2
                        exit 1
                    }
                    post_land_tsr_break_armed=1
                fi
                if [ "$post_land_tsr_break_armed" = 1 ]; then
                    if [ -f "$tmp_dir/out/CAPPO_MOUSE_HIT.BIN" ]; then
                        echo "CAPPO state at the post-LAND positioned-TSR mouse-dispatch hit:"
                        CAPPO_NAVIGATION_DS=$navigation_ds python3 \
                            tools/check_captive_navigation_phase.py \
                            "$tmp_dir/out/CAPPO_MOUSE_HIT.BIN"
                    else
                        echo "The post-LAND positioned TSR did not hit the selected CAPPO dispatcher address"
                    fi
                    # The TSR schedules button-up five guest INT 1Ch ticks
                    # after button-down. WAIT counts DOSBox-X VRT frames, so
                    # allow enough frames for those guest timer interrupts.
                    echo "Advancing 64 DOSBox-X VRT frames to release the positioned TSR click"
                    printf 'WAIT:64\n' >&3
                    wait_for_timer_dump 64 "$tmp_dir/out/MEMDUMP.BIN"
                    land_state_line=$(python3 tools/check_captive_navigation_phase.py \
                        "$tmp_dir/out/MEMDUMP.BIN")
                    echo "CAPPO state after positioned-TSR button release: $land_state_line"
                    if [ -f "$tmp_dir/out/CAPPO_MOUSE_HIT.BIN" ]; then
                        echo "CAPPO state at the recorded post-LAND mouse-dispatch hit:"
                        CAPPO_NAVIGATION_DS=$navigation_ds python3 \
                            tools/check_captive_navigation_phase.py \
                            "$tmp_dir/out/CAPPO_MOUSE_HIT.BIN"
                    fi
                fi
            fi
            if [ -n "$post_land_hwscans" ]; then
                echo "Probing original CAPPO post-LAND raw hardware scans at $post_land_scan_ticks ticks per byte: $post_land_hwscans"
                old_ifs=$IFS
                IFS=,
                set -f
                set -- $post_land_hwscans
                set +f
                IFS=$old_ifs
                for scan in "$@"; do
                    echo "Probing raw post-LAND CAPPO hardware scan $scan"
                    send_live_hwscan "$scan"
                    land_state_line=$(python3 tools/check_captive_navigation_phase.py \
                        "$tmp_dir/out/MEMDUMP.BIN")
                    echo "After raw hardware scan $scan: $land_state_line"
                    if "$build_dir/captive_map_dump" --dungeon-handoff-at \
                        "$tmp_dir/out/MEMDUMP.BIN" "$navigation_ds" > "$tmp_dir/landed-map.txt" 2>/dev/null; then
                        map_summary=$(sed -n '1p' "$tmp_dir/landed-map.txt")
                        case "$map_summary" in
                            *"player=("*)
                                landed_runtime=1
                                echo "CAPPO produced an authenticated GM dungeon handoff after raw hardware scan $scan: $map_summary"
                                break
                                ;;
                        esac
                    fi
                done
            fi
            if [ -n "$post_land_mouse" ]; then
                echo "Probing original CAPPO post-LAND mouse commands: $post_land_mouse"
                post_land_mouse_break_armed=0
                old_ifs=$IFS
                IFS=,
                set -f
                set -- $post_land_mouse
                set +f
                IFS=$old_ifs
                for command in "$@"; do
                    case "$command" in
                        HOST_CLICK:*|MOUSE_DOWN|MOUSE_BUTTON:[0-2]:DOWN)
                            if [ "$trace_mouse_dispatch" = 1 ] && \
                               [ "${CAPPO_TRACE_MOUSE_DISPATCH_POST_LAND:-0}" = 1 ]; then
                                echo "Arming CAPPO's mouse dispatcher before post-LAND button-down"
                                mouse_break_ack_before=$(rg -F -c \
                                    'CAPPO mouse-dispatch breakpoint armed at' \
                                    "$tmp_dir/session.log" 2>/dev/null || true)
                                case "$mouse_break_ack_before" in
                                    ''|*[!0-9]*) mouse_break_ack_before=0 ;;
                                esac
                                printf 'BREAK:%s:%s\n' "$source_bank" \
                                    "$trace_mouse_dispatch_offset" >&3
                                for _ in $(seq 1 60); do
                                    mouse_break_ack_count=$(rg -F -c \
                                        'CAPPO mouse-dispatch breakpoint armed at' \
                                        "$tmp_dir/session.log" 2>/dev/null || true)
                                    case "$mouse_break_ack_count" in
                                        ''|*[!0-9]*) mouse_break_ack_count=0 ;;
                                    esac
                                    [ "$mouse_break_ack_count" -gt \
                                        "$mouse_break_ack_before" ] && break
                                    kill -0 "$harness_pid" 2>/dev/null || {
                                        echo "CAPPO harness exited before the post-LAND mouse breakpoint was armed" >&2
                                        exit 1
                                    }
                                    sleep 0.1
                                done
                                [ "$mouse_break_ack_count" -gt \
                                    "$mouse_break_ack_before" ] || {
                                    echo "CAPPO did not arm its post-LAND mouse breakpoint" >&2
                                    exit 1
                                }
                                post_land_mouse_break_armed=1
                            fi
                            ;;
                    esac
                    echo "Probing original post-LAND mouse command $command"
                    send_live_mouse_command "$command"
                    if [ "$post_land_mouse_break_armed" = 1 ]; then
                        if [ -f "$tmp_dir/out/CAPPO_MOUSE_HIT.BIN" ]; then
                            echo "CAPPO state at the post-LAND mouse-dispatch hit:"
                            CAPPO_NAVIGATION_DS=$navigation_ds python3 \
                                tools/check_captive_navigation_phase.py \
                                "$tmp_dir/out/CAPPO_MOUSE_HIT.BIN"
                        else
                            echo "The post-LAND guest mouse sequence did not hit the selected CAPPO dispatcher address"
                        fi
                        post_land_mouse_break_armed=0
                    fi
                    land_state_line=$(python3 tools/check_captive_navigation_phase.py \
                        "$tmp_dir/out/MEMDUMP.BIN")
                    echo "After post-LAND mouse command $command: $land_state_line"
                    if "$build_dir/captive_map_dump" --dungeon-handoff-at \
                        "$tmp_dir/out/MEMDUMP.BIN" "$navigation_ds" > "$tmp_dir/landed-map.txt" 2>/dev/null; then
                        map_summary=$(sed -n '1p' "$tmp_dir/landed-map.txt")
                        case "$map_summary" in
                            *"player=("*)
                                landed_runtime=1
                                echo "CAPPO produced an authenticated GM dungeon handoff after mouse command $command: $map_summary"
                                break
                                ;;
                        esac
                    fi
                done
            fi
            if "$build_dir/captive_map_dump" --dungeon-handoff-at \
                "$tmp_dir/out/MEMDUMP.BIN" "$navigation_ds" \
                > "$tmp_dir/landed-map.txt" 2>/dev/null; then
                map_summary=$(sed -n '1p' "$tmp_dir/landed-map.txt")
                case "$map_summary" in
                    *"player=("*)
                        landed_runtime=1
                        echo "CAPPO produced an authenticated GM dungeon handoff: $map_summary"
                        ;;
                esac
            else
                if "$build_dir/captive_map_dump" \
                    "$tmp_dir/out/MEMDUMP.BIN" "$navigation_ds" \
                    > "$tmp_dir/active-map.txt" 2>/dev/null; then
                    echo "CAPPO active DS:$navigation_ds map observed, but it does not pass the GM handoff gate"
                    if "$build_dir/captive_map_dump" --raw-window \
                        "$tmp_dir/out/MEMDUMP.BIN" "$navigation_ds" \
                        > "$tmp_dir/active-map-window.txt" 2>/dev/null; then
                        echo "CAPPO raw active map window at the current post-LAND checkpoint:"
                        cat "$tmp_dir/active-map-window.txt"
                    fi
                    echo "CAPPO active map component state at the current post-LAND checkpoint:"
                    CAPPO_NAVIGATION_DS=$navigation_ds \
                        python3 tools/check_captive_landing_candidates.py \
                        "$tmp_dir/out/MEMDUMP.BIN" --components
                else
                    echo "CAPPO has no decodable active map and no authenticated GM dungeon handoff"
                fi
            fi
            if [ -n "${CAPPO_PRESERVE_LANDED_DUMP:-}" ]; then
                if [ "$landed_runtime" -ne 1 ]; then
                    echo "Cannot preserve a landed dump without an authenticated handoff" >&2
                    exit 1
                fi
                preserve_runtime_snapshot "$tmp_dir/out/MEMDUMP.BIN" \
                    "$CAPPO_PRESERVE_LANDED_DUMP"
            fi
            if [ "${CAPPO_VERIFY_SETUP_TARGET:-0}" = 1 ]; then
                if [ "$landed_runtime" -ne 1 ]; then
                    echo "Cannot verify setup target without an authenticated handoff" >&2
                    exit 1
                fi
                python3 tools/verify_captive_setup_target.py \
                    "$tmp_dir/out/MEMDUMP.BIN" "$navigation_ds" \
                    "$build_dir/captive_gm_map_fingerprint" \
                    --map-helper "$build_dir/captive_map_dump"
            fi
            if [ -n "${CAPPO_PROBE_LANDED_SCANS:-}" ]; then
                if [ "$landed_runtime" -ne 1 ]; then
                    if [ "${CAPPO_COMPARE_LANDED_WALK:-0}" = 1 ]; then
                        echo "Cannot compare a walk without an authenticated handoff" >&2
                        exit 1
                    fi
                    echo "Skipping dungeon movement scans because the authenticated GM handoff is absent"
                else
                    if [ "${CAPPO_COMPARE_LANDED_WALK:-0}" = 1 ]; then
                        copy_runtime_dump "$tmp_dir/walk-start.BIN"
                    fi
                    old_ifs=$IFS
                    IFS=,
                    set -f
                    set -- ${CAPPO_PROBE_LANDED_SCANS}
                    set +f
                    IFS=$old_ifs
                    walk_step=0
                    for scan in "$@"; do
                        case "$scan" in
                            [0-9A-Fa-f][0-9A-Fa-f]) ;;
                            *) echo "invalid CAPPO_PROBE_LANDED_SCANS byte: $scan" >&2; exit 2 ;;
                        esac
                        echo "Probing original landed CAPPO movement scan $scan"
                        send_live_scan "$scan"
                        if [ "${CAPPO_COMPARE_LANDED_WALK:-0}" = 1 ]; then
                            walk_step=$((walk_step + 1))
                            copy_runtime_dump "$tmp_dir/walk-step-$walk_step.BIN"
                        fi
                        land_state_line=$(python3 tools/check_captive_navigation_phase.py \
                            "$tmp_dir/out/MEMDUMP.BIN")
                        if "$build_dir/captive_map_dump" --dungeon-snapshot-at \
                            "$tmp_dir/out/MEMDUMP.BIN" "$navigation_ds" \
                            > "$tmp_dir/landed-map.txt" 2>/dev/null; then
                            map_summary=$(sed -n '1p' "$tmp_dir/landed-map.txt")
                            echo "After scan $scan: $map_summary"
                        else
                            echo "After scan $scan: no CAPPO dungeon map decoded"
                        fi
                    done
                    if [ "${CAPPO_COMPARE_LANDED_WALK:-0}" = 1 ]; then
                        set --
                        step_index=1
                        while [ "$step_index" -le "$walk_step" ]; do
                            set -- "$@" --checkpoint "$tmp_dir/walk-step-$step_index.BIN"
                            step_index=$((step_index + 1))
                        done
                        python3 tools/verify_captive_landed_walk.py \
                            "$tmp_dir/walk-start.BIN" "$tmp_dir/walk-step-$walk_step.BIN" \
                            "$navigation_ds" "$build_dir/captive_map_dump" \
                            "$build_dir/captive_step_fingerprint" "$CAPPO_PROBE_LANDED_SCANS" "$@"
                    fi
                fi
            fi
            if [ -n "${CAPPO_PROBE_LANDED_MOUSE:-}" ]; then
                if [ "$landed_runtime" -ne 1 ]; then
                    echo "Skipping dungeon mouse probes because the authenticated GM handoff is absent"
                else
                    old_ifs=$IFS
                    IFS=,
                    set -f
                    set -- ${CAPPO_PROBE_LANDED_MOUSE}
                    set +f
                    IFS=$old_ifs
                    for command in "$@"; do
                        echo "Probing original landed CAPPO mouse command $command"
                        send_live_mouse_command "$command"
                        land_state_line=$(python3 tools/check_captive_navigation_phase.py \
                            "$tmp_dir/out/MEMDUMP.BIN")
                        echo "After mouse command $command: $land_state_line"
                        if "$build_dir/captive_map_dump" --dungeon-snapshot-at \
                            "$tmp_dir/out/MEMDUMP.BIN" "$navigation_ds" \
                            > "$tmp_dir/landed-map.txt" 2>/dev/null; then
                            sed -n '1p' "$tmp_dir/landed-map.txt"
                        fi
                    done
                fi
            fi
        else
            echo "CAPPO did not resolve point metadata at any searched map scale; keypad 9 was not sent"
        fi
    fi
fi

if [ -n "${CAPPO_MOUSE_PROBE_TSR:-}" ]; then
    python3 - "$tmp_dir/out/MEMDUMP.BIN" \
        "${CAPPO_EXPECT_MOUSE_TSR_MASK:-}" \
        "${CAPPO_EXPECT_IRIS_SEQUENCE_STEPS:-}" \
        "${CAPPO_EXPECT_MOUSE_WAIT_MASK:-}" <<'PY'
from pathlib import Path
import struct
import sys

memory = Path(sys.argv[1]).read_bytes()
marker = b"OCMOUSE1"
positions = []
start = 0
while True:
    position = memory.find(marker, start)
    if position < 0:
        break
    positions.append(position)
    start = position + 1
if len(memory) != 0x100000 or len(positions) != 1:
    raise SystemExit("CAPPO guest mouse TSR marker is missing or ambiguous")
position = positions[0]
ticks = struct.unpack_from("<H", memory, position - 2)[0]
mask = memory[position + len(marker)]
print(f"CAPPO guest mouse TSR: timer_ticks={ticks} sent_mask=0x{mask:02X}")
buttons, mouse_x, mouse_y = struct.unpack_from(
    "<HHH", memory, position + len(marker) + 1)
print(f"CAPPO guest mouse TSR INT 33h: buttons=0x{buttons:04X} "
      f"position=({mouse_x},{mouse_y})")
iris_steps = memory[position + len(marker) + 1 + 6]
print(f"CAPPO guest mouse TSR iris click edges: {iris_steps}")
wait_mask = memory[position + len(marker) + 13]
print(f"CAPPO guest mouse TSR wait predicates: x={'yes' if wait_mask & 1 else 'no'} "
      f"y={'yes' if wait_mask & 2 else 'no'} "
      f"callback={'yes' if wait_mask & 4 else 'no'} "
      f"front_tile={'yes' if wait_mask & 8 else 'no'} "
      f"component={'yes' if wait_mask & 16 else 'no'} "
      f"mask=0x{wait_mask:02X}")
if sys.argv[2]:
    expected = int(sys.argv[2], 0)
    if mask != expected:
        raise SystemExit(f"CAPPO guest mouse TSR mask 0x{mask:02X}, expected 0x{expected:02X}")
if sys.argv[3]:
    expected_steps = int(sys.argv[3], 0)
    if iris_steps != expected_steps:
        raise SystemExit(f"CAPPO guest mouse TSR iris click edges {iris_steps}, "
                         f"expected {expected_steps}")
    if buttons & 1:
        raise SystemExit("CAPPO guest mouse TSR finished the iris sequence with "
                         "the left button still held")
if sys.argv[4]:
    expected_wait_mask = int(sys.argv[4], 0)
    if wait_mask != expected_wait_mask:
        raise SystemExit(f"CAPPO guest mouse TSR wait mask 0x{wait_mask:02X}, "
                         f"expected 0x{expected_wait_mask:02X}")
PY
fi

printf 'quit\n' >&3
exec 3>&-
wait "$harness_pid"
if [ "$route_point_resolved" -ne 1 ]; then
    echo "CAPPO received the route command, but no authentic destination point was selected" >&2
    exit 1
fi
if [ "$require_landing" -eq 1 ] && [ "$landed_runtime" -ne 1 ]; then
    echo "CAPPO did not produce the required authenticated dungeon handoff" >&2
    exit 1
fi
if [ "$orbital_phase_reached" -eq 1 ]; then
    if [ "$landed_runtime" -eq 1 ]; then
        echo "Authentic destination point selected; CAPPO reached orbit and produced a GM-authenticated dungeon handoff"
    else
        echo "Authentic destination point selected; CAPPO reached orbit; authenticated landing/dungeon handoff remains pending"
    fi
else
    echo "Authentic destination point selected; orbit/LAND/dungeon remain pending"
fi
