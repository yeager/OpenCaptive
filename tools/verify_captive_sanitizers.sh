#!/bin/sh
# Build isolated native rendering, navigation and save tests with sanitizers.
set -eu

root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
build=$(mktemp -d "${TMPDIR:-/tmp}/opencaptive-sanitizers.XXXXXX")
cleanup() {
    rm -rf "$build"
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM

cmake -S "$root" -B "$build" -DCMAKE_BUILD_TYPE=Debug \
    '-DCMAKE_C_FLAGS=-fsanitize=address,undefined -fno-omit-frame-pointer' \
    '-DCMAKE_EXE_LINKER_FLAGS=-fsanitize=address,undefined'
cmake --build "$build" --target test_holamap test_viewport test_save_load \
    test_captive_dungeon_runtime test_renderer_map test_custom_features --parallel 8

# LeakSanitizer is unavailable on some Apple platforms.
UBSAN_OPTIONS=halt_on_error=1 ASAN_OPTIONS=detect_leaks=0 \
    ctest --test-dir "$build" -R '^(holamap|viewport|save_load|captive_dungeon_runtime|renderer_map|custom_features)$' \
    --output-on-failure
