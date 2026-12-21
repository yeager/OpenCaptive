#!/usr/bin/env python3
"""Compare landing-neighbor movement against local GM and CAPPO emulation.

The comparison uses GM's translated map before CAPPO runtime modifications.
It does not establish a complete landing handoff or record-dependent movement.
No executable, map or memory image is written.
"""
import argparse
from collections import Counter
import heapq
from pathlib import Path
import struct
import subprocess
import sys
from verify_captive_gm_map import (load_gm_image, original_map_bytes,
                                   read_dos_executable, unpack_lzexe)


def step_blocked(status, target, live_interior=False):
    """Apply the player continuation's special statuses when requested."""
    return bool((status & 0x80 and not (live_interior and status in (0xFA, 0xFB, 0xFD)))
                or target & 0x80)


def reachable_cells(blocks, start, width=64, height=32):
    """Return cells reachable through directed CAPPO movement edges."""
    if len(blocks) != width * height * 4 or not (
        0 <= start[0] < width and 0 <= start[1] < height
    ):
        raise ValueError("invalid movement graph")
    visited = {start}
    queue = [start]
    for x, y in queue:
        for direction, (dx, dy) in enumerate(((0, -1), (-1, 0), (0, 1), (1, 0))):
            nx, ny = x + dx, y + dy
            if not (0 <= nx < width and 0 <= ny < height):
                continue
            if blocks[(y * width + x) * 4 + direction] or (nx, ny) in visited:
                continue
            visited.add((nx, ny))
            queue.append((nx, ny))
    return visited


def return_connection_verified(original_reachable, native_reachable, target):
    """Require both graphs to reach the edge, including when both are sealed."""
    return target in original_reachable and target in native_reachable


def minimum_blocked_steps(blocks, start, goal, width=64, height=32):
    """Return blocked destination cells on a path minimizing blocks, then length.

    Edges use CAPPO's north, west, south, east ordering. This is a static
    diagnostic and does not imply that a blocked edge can be opened in play.
    """
    if len(blocks) != width * height * 4 or any(
        not (0 <= x < width and 0 <= y < height) for x, y in (start, goal)
    ):
        raise ValueError("invalid movement graph")
    distance = {start: (0, 0)}
    previous = {}
    queue = [(0, 0, *start)]
    while queue:
        blocked, steps, x, y = heapq.heappop(queue)
        if distance[(x, y)] != (blocked, steps):
            continue
        if (x, y) == goal:
            break
        for direction, (dx, dy) in enumerate(((0, -1), (-1, 0), (0, 1), (1, 0))):
            nx, ny = x + dx, y + dy
            if not (0 <= nx < width and 0 <= ny < height):
                continue
            is_blocked = bool(blocks[(y * width + x) * 4 + direction])
            cost = (blocked + is_blocked, steps + 1)
            if cost < distance.get((nx, ny), (float("inf"), float("inf"))):
                distance[(nx, ny)] = cost
                previous[(nx, ny)] = ((x, y), is_blocked)
                heapq.heappush(queue, (*cost, nx, ny))
    result = []
    pos = goal
    while pos != start:
        parent, is_blocked = previous[pos]
        if is_blocked:
            result.append(pos)
        pos = parent
    return list(reversed(result))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("gm_exe", type=Path)
    parser.add_argument("cappo_exe", type=Path)
    parser.add_argument("native_helper", type=Path)
    parser.add_argument("--all-cells", action="store_true",
                        help="compare every in-bounds map step before runtime changes")
    parser.add_argument("--live-interior", action="store_true",
                        help="compare the native phase-three movement gate on a fresh map")
    parser.add_argument("--live-map-stdin", action="store_true",
                        help="compare a captured local map and native movement graph from stdin")
    parser.add_argument("--return-connectivity", action="store_true",
                        help="compare static phase-three connectivity to the GM return edge")
    parser.add_argument("--require-return-reachable", action="store_true",
                        help="fail if either static graph cannot reach the return edge")
    parser.add_argument("--return-start", nargs=2, type=int, metavar=("X", "Y"),
                        help="use a live checkpoint position for the static return search")
    parser.add_argument("--setup-connectivity", action="store_true",
                        help="compare static landing-to-waypoint graphs (requires --all-cells)")
    parser.add_argument("--explain-connectivity", action="store_true",
                        help="summarize minimum blocked steps when the waypoint is unreachable")
    parser.add_argument("params", nargs=4, type=lambda s: int(s, 0))
    args = parser.parse_args()
    if args.setup_connectivity and not args.all_cells:
        parser.error("--setup-connectivity requires --all-cells")
    if args.explain_connectivity and not args.setup_connectivity:
        parser.error("--explain-connectivity requires --setup-connectivity")
    if args.setup_connectivity and args.params[2] != 2:
        parser.error("--setup-connectivity requires GM selector 2")
    if args.live_interior and (not args.all_cells or args.setup_connectivity or args.params[2] != 0):
        parser.error("--live-interior requires --all-cells and GM selector 0")
    if args.return_connectivity and not args.live_interior:
        parser.error("--return-connectivity requires --live-interior")
    if args.require_return_reachable and not args.return_connectivity:
        parser.error("--require-return-reachable requires --return-connectivity")
    if args.live_map_stdin and not (args.live_interior and args.all_cells and args.return_start):
        parser.error("--live-map-stdin requires --live-interior, --all-cells and --return-start")
    if args.return_start and (not args.return_connectivity or not
                             (0 <= args.return_start[0] < 64 and 0 <= args.return_start[1] < 32)):
        parser.error("--return-start requires --return-connectivity and an in-bounds position")
    if any(not 0 <= p <= 65535 for p in args.params):
        parser.error("parameters must be 16-bit words")
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
    from unicorn.x86_const import (UC_X86_REG_AX, UC_X86_REG_BX,
        UC_X86_REG_CX, UC_X86_REG_DX, UC_X86_REG_DI, UC_X86_REG_SI,
        UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS, UC_X86_REG_SP,
        UC_X86_REG_EFLAGS, UC_X86_REG_IP)
    gm = load_gm_image(read_dos_executable(args.gm_exe, "GM.EXE"))
    map_state = original_map_bytes(gm, args.params, args.setup_connectivity,
                                   include_boundary=args.return_connectivity)
    cells, x, y = map_state[:3]
    waypoint = map_state[3:] if args.setup_connectivity else None
    if not (x < 64 and y < 32):
        raise ValueError("GM landing position is outside the map")
    landing = (x, y)
    if args.live_map_stdin:
        payload = sys.stdin.buffer.read(2048 + 32 + 8192 + 1)
        if len(payload) != 2048 + 32 + 8192 or any(b not in (48, 49) for b in payload[2080:]):
            raise ValueError("invalid local oracle input")
        cells = payload[:2048]
        live_records = payload[2048:2080]
        native = [b - 48 for b in payload[2080:]]
    else:
        native = list(map(int, subprocess.check_output(
            [str(args.native_helper.resolve()),
             "--generated-live-steps" if args.live_interior else
             "--generated-setup-steps" if args.setup_connectivity else
             "--generated-map-steps" if args.all_cells else "--generated-landing",
             *map(str, args.params)]).split()))
    if len(native) != (64 * 32 * 4 if args.all_cells else 4) or any(n not in (0, 1) for n in native):
        raise ValueError("invalid native landing classification")
    image = bytearray(unpack_lzexe(read_dos_executable(args.cappo_exe, "CAPPO.EXE")))
    if image[0x6284:0x6288] != bytes.fromhex("53518aeb"):
        raise ValueError("unexpected CAPPO movement helper")
    if image[0x233f:0x2342] != bytes.fromhex("b83f0e"):
        raise ValueError("unexpected CAPPO record segment load")
    if image[0x4b8a:0x4b95] != bytes.fromhex("bf975eb92800b8fffff3ab"):
        raise ValueError("unexpected CAPPO record initialization")
    # Relocate the record segment to DS and reproduce its fresh FFFF fill.
    image[0x2340:0x2342] = bytes.fromhex("0030")
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, bytes(image))
    data = 0x30000
    cpu.mem_write(data + 0x5e97, bytes([0xff]) * 80)
    if args.live_map_stdin:
        for bank, address in enumerate((0x5ea3, 0x5eb3)):
            for i in range(4):
                at = (bank * 4 + i) * 4
                cpu.mem_write(data + address - 4 * i, live_records[at:at + 4])
    cpu.mem_write(data + 0x8CFD, struct.pack("<H", 1 if args.setup_connectivity else 3))
    cpu.mem_write(data + 0x7CB3, cells)
    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x3000),
                       (UC_X86_REG_SS, 0x9000), (UC_X86_REG_EFLAGS, 2)):
        cpu.reg_write(reg, value)
    differences = passages = record_steps = checked = landing_differences = 0
    differing_codes = Counter()
    differing_edges = Counter()
    original_blocks = [True] * (64 * 32 * 4) if (args.setup_connectivity or args.return_connectivity) else None
    origins = ((px, py) for py in range(32) for px in range(64)) if args.all_cells else [(x, y)]
    for (x, y), direction in ((origin, d) for origin in origins for d in range(4)):
        nx = x + (0, -1, 0, 1)[direction]
        ny = y + (-1, 0, 1, 0)[direction]
        if args.all_cells and not (0 <= nx < 64 and 0 <= ny < 32):
            continue
        if 0 <= nx < 64 and 0 <= ny < 32:
            code = cells[ny * 64 + nx] & 0x7F
            if code == 0x1B or 0x50 <= code <= 0x5F:
                record_steps += 1
        cpu.mem_write(0x9FFFC, b"\x00\x70")
        for reg, value in ((UC_X86_REG_SP, 0xFFFC), (UC_X86_REG_CX, x),
                           (UC_X86_REG_BX, y), (UC_X86_REG_DX, direction),
                           (UC_X86_REG_AX, 0), (UC_X86_REG_DI, 0),
                           (UC_X86_REG_SI, 0)):
            cpu.reg_write(reg, value)
        cpu.emu_start(0x16284, 0x17000, count=3000)
        if cpu.reg_read(UC_X86_REG_IP) != 0x7000:
            raise ValueError("movement helper did not return")
        status = cpu.reg_read(UC_X86_REG_CX) >> 8
        target = cpu.mem_read(data + cpu.reg_read(UC_X86_REG_DI), 1)[0]
        # The phase-three player continuation at 7E5B accepts these three
        # special statuses after 6284. The destination marker still blocks.
        blocked = step_blocked(status, target, args.live_interior)
        passages += not blocked
        index = (y * 64 + x) * 4 + direction if args.all_cells else direction
        if original_blocks is not None:
            original_blocks[index] = blocked
        if blocked != bool(native[index]):
            differences += 1
            if (nx, ny) == landing:
                landing_differences += 1
            code = cells[ny * 64 + nx] if 0 <= nx < 64 and 0 <= ny < 32 else -1
            differing_codes[code] += 1
            if args.live_interior:
                differing_edges[(cells[y * 64 + x] & 0x7f, code & 0x7f,
                                 direction, blocked)] += 1
        checked += 1
    record_label = "live-record" if args.live_map_stdin else "fresh-record"
    print(f"{'Map' if args.all_cells else 'Landing'} directions checked={checked}, original passages={passages}, "
          f"differences={differences}, {record_label} steps={record_steps}")
    connectivity_difference = False
    return_unreachable = False
    if args.return_connectivity:
        target = (map_state[3], 0)
        start = tuple(args.return_start) if args.return_start else landing
        if not 0 <= target[0] < 64:
            raise ValueError("GM return edge is outside the map")
        original_reachable = reachable_cells(original_blocks, start)
        native_reachable = reachable_cells(native, start)
        connectivity_difference = original_reachable != native_reachable
        return_unreachable = args.require_return_reachable and not return_connection_verified(
            original_reachable, native_reachable, target)
        print(f"Static return connectivity: start={start}, edge={target}, "
              f"original reachable={target in original_reachable}, "
              f"native reachable={target in native_reachable}, "
              f"graph differences={len(original_reachable ^ native_reachable)}")
        print(f"Static return component: original cells={len(original_reachable)}, "
              f"native cells={len(native_reachable)}")
        if args.live_map_stdin:
            print(f"Live reachable cells: original={len(original_reachable)}, "
                  f"native={len(native_reachable)}")
            if target not in original_reachable:
                blocked = minimum_blocked_steps(original_blocks, start, target)
                marked = sum(bool(cells[by * 64 + bx] & 0x80) for bx, by in blocked)
                print(f"Minimum blocked return steps={len(blocked)}, marked={marked}")
        for name, blocks, reached in (("original", original_blocks, original_reachable),
                                      ("native", native, native_reachable)):
            if target not in reached:
                blocked = minimum_blocked_steps(blocks, start, target)
                codes = Counter(cells[by * 64 + bx] & 0x7f for bx, by in blocked)
                summary = ", ".join(f"{code:02x}={count}" for code, count in sorted(codes.items()))
                print(f"{name} minimum blocked return steps={len(blocked)}, destination codes: {summary}")
    elif original_blocks is not None:
        if not (0 <= waypoint[0] < 64 and 0 <= waypoint[1] < 32):
            raise ValueError("GM setup waypoint is outside the map")

        original_reachable = reachable_cells(original_blocks, landing)
        native_reachable = reachable_cells(native, landing)
        connectivity_difference = original_reachable != native_reachable
        print(f"Static setup connectivity: landing={landing}, waypoint={waypoint}, "
              f"original cells={len(original_reachable)}, native cells={len(native_reachable)}, "
              f"original waypoint reachable={waypoint in original_reachable}, "
              f"native waypoint reachable={waypoint in native_reachable}, "
              f"graph differences={len(original_reachable ^ native_reachable)}")
        if args.explain_connectivity:
            for name, blocks, reached in (("original", original_blocks, original_reachable),
                                          ("native", native, native_reachable)):
                if waypoint in reached:
                    continue
                blocked = minimum_blocked_steps(blocks, landing, waypoint)
                codes = Counter(cells[by * 64 + bx] & 0x7f for bx, by in blocked)
                summary = ", ".join(f"{code:02x}={count}" for code, count in sorted(codes.items()))
                print(f"{name} minimum blocked steps={len(blocked)}, destination codes: {summary}")
    if differing_codes:
        print("Differing destination codes: " + ", ".join(
            f"{code:02x}={count}" for code, count in sorted(differing_codes.items())))
        print(f"Differences entering the GM landing marker: {landing_differences}")
    if differing_edges:
        print("Live edge differences (origin, destination, direction, original blocked): " +
              ", ".join(f"{a:02x}/{b:02x}/{d}/{int(v)}={n}"
                        for (a, b, d, v), n in sorted(differing_edges.items())))
    return int(differences != 0 or connectivity_difference or return_unreachable)


if __name__ == "__main__":
    raise SystemExit(main())
