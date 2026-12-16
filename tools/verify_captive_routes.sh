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
