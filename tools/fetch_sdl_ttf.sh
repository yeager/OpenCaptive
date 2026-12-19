#!/usr/bin/env bash
set -euo pipefail

# Fetch the same SDL_ttf release as the Windows workflow.
git -c http.lowSpeedLimit=1000 -c http.lowSpeedTime=30 clone \
  --depth 1 --branch release-3.2.2 https://github.com/libsdl-org/SDL_ttf.git SDL3_ttf-src

for attempt in 1 2 3; do
  if git -c http.lowSpeedLimit=1000 -c http.lowSpeedTime=30 \
      -C SDL3_ttf-src submodule update --init --recursive; then
    exit 0
  fi
  if [ "$attempt" -lt 3 ]; then sleep "$((attempt * 5))"; fi
done
echo "SDL_ttf submodule download failed after three attempts" >&2
exit 1
