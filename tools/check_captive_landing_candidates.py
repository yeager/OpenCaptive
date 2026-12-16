#!/usr/bin/env python3
"""Inspect CAPPO landing lookup candidates and hidden marker inventory."""

from pathlib import Path
import os
import struct
import sys
from typing import Dict, List, Tuple


MEMORY_SIZE = 0x100000
DS = int(os.environ.get("CAPPO_NAVIGATION_DS", "1663"), 16)
COMPONENT_DS = int(os.environ.get("CAPPO_COMPONENT_DS", f"{DS:04X}"), 16)
CURSOR_X_OFFSET = 0x92DC
CURSOR_Y_OFFSET = 0x92DE
MAP_SCALE_OFFSET = 0x92DA
POINT_TABLE_OFFSET = 0x93F4
POINT_TABLE_COUNT = 151
MAP_WIDTH = 144
MAP_HEIGHT = 112


def signed_word(data: bytes, offset: int) -> int:
    return struct.unpack_from("<h", data, offset)[0]


def point_coordinate(cursor: int, center: int, scale: int) -> int:
    """Mirror CAPPO D90B/D921/D916/DE58 for one map cursor axis."""
    world = (cursor - center) << scale
    world = max(-0x2800, min(0x2800, world))
    value = ((world - 0x100) & 0xFFFF)
    value = (-value) & 0xFFFF
    base = value & 0xFE00
    remainder = value - base
    if (remainder <= 0x50 or 0x70 < remainder <= 0xC0 or
            0x140 < remainder <= 0x190 or remainder > 0x1B0):
        return -0x8000
    if remainder <= 0x70:
        base = (base - 0xA0) & 0xFFFF
    elif remainder > 0x190:
        base = (base + 0xA0) & 0xFFFF
    return base if base < 0x8000 else base - 0x10000


def projection_residual(point: int, cursor_world: int, marker_offset: int,
                        index: int) -> int:
    """Mirror one DDEF marker-axis calculation as an unsigned 16-bit word."""
    relative_marker = marker_offset - 0x0F
    if index <= 0x32:
        relative_marker *= 2
    return (point + relative_marker + cursor_world + 4) & 0xFFFF


def projected_cursor_candidates(point: int, marker_offset: int, index: int,
                                center: int, scale: int,
                                current_cursor: int) -> List[Tuple[int, int]]:
    """Invert DDEF's marker projection for reachable logical cursor pixels."""
    relative_marker = marker_offset - 0x0F
    if index <= 0x32:
        relative_marker *= 2
    candidates = set()
    scale_step = 1 << scale
    for residual in range(9):
        cursor_world = (-point - relative_marker - 4 + residual) & 0xFFFF
        if cursor_world >= 0x8000:
            cursor_world -= 0x10000
        if not -0x2800 <= cursor_world <= 0x2800:
            continue
        if cursor_world % scale_step:
            continue
        cursor = center + cursor_world // scale_step
        if (cursor - current_cursor) % 4:
            continue
        if point_coordinate(cursor, center, scale) == point:
            candidates.add((cursor, residual))
    return sorted(candidates)


def reachable_axis_points(center: int, scale: int, current: int) -> Dict[int, int]:
    """Find nearest pan-reachable offsets for each original lookup coordinate.

    The logical pan offset can extend beyond the 144x112 drawing window.
    Keyboard pans preserve the offset modulo four.
    """
    if not 0 <= scale <= 8:
        return {}
    step = 1 << scale
    radius = 0x2800 // step
    result: Dict[int, int] = {}
    for offset in range(center - radius, center + radius + 1):
        if (offset - current) % 4:
            continue
        point = point_coordinate(offset, center, scale)
        if point == -0x8000:
            continue
        if point not in result or abs(offset - current) < abs(result[point] - current):
            result[point] = offset
    return result


def main() -> int:
    modes = ("--cells", "--tagged", "--projection", "--projected", "--reachable-unbounded",
             "--components", "--component-groups", "--inventory")
    if len(sys.argv) not in (2, 3, 4) or (len(sys.argv) >= 3 and
                                         sys.argv[2] not in modes) or \
            (len(sys.argv) == 4 and sys.argv[2] not in
             ("--projection", "--projected")) or \
            (len(sys.argv) == 3 and sys.argv[2] == "--projected"):
        print(f"usage: {sys.argv[0]} MEMDUMP.BIN [--cells|--tagged|--reachable-unbounded|--projection [SCALE]|--projected SCALE|--components|--component-groups|--inventory]",
              file=sys.stderr)
        return 2
    mode = sys.argv[2] if len(sys.argv) == 3 else "--reachable"
    if len(sys.argv) == 4:
        mode = sys.argv[2]
    memory = Path(sys.argv[1]).read_bytes()
    if len(memory) != MEMORY_SIZE:
        print("CAPPO dump must be exactly 1048576 bytes", file=sys.stderr)
        return 2

    base = DS * 16
    if mode == "--component-groups":
        if not 0 <= COMPONENT_DS <= 0xFFFF:
            print("CAPPO_COMPONENT_DS must be a 1-4 digit hexadecimal segment",
                  file=sys.stderr)
            return 2
        component_segment_base = COMPONENT_DS * 16
        group_bases = (0x8DC7, 0x8ED5, 0x8FE3, 0x90F1)
        print(f"component_segment=0x{COMPONENT_DS:04X}")
        for group, group_base in enumerate(group_bases, start=1):
            state_records = [
                struct.unpack_from("<HH", memory,
                                   component_segment_base + group_base + 0x36 + i * 4)
                for i in range(24)
            ]
            state_candidates = [
                i for i, (first, _) in enumerate(state_records)
                if (first >> 8) == 0x5B
            ]
            selector_types = (
                memory[component_segment_base + group_base + 0x87],
                memory[component_segment_base + group_base + 0x88],
            )
            selector_candidates = [
                i for i, value in enumerate(selector_types) if value == 0x5B
            ]
            print(f"group={group} base=0x{group_base:04X} "
                  f"state_records=24 state_record_5B_indices="
                  f"{','.join(map(str, state_candidates)) or '-'} "
                  f"selector_event_bytes_87_88=(0x{selector_types[0]:02X},"
                  f"0x{selector_types[1]:02X}) selector_5B_indices="
                  f"{','.join(map(str, selector_candidates)) or '-'}")
        return 0

    if mode == "--inventory":
        discovery_mask, = struct.unpack_from("<H", memory, base + 0x92F2)
        point_types: Dict[int, List[int]] = {}
        for index in range(1, POINT_TABLE_COUNT):
            if index <= 50:
                metadata = base + 0x9650 + (index - 1) * 4
            else:
                metadata = base + 0x9718 + (index - 51) * 4
            marker_type = memory[metadata + 3]
            if marker_type:
                point_types.setdefault(marker_type, []).append(index)

        def describe_points(indices: List[int]) -> str:
            descriptions = []
            for index in indices:
                point_at = base + POINT_TABLE_OFFSET + index * 4
                point_x, point_y = struct.unpack_from("<hh", memory, point_at)
                metadata = (base + 0x9650 + (index - 1) * 4
                            if index <= 50 else
                            base + 0x9718 + (index - 51) * 4)
                marker_x, marker_y, raw_flags = struct.unpack_from(
                    "<BBB", memory, metadata)
                descriptions.append(
                    f"{index}@({point_x},{point_y})/marker({marker_x},{marker_y})"
                    f"/flags(0x{raw_flags:02X})")
            return ",".join(descriptions) or "-"

        next_type = None
        for slot in range(11):
            marker_type = slot + 1
            type_mask, = struct.unpack_from(
                "<H", memory, base + 0x1456 + slot * 2)
            point_indices = point_types.get(marker_type, [])
            selected_next = type_mask & discovery_mask == 0
            if selected_next and next_type is None:
                next_type = marker_type
            print(f"type={marker_type} mask=0x{type_mask:04X} "
                  f"discovery_match={int(not selected_next)} "
                  f"point_count={len(point_indices)} "
                  f"point_indices={','.join(map(str, point_indices)) or '-'} "
                  f"point_records={describe_points(point_indices)}")
        print(f"discovery_mask=0x{discovery_mask:04X}; "
              f"next_reveal_type={next_type if next_type is not None else 'none'}; "
              f"candidate_points={','.join(map(str, point_types.get(next_type, []))) if next_type else '-'}; "
              f"candidate_records={describe_points(point_types.get(next_type, [])) if next_type else '-'}")
        return 0

    if mode == "--components":
        if not 0 <= COMPONENT_DS <= 0xFFFF:
            print("CAPPO_COMPONENT_DS must be a 1-4 digit hexadecimal segment",
                  file=sys.stderr)
            return 2
        component_segment_base = COMPONENT_DS * 16
        print(f"component_segment=0x{COMPONENT_DS:04X}")
        selected = struct.unpack_from(
            "<H", memory, component_segment_base + 0x8DB7)[0]
        record_base = struct.unpack_from(
            "<H", memory, component_segment_base + 0x8DC1)[0]
        print(f"selected_component=0x{selected:04X} component_record_base=0x{record_base:04X}")
        rectangles = []
        for index in range(10):
            rect_at = component_segment_base + 0x9B76 + index * 5
            rectangles.append(tuple(memory[rect_at:rect_at + 5]))
        if record_base == 0:
            for index, (x0, y0, x1, y1, rect_type) in enumerate(rectangles):
                print(f"component[{index}] rect=({x0},{y0})..({x1},{y1}) type={rect_type}")
            print("component event records are not initialized in this runtime state")
            return 0
        state_records = []
        for index in range(24):
            record_at = component_segment_base + record_base + 0x36 + index * 4
            first, second = struct.unpack_from("<HH", memory, record_at)
            state_records.append((first, second))
        for index, (x0, y0, x1, y1, rect_type) in enumerate(rectangles):
            event_a, event_b = state_records[index]
            print(f"component[{index}] rect=({x0},{y0})..({x1},{y1}) type={rect_type} "
                  f"event_words=(0x{event_a:04X},0x{event_b:04X})")
        for index, (event_a, event_b) in enumerate(state_records[10:], start=10):
            print(f"component_state_record[{index}] words="
                  f"(0x{event_a:04X},0x{event_b:04X})")
        reveal_state_records = [
            index for index, (event_a, _) in enumerate(state_records)
            if (event_a >> 8) == 0x5B
        ]
        print("component_state_record_5B_indices=" +
              (",".join(map(str, reveal_state_records)) or "-"))
        if selected in (1, 2, 3, 4) and record_base:
            # CAPPO 4B42 loads the selected component's event list from one
            # of these DGROUP templates, swapping each source word into the
            # runtime record at +0x96.  8419 copies record byte +1 to 92D6;
            # 6DB8 then copies that byte to AH of 92CE.  This makes byte +1
            # the relevant event high-byte candidate, without treating a
            # marker coordinate or a rectangle type as an event.
            template = 0x9AF6 if selected in (1, 3) else 0x9B0C
            table_at = component_segment_base + template
            record_at = component_segment_base + record_base + 0x96
            entries = 0
            reveal_candidates = []
            while entries < 0x1000 and table_at + entries * 2 + 1 < len(memory):
                source_word = struct.unpack_from(
                    "<H", memory, table_at + entries * 2)[0]
                if source_word == 0:
                    break
                component_at = record_at + entries * 4
                if component_at + 4 > len(memory):
                    break
                if memory[component_at + 1] == 0x5B:
                    reveal_candidates.append(entries)
                entries += 1
            terminated = (table_at + entries * 2 + 1 < len(memory) and
                          struct.unpack_from(
                              "<H", memory, table_at + entries * 2)[0] == 0)
            print(f"component_event_list_entries={entries}; "
                  f"terminator={'yes' if terminated else 'no'}; "
                  f"event_5B_candidate_indices=" +
                  (",".join(map(str, reveal_candidates)) or "-"))
        return 0

    scale = struct.unpack_from("<H", memory, base + MAP_SCALE_OFFSET)[0]
    if len(sys.argv) == 4:
        try:
            scale = int(sys.argv[3], 0)
        except ValueError:
            print("SCALE must be an integer from 0 to 8", file=sys.stderr)
            return 2
    cursor_x = struct.unpack_from("<h", memory, base + CURSOR_X_OFFSET)[0]
    cursor_y = struct.unpack_from("<h", memory, base + CURSOR_Y_OFFSET)[0]
    if not 0 <= scale <= 8:
        print(f"CAPPO map scale is outside the original 0..8 range: {scale}",
              file=sys.stderr)
        return 1
    table_base = base + POINT_TABLE_OFFSET
    point_indices: Dict[Tuple[int, int], int] = {}
    for index in range(POINT_TABLE_COUNT):
        point = (signed_word(memory, table_base + index * 4),
                 signed_word(memory, table_base + index * 4 + 2))
        point_indices.setdefault(point, index)

    if mode == "--reachable-unbounded":
        xs = reachable_axis_points(72, scale, cursor_x)
        ys = reachable_axis_points(56, scale, cursor_y)
        candidates = [(index, xs[x], ys[y]) for (x, y), index in point_indices.items()
                      if index and x in xs and y in ys]
        candidates.sort(key=lambda item: (abs(item[1] - cursor_x) +
                                           abs(item[2] - cursor_y), item[0]))
        for index, x, y in candidates:
            print(index, x, y)
        return 0

    if mode == "--projected":
        projected = []
        for index in range(1, POINT_TABLE_COUNT):
            metadata = (base + 0x9650 + (index - 1) * 4
                        if index <= 50 else
                        base + 0x9718 + (index - 51) * 4)
            marker_x, marker_y, flags, marker_type = struct.unpack_from(
                "<BBBB", memory, metadata)
            if not 1 <= marker_type <= 11:
                continue
            point_x, point_y = struct.unpack_from(
                "<hh", memory, table_base + index * 4)
            xs = projected_cursor_candidates(
                point_x, marker_x, index, 72, scale, cursor_x)
            ys = projected_cursor_candidates(
                point_y, marker_y, index, 56, scale, cursor_y)
            for x, residual_x in xs:
                for y, residual_y in ys:
                    world_x = point_coordinate(x, 72, scale)
                    world_y = point_coordinate(y, 56, scale)
                    if point_indices.get((world_x, world_y)) != index:
                        continue
                    projected.append((index, x, y, marker_x, marker_y,
                                      flags, residual_x, residual_y))
        projected.sort(key=lambda item: (
            abs(item[1] - cursor_x) + abs(item[2] - cursor_y), item[0]))
        for index, x, y, marker_x, marker_y, flags, residual_x, residual_y in projected:
            print(index, x, y, marker_x, marker_y,
                  f"flags={flags}",
                  f"residual=({residual_x},{residual_y})", "ddef=pass")
        print(f"matched {len(projected)} logical DDEF marker positions at scale {scale}",
              file=sys.stderr)
        return 0

    # D933 converts the live cursor to world coordinates, then DE31 applies
    # DE58 and searches all 151 entries beginning at DS:93F4. Index zero is
    # CAPPO's no-selection result.
    candidates: List[Tuple[int, int, int]] = []
    step = 1 if mode in ("--cells", "--tagged", "--projection") else 4
    x_start = 0 if step == 1 else cursor_x % step
    y_start = 0 if step == 1 else cursor_y % step
    for target_y in range(y_start, MAP_HEIGHT, step):
        world_y = point_coordinate(target_y, 56, scale)
        for target_x in range(x_start, MAP_WIDTH, step):
            world_x = point_coordinate(target_x, 72, scale)
            point_index = point_indices.get((world_x, world_y))
            if point_index is not None and point_index != 0:
                if mode in ("--tagged", "--projection"):
                    if point_index <= 50:
                        meta = base + 0x9650 + (point_index - 1) * 4 + 3
                    else:
                        meta = base + 0x9718 + (point_index - 51) * 4 + 3
                    if memory[meta] == 0:
                        continue
                candidates.append((point_index, target_x, target_y))

    if mode in ("--cells", "--tagged", "--projection"):
        for index, x, y in candidates:
            if index <= 50:
                meta = base + 0x9650 + (index - 1) * 4 + 3
            else:
                meta = base + 0x9718 + (index - 51) * 4 + 3
            marker = meta - 3
            marker_x, marker_y = memory[marker], memory[marker + 1]
            if mode == "--projection":
                point_x, point_y = signed_word(
                    memory, table_base + index * 4), signed_word(
                    memory, table_base + index * 4 + 2)
                cursor_world_x = max(-0x2800, min(
                    0x2800, (x - 72) << scale))
                cursor_world_y = max(-0x2800, min(
                    0x2800, (y - 56) << scale))
                residual_x = projection_residual(
                    point_x, cursor_world_x, marker_x, index)
                residual_y = projection_residual(
                    point_y, cursor_world_y, marker_y, index)
                inside = residual_x <= 8 and residual_y <= 8
                print(index, x, y, marker_x, marker_y,
                      f"residual=({residual_x},{residual_y})",
                      f"ddef={'pass' if inside else 'reject'}")
            else:
                print(index, x, y, memory[meta])
        print(f"matched {len(candidates)} {mode[2:]} cursor cells",
              file=sys.stderr)
        return 0

    # Visit near points first to reduce original keyboard input while still
    # checking every reachable lookup match at this map scale.
    ordered: List[Tuple[int, int, int]] = []
    current_x, current_y = cursor_x, cursor_y
    while candidates:
        next_candidate = min(
            candidates,
            key=lambda item: abs(item[1] - current_x) + abs(item[2] - current_y))
        candidates.remove(next_candidate)
        ordered.append(next_candidate)
        current_x, current_y = next_candidate[1], next_candidate[2]

    for index, x, y in ordered:
        print(index, x, y)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
