#!/bin/sh
set -eu

# Issue a desktop click at DOS mouse coordinates in the windowed CAPPO session.
# This does not prove CAPPO's guest mouse dispatcher received the click.
dosbox_pid=${1:?usage: $0 DOSBOX_X_PID DOS_MOUSE_X DOS_MOUSE_Y}
x=${2:?usage: $0 DOSBOX_X_PID DOS_MOUSE_X DOS_MOUSE_Y}
y=${3:?usage: $0 DOSBOX_X_PID DOS_MOUSE_X DOS_MOUSE_Y}
case "$dosbox_pid" in
    ''|*[!0-9]*) echo "DOSBox-X PID must be a positive decimal integer" >&2; exit 2 ;;
esac
case "$x:$y" in
    *[!0-9:]*|:*) echo "DOS mouse coordinates must be decimal integers" >&2; exit 2 ;;
esac
[ "$x" -le 320 ] && [ "$y" -le 200 ] || {
    echo "DOS mouse coordinates must be within 0..320 by 0..200" >&2
    exit 2
}
command -v swift >/dev/null 2>&1 || {
    echo "host mouse probing requires Swift with macOS AppKit/CoreGraphics" >&2
    exit 2
}
command -v cliclick >/dev/null 2>&1 || {
    echo "host mouse probing requires cliclick" >&2
    exit 2
}

# The verifier profile uses a 640x400 viewport (the DOS image is doubled from
# 320x200). Debugger mode may center it in a 720x432 window; normal mode uses
# a 640x432 window. Query the actual DOSBox window via CoreGraphics and activate
# its process with AppKit, avoiding System Events accessibility permissions.
window_geometry=$(swift - "$dosbox_pid" <<'SWIFT'
import AppKit
import CoreGraphics
import Foundation

guard CommandLine.arguments.count == 2,
      let pidValue = Int32(CommandLine.arguments[1]),
      let app = NSRunningApplication(processIdentifier: pid_t(pidValue)) else {
    fputs("could not find the DOSBox-X process\n", stderr)
    exit(1)
}
guard app.activate(options: [.activateIgnoringOtherApps]) else {
    fputs("could not activate the DOSBox-X process\n", stderr)
    exit(1)
}
Thread.sleep(forTimeInterval: 0.3)
guard NSWorkspace.shared.frontmostApplication?.processIdentifier == pid_t(pidValue) else {
    fputs("DOSBox-X did not become the foreground application\n", stderr)
    exit(1)
}

let pidKey = kCGWindowOwnerPID as String
let nameKey = kCGWindowName as String
let boundsKey = kCGWindowBounds as String
let windows = CGWindowListCopyWindowInfo(
    [.optionOnScreenOnly, .excludeDesktopElements], kCGNullWindowID
) as? [[String: Any]] ?? []
let owned = windows.filter { ($0[pidKey] as? Int) == Int(pidValue) }
let selected = owned.first { window in
    let title = (window[nameKey] as? String ?? "").uppercased()
    return title.contains("CAPPO") || title.contains("INTRO")
} ?? owned.first { window in
    guard let bounds = window[boundsKey] as? [String: Any],
          let width = bounds["Width"] as? Double,
          let height = bounds["Height"] as? Double else { return false }
    return width >= 640 && (height == 432 || height == 432.0)
}
guard let selected,
      let bounds = selected[boundsKey] as? [String: Any],
      let x = bounds["X"] as? Double,
      let y = bounds["Y"] as? Double,
      let width = bounds["Width"] as? Double,
      let height = bounds["Height"] as? Double else {
    fputs("could not find an on-screen DOSBox-X game window for the process\n", stderr)
    exit(1)
}
print("\(Int(x)),\(Int(y)),\(Int(width)),\(Int(height))")
SWIFT
) || {
    echo "could not read the on-screen DOSBox-X game window" >&2
    exit 1
}
window_x=$(printf '%s\n' "$window_geometry" | awk -F ', *' '{print $1}')
window_y=$(printf '%s\n' "$window_geometry" | awk -F ', *' '{print $2}')
window_width=$(printf '%s\n' "$window_geometry" | awk -F ', *' '{print $3}')
window_height=$(printf '%s\n' "$window_geometry" | awk -F ', *' '{print $4}')
case "$window_x:$window_y:$window_width:$window_height" in
    *[!0-9:]*|:*|*::*)
        echo "could not read the CAPPO DOSBox-X window geometry" >&2
        exit 1
        ;;
esac
[ "$window_width" -ge 640 ] && [ "$window_width" -le 720 ] && \
    [ "$window_height" -eq 432 ] || {
    echo "CAPPO DOSBox-X window must be 640x432 or 720x432 points; found ${window_width}x${window_height}" >&2
    exit 1
}

game_left_offset=$(((window_width - 640) / 2))
screen_x=$((window_x + game_left_offset + x * 2))
screen_y=$((window_y + 32 + y * 2))
echo "Host click at DOS mouse ($x,$y), desktop point ($screen_x,$screen_y)"
cliclick "c:$screen_x,$screen_y"
