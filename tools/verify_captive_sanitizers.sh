#!/bin/sh
# Build isolated native rendering, navigation and save tests with sanitizers.
set -eu

if [ "$#" -ne 0 ] && { [ "$#" -ne 2 ] || [ "$1" != "--local-data" ]; }; then
    echo "Usage: $0 [--local-data LOCAL_CAPTIVE_DIRECTORY]" >&2
    exit 2
fi
if [ "$#" -eq 2 ] && [ ! -d "$2" ]; then
    echo "Local Captive directory not found" >&2
    exit 2
fi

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

# Original media is optional and remains on the local machine. The live flow
# exercises the instrumented executable in isolated save profiles.
if [ "$#" -eq 2 ]; then
    cmake --build "$build" --target opencaptive --parallel 8
    UBSAN_OPTIONS=halt_on_error=1 ASAN_OPTIONS=detect_leaks=0 \
        python3 "$root/tools/verify_captive_local_flow.py" "$2" "$build" --timeout 360
fi
