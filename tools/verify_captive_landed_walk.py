#!/usr/bin/env python3
"""Compare a local CAPPO walk endpoint with native movement from its start."""
import argparse
import re
import subprocess


def snapshot_position(helper, dump, segment):
    line = subprocess.check_output(
        [helper, "--dungeon-snapshot-at", dump, segment], text=True)
    match = re.search(r"player=\((\d+),(\d+)\) facing=(\d+)", line)
    if not match:
        raise ValueError("invalid dungeon snapshot summary")
    return tuple(map(int, match.groups()))


def walk_positions(output, scans):
    lines = output.splitlines()
    if len(lines) != len(scans) + 1:
        raise ValueError("invalid native walk length")
    start = lines[0].split()
    if len(start) != 4 or start[0] != "start":
        raise ValueError("invalid native walk start")
    positions = [tuple(map(int, start[1:]))]
    for line, scan in zip(lines[1:], scans):
        words = line.split()
        if len(words) != 5 or words[0] != scan or words[1] not in ("0", "1"):
            raise ValueError("invalid native walk step")
        positions.append(tuple(map(int, words[2:])))
    return positions


def compare_checkpoints(helper, checkpoints, segment, positions):
    if len(checkpoints) != len(positions) - 1:
        raise ValueError("one original checkpoint is required per scan")
    matches = True
    for index, (dump, native) in enumerate(zip(checkpoints, positions[1:]), 1):
        original = snapshot_position(helper, dump, segment)
        if original != native:
            print(f"Step {index}: CAPPO={original}, native={native}")
            matches = False
    return matches


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("start")
    parser.add_argument("end")
    parser.add_argument("segment")
    parser.add_argument("map_helper")
    parser.add_argument("walk_helper")
    parser.add_argument("scans", help="comma-separated movement scans 47,49,48,50,4B,4D")
    parser.add_argument("--checkpoint", action="append", default=[],
                        help="original dump after each scan, in order")
    args = parser.parse_args()
    scans = [scan.upper() for scan in args.scans.split(",")]
    if not scans or any(scan not in ("47", "49", "48", "50", "4B", "4D") for scan in scans):
        parser.error("only movement scans 47, 49, 48, 50, 4B and 4D are supported")
    start = snapshot_position(args.map_helper, args.start, args.segment)
    end = snapshot_position(args.map_helper, args.end, args.segment)
    output = subprocess.check_output(
        [args.walk_helper, "--snapshot-walk", args.start, args.segment, *scans],
        text=True)
    positions = walk_positions(output, scans)
    print(f"CAPPO start={start}, native start={positions[0]}")
    print(f"CAPPO endpoint={end}, native endpoint={positions[-1]}")
    steps_match = compare_checkpoints(args.map_helper, args.checkpoint, args.segment,
                                      positions) if args.checkpoint else True
    return int(start != positions[0] or end != positions[-1] or not steps_match)


if __name__ == "__main__":
    raise SystemExit(main())
