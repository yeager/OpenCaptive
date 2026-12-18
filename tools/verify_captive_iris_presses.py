#!/usr/bin/env python3
"""Compare native iris presses with local CAPPO, without exporting game data."""
import argparse
import ctypes
import hashlib
import itertools
from pathlib import Path
import re

from verify_captive_gm_map import unpack_lzexe


class MapCell(ctypes.Structure):
    _fields_ = [
        ("type", ctypes.c_int), ("wall_tex", ctypes.c_uint8 * 4),
        ("floor_tex", ctypes.c_uint8), ("ceil_tex", ctypes.c_uint8),
        ("ornament", ctypes.c_int * 4), ("item_id", ctypes.c_uint8),
        ("creature_id", ctypes.c_uint8), ("flags", ctypes.c_uint8),
        ("captive_code", ctypes.c_uint8), ("captive_aux", ctypes.c_uint8),
        ("captive_iris_index", ctypes.c_uint8), ("gm_source_type", ctypes.c_uint16),
        ("gm_selector", ctypes.c_uint16), ("ca_segments", ctypes.c_uint8),
        ("ca_thickness", ctypes.c_uint8),
    ]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path, help="Local packed CAPPO.EXE")
    parser.add_argument("library", type=Path, help="Shared build of captive_iris.c")
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
    from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS,
                                   UC_X86_REG_SP, UC_X86_REG_DI, UC_X86_REG_BX,
                                   UC_X86_REG_DX, UC_X86_REG_CX, UC_X86_REG_IP)

    source = (Path(__file__).resolve().parents[1] /
              "src/data/captive_cappo_navigation_data.c").read_text()
    expected = re.search(r'define CAPPO_PACKED_SHA256\s*\\\s*"([0-9a-f]{64})"', source)
    packed = args.cappo.read_bytes()
    if not expected or hashlib.sha256(packed).hexdigest() != expected[1]:
        raise SystemExit("Unrecognized CAPPO executable")
    module = unpack_lzexe(packed)
    if module[0x7A5A:0x7A62] != bytes.fromhex("83c70233c083fa4b"):
        raise SystemExit("Unexpected CAPPO iris entry")

    lib = ctypes.CDLL(str(args.library.resolve()))
    restore = lib.captive_iris_restore_record
    restore.argtypes = [ctypes.POINTER(MapCell), ctypes.c_uint16, ctypes.c_bool]
    restore.restype = ctypes.c_bool
    press = lib.captive_iris_press
    press.argtypes = [ctypes.POINTER(MapCell), ctypes.c_uint]
    press.restype = ctypes.c_bool

    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, module)
    # Skip the mouse/presentation call. Stop before the redraw continuation.
    cpu.mem_write(0x17AA1, b"\x90\x90\x90")
    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x1E3F),
                       (UC_X86_REG_SS, 0x9000)):
        cpu.reg_write(reg, value)
    opened = []

    def redraw(uc, address, size, data):
        opened.append(True)
        uc.emu_stop()

    # Execute the redraw's map lookup before stopping. The lookup must leave
    # the dungeon map unchanged even when the iris reaches its open state.
    cpu.hook_add(UC_HOOK_CODE, redraw, begin=0x174E7, end=0x174E7)
    data = 0x1E3F0
    record_address = data + 0x6000
    map_address = data + 0x7CB3
    map_checks = 0
    corners = ((70, 80), (136, 80), (70, 145), (136, 145))
    compared = 0
    reopened_compared = 0
    for index in range(24):
        initial = ((index & 15) << 12) | (index >> 4)
        for inputs in itertools.product(range(4), repeat=4):
            cell = MapCell()
            if not restore(ctypes.byref(cell), initial, False):
                raise SystemExit("Native initial record rejected")
            cpu.mem_write(record_address, initial.to_bytes(2, "little"))
            # Use synthetic map bytes, including both marker states. No
            # original map data is written to disk.
            map_bytes = bytearray((i * 37 + index) & 0xFF for i in range(2048))
            map_bytes[21 * 64 + 22] = 0x44 | ((index & 1) << 7)
            cpu.mem_write(map_address, bytes(map_bytes))
            cpu.mem_write(data + 0x5E95, bytes((22, 21)))
            cell.captive_code = 0x44
            cell.flags = (index & 1) << 7
            for corner in inputs:
                x, y = corners[corner]
                opened.clear()
                for reg, value in ((UC_X86_REG_SP, 0xFFFC), (UC_X86_REG_DI, 0x5FFE),
                                   (UC_X86_REG_BX, x), (UC_X86_REG_DX, y),
                                   (UC_X86_REG_CX, 0)):
                    cpu.reg_write(reg, value)
                cpu.mem_write(0x9FFFC, b"\x00\x70")
                cpu.emu_start(0x17A5A, 0x17000, count=300)
                if not opened and cpu.reg_read(UC_X86_REG_IP) != 0x7000:
                    raise SystemExit("CAPPO press did not return")
                if bytes(cpu.mem_read(map_address, len(map_bytes))) != map_bytes:
                    raise SystemExit(f"CAPPO changed the map at iris index {index}")
                map_checks += 1
                word = int.from_bytes(cpu.mem_read(record_address, 2), "little")
                expected_cell = MapCell()
                if not restore(ctypes.byref(expected_cell), word, bool(opened)):
                    raise SystemExit("CAPPO produced an invalid iris record")
                accepted = press(ctypes.byref(cell), corner)
                if cell.captive_code != 0x44 or cell.flags != (index & 1) << 7:
                    raise SystemExit(f"Native iris changed map bytes at index {index}")
                if accepted != (bool(opened) or bool((word >> 8) & 15)):
                    raise SystemExit(f"Iris acceptance mismatch at index {index}, input {inputs}")
                if (cell.type != expected_cell.type or
                        cell.captive_iris_index != expected_cell.captive_iris_index):
                    raise SystemExit(f"Iris state mismatch at index {index}, input {inputs}")
                compared += 1
                if opened:
                    # The next click receives the open-panel flag in CH.
                    # CAPPO clears the completed input record and requests
                    # a redraw. Check each possible first click independently.
                    open_word = word
                    for next_corner, (next_x, next_y) in enumerate(corners):
                        next_cell = MapCell.from_buffer_copy(cell)
                        cpu.mem_write(record_address, open_word.to_bytes(2, "little"))
                        opened.clear()
                        for reg, value in ((UC_X86_REG_SP, 0xFFFC),
                                           (UC_X86_REG_DI, 0x5FFE),
                                           (UC_X86_REG_BX, next_x),
                                           (UC_X86_REG_DX, next_y),
                                           (UC_X86_REG_CX, 0x1000)):
                            cpu.reg_write(reg, value)
                        cpu.mem_write(0x9FFFC, b"\x00\x70")
                        cpu.emu_start(0x17A5A, 0x17000, count=300)
                        next_word = int.from_bytes(cpu.mem_read(record_address, 2), "little")
                        next_expected = MapCell()
                        if (not opened or not restore(ctypes.byref(next_expected), next_word, False)
                                or not press(ctypes.byref(next_cell), next_corner)
                                or next_cell.type != next_expected.type
                                or next_cell.captive_iris_index != next_expected.captive_iris_index):
                            raise SystemExit(f"Open iris follow-up mismatch at index {index}")
                        reopened_compared += 1
                    break
    print(f"Native iris press transitions compared={compared}, "
          f"open follow-ups={reopened_compared}, map checks={map_checks}, differences=0")


if __name__ == "__main__":
    main()
