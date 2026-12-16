#!/bin/sh
set -eu

data_dir=${1:?usage: $0 LOCAL_DATA_DIRECTORY [BUILD_DIRECTORY]}
build_dir=${2:-build}

# These checks use the interactive native route resolver and LAND transaction.
# Diagnostic probes unlock the selected marker without changing local saves.
for route in 43 108 124 136; do
    SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
        "$build_dir/opencaptive" --data "$data_dir" --captive-route-index-check "$route"
done

# Unsupported landings must fail before replacing the current game state.
# These are diagnostic route indices for the local Mission 0001 data.
for route in 60 68 88 128 140; do
    case "$route" in
        68|88) reason='landing cell has no verified exit' ;;
        *) reason='GM multiple-instance placement unavailable' ;;
    esac
    if output=$(SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
        "$build_dir/opencaptive" --data "$data_dir" --captive-route-index-check "$route" 2>&1); then
        echo "Unexpectedly accepted unsupported route $route" >&2
        exit 1
    fi
    if ! printf '%s\n' "$output" | grep -F "Native point $route landing: $reason"; then
        echo "Unexpected failure for route $route" >&2
        exit 1
    fi
done
