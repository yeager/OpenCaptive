#!/bin/sh
set -eu

data_dir=${1:?usage: $0 LOCAL_DATA_DIRECTORY [BUILD_DIRECTORY]}
build_dir=${2:-build}

# These checks use the interactive native route resolver and LAND transaction.
# Diagnostic probes unlock the selected marker. Saves are round-tripped in
# an isolated temporary directory and removed after each check.
save_dir=$(mktemp -d "${TMPDIR:-/tmp}/opencaptive-routes.XXXXXX")
cleanup() {
    rmdir "$save_dir" 2>/dev/null || echo "Route check directory remains: $save_dir" >&2
}
trap cleanup EXIT
output=$(OPEN_CAPTIVE_ROUTE_CHECK_SAVE_DIR="$save_dir" \
    SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
    "$build_dir/opencaptive" --data "$data_dir" --captive-route-check)
printf '%s\n' "$output"
printf '%s\n' "$output" | grep -qF 'Alternate native landing transaction verified with visited flag' || {
    echo 'Alternate native landing was not verified' >&2
    exit 1
}
printf '%s\n' "$output" | grep -qF 'Reserved landing, seed advance and saved orbit verified' || {
    echo 'Reserved destination seed transition was not verified' >&2
    exit 1
}
for route in 1 43 108 124; do
    output=$(OPEN_CAPTIVE_VERIFY_SETUP_WALK=1 OPEN_CAPTIVE_VERIFY_LIVE_WALK=1 \
    OPEN_CAPTIVE_VERIFY_REENTRY_TICKS=1 \
    OPEN_CAPTIVE_VERIFY_INTERIOR_TICKS=1 \
    OPEN_CAPTIVE_ROUTE_CHECK_SAVE_DIR="$save_dir" \
    SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
        "$build_dir/opencaptive" --data "$data_dir" --captive-route-index-check "$route")
    printf '%s\n' "$output"
    if [ "$route" = 1 ]; then
        printf '%s\n' "$output" | grep -qF 'First-base dungeon abandonment verified' || {
            echo 'Dungeon abandonment was not verified' >&2
            exit 1
        }
        printf '%s\n' "$output" | grep -Eq 'First-base live interior walk verified \([1-9][0-9]* steps, [1-9][0-9]* replans, [1-9][0-9]* ticks\)' || {
            echo 'Native live interior walk was not verified' >&2
            exit 1
        }
        printf '%s\n' "$output" | grep -qF 'Native reentry simulation verified for 452 ticks' || {
            echo 'Native reentry simulation was not verified' >&2
            exit 1
        }
        printf '%s\n' "$output" | grep -Eq 'Phase-three live return walk verified \([1-9][0-9]* ticks\)' || {
            echo 'Native live return walk was not verified' >&2
            exit 1
        }
        printf '%s\n' "$output" | grep -Eq 'Native point 1 live setup walk verified \([1-9][0-9]* ticks, [0-9]+ replans\)' || {
            echo 'Native live setup walk was not verified' >&2
            exit 1
        }
        printf '%s\n' "$output" | grep -qF 'First-base blocked-cell replan verified' || {
            echo 'Blocked-cell replanning was not verified' >&2
            exit 1
        }
        printf '%s\n' "$output" | grep -qF 'Native transition failure rollback verified' || {
            echo 'Native transition rollback was not verified' >&2
            exit 1
        }
        printf '%s\n' "$output" | grep -qF 'Native carving sequence completed in ' || {
            echo 'Native carving sequence was not verified' >&2
            exit 1
        }
        printf '%s\n' "$output" | grep -qF 'Native carving reentry and save verified' || {
            echo 'Native carving reentry was not verified' >&2
            exit 1
        }
    fi
done

# Exercise the presentation restoration path at the first-base setup target.
output=$(OPEN_CAPTIVE_VERIFY_SETUP_RESUME=1 \
    OPEN_CAPTIVE_ROUTE_CHECK_SAVE_DIR="$save_dir" \
    SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
    "$build_dir/opencaptive" --data "$data_dir" --captive-route-index-check 1)
printf '%s\n' "$output" | grep -qF 'Native point 1 loaded setup presentation resumed' || exit 1
echo 'Loaded setup presentation verified'

# The first step at point 136 is a dead end. Recovery and saving work,
# while the route remains incomplete for onward movement.
if output=$(OPEN_CAPTIVE_ROUTE_CHECK_SAVE_DIR="$save_dir" \
    SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
    "$build_dir/opencaptive" --data "$data_dir" --captive-route-index-check 136 2>&1); then
    echo "Unexpected onward passage for route 136" >&2
    exit 1
fi
for expected in 'Native point 136 stranded recovery to orbit passed' \
    'Native point 136 save/load round trip passed' \
    'Native point 136 route audit: first step leads to a dead end'; do
    printf '%s\n' "$output" | grep -qF "$expected" || {
        echo "Missing route 136 result: $expected" >&2
        exit 1
    }
done
echo 'Route 136 dead-end recovery and save/load verified'

# Multiple-instance groups now enter through the runtime schedule.
for route in 60 128; do
    OPEN_CAPTIVE_ROUTE_CHECK_SAVE_DIR="$save_dir" \
        SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
        "$build_dir/opencaptive" --data "$data_dir" --captive-route-index-check "$route"
done

# Route 140 has an isolated landing and still supports recovery and saving.
output=$(OPEN_CAPTIVE_ROUTE_CHECK_SAVE_DIR="$save_dir" \
    SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
    "$build_dir/opencaptive" --data "$data_dir" --captive-route-index-check 140 2>&1) && {
    echo 'Unexpected immediate passage for route 140' >&2
    exit 1
}
printf '%s\n' "$output" | grep -qF 'Native point 140 save/load round trip passed' || exit 1
printf '%s\n' "$output" | grep -qF 'Native point 140 route audit: landing has no immediate passage' || exit 1
echo 'Route 140 isolated landing and save/load verified'

# These original GM maps have no immediately traversable neighbor. LAND and
# saving must succeed while the movement audit continues to report the gap.
for route in 68 88; do
    output=$(OPEN_CAPTIVE_ROUTE_CHECK_SAVE_DIR="$save_dir" \
        SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
        "$build_dir/opencaptive" --data "$data_dir" --captive-route-index-check "$route" 2>&1) && {
        echo "Unexpected immediate passage for route $route" >&2
        exit 1
    }
    printf '%s\n' "$output" | grep -qF "Native point $route save/load round trip passed" || exit 1
    printf '%s\n' "$output" | grep -qF "Native point $route route audit: landing has no immediate passage" || exit 1
    if [ "$route" = 43 ]; then
        printf '%s\n' "$output" | grep -qF 'Native setup landing abandonment verified' || exit 1
    fi
    echo "Route $route landed and saved without an immediate passage"
done

# Optional full Mission 0001 point-table audit. Unmarked entries must remain
# unselectable, and every marked entry is checked above.
if [ "${CAPTIVE_EXHAUSTIVE_ROUTES:-0}" = 1 ]; then
    for route in $(seq 1 150); do
        case "$route" in
            1|43|60|68|88|108|124|128|136|140) continue ;;
        esac
        if output=$(SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
            "$build_dir/opencaptive" --data "$data_dir" --captive-route-index-check "$route" 2>&1); then
            echo "Unexpectedly accepted unmarked route $route" >&2
            exit 1
        fi
        if ! printf '%s\n' "$output" | grep -qF "Native point $route route audit: no landing marker"; then
            echo "Unexpected result for unmarked route $route" >&2
            exit 1
        fi
    done
    echo "All Mission 0001 point-table entries audited"
fi
