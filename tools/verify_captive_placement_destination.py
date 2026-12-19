#!/usr/bin/env python3
"""Compare marked destination selection with local CAPPO, stopping at external effects."""
import argparse
import ctypes
from pathlib import Path

from verify_captive_gm_map import read_dos_executable, unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    parser.add_argument("library", type=Path)
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
    from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS,
                                   UC_X86_REG_SP, UC_X86_REG_IP)
    module = unpack_lzexe(read_dos_executable(args.cappo, "CAPPO.EXE"))
    data = 0x0E3F * 16
    byte = ctypes.c_uint8

    class Slots(ctypes.Structure):
        _fields_ = [("slots", byte * 256), ("cursor", ctypes.c_uint16)]

    class Party(ctypes.Structure):
        _fields_ = [("position", ctypes.c_uint16), ("facing", ctypes.c_uint),
                    ("order", byte * 4), ("inactive_mask", byte)]

    run = ctypes.CDLL(str(args.library.resolve())).captive_cappo_placement_expire_pass_with_party
    run.argtypes = [ctypes.POINTER(Slots), byte, ctypes.POINTER(ctypes.c_size_t),
                    ctypes.POINTER(byte), ctypes.c_size_t, ctypes.POINTER(byte),
                    ctypes.c_size_t, ctypes.c_uint16, ctypes.c_void_p, ctypes.c_void_p,
                    ctypes.c_void_p, ctypes.POINTER(Party)]
    run.restype = ctypes.c_bool
    image = (byte * len(module)).from_buffer_copy(module)
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, module)
    cpu.mem_write(0x1000E, b"\x00")
    base = 0x1E3F0
    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x1E3F),
                       (UC_X86_REG_SS, 0x9000)):
        cpu.reg_write(reg, value)
    external = []

    def stop(uc, address, size, _):
        external.append(address)
        uc.emu_stop()

    for address in (0x14E54, 0x1501A, 0x18999, 0x14E0C):
        cpu.hook_add(UC_HOOK_CODE, stop, begin=address, end=address)
    compared = deferred = external_count = 0
    for facing in range(4):
        indices = module[data + 0x5E28 + 4 * facing:data + 0x5E2C + 4 * facing]
        for direction in range(4):
            dx, dy = ((0, -1), (-1, 0), (0, 1), (1, 0))[direction]
            x, y = 20 + dx, 12 + dy
            position = y << 8 | x
            for selector in range(16):
                if not module[data + 0x9C0C + 9 * direction + selector] & 0x80:
                    continue
                for source in (0x22, 0x60, 0x6C, 0x70, 0x72):
                    for inactive in (0, 1, 3, 7, 15):
                        slots = Slots()
                        for i in range(0, 256, 8):
                            slots.slots[i] = slots.slots[i + 1] = 0xC0
                        slots.slots[:8] = bytes((20, 12, source, 0, 0,
                                                 direction << 6 | selector, 4, 0))
                        original = bytes(slots.slots)
                        grid = (byte * 2048)()
                        grid[12 * 64 + 20] = 0x20
                        grid[y * 64 + x] = 0xA0
                        original_grid = bytes(grid)
                        party = Party(position, facing, (byte * 4)(0, 1, 2, 3), inactive)
                        offset = ctypes.c_size_t()
                        accepted = run(ctypes.byref(slots), 0, ctypes.byref(offset), image,
                                       len(module), grid, 2048, 3, None, None, None,
                                       ctypes.byref(party))
                        cpu.mem_write(base + 0x5EF5, original)
                        cpu.mem_write(base + 0x7CB3, original_grid)
                        cpu.mem_write(base + 0x5E80, bytes((x, 0, y, 0)))
                        cpu.mem_write(base + 0x5E38, indices)
                        cpu.mem_write(base + 0x8D7B, b"\x00\x00")
                        cpu.mem_write(base + 0x929B, b"\x00")
                        cpu.mem_write(base + 0x92AF, b"\xff")
                        cpu.mem_write(base + 0x5FF5, b"\x00\x00")
                        for i in range(4):
                            cpu.mem_write(base + 0x8DC7 + i * 0x10E + 0x32,
                                          (2 if inactive & (1 << i) else 0).to_bytes(2, "little"))
                        cpu.reg_write(UC_X86_REG_SP, 0xFFFC)
                        external.clear()
                        cpu.emu_start(0x15042, 0x15063, count=50000)
                        if external:
                            external_count += 1
                            if accepted:
                                raise ValueError(f"Native skipped external effect: "
                                                 f"{facing}/{direction}/{selector}/{source}/{inactive}")
                            continue
                        if not accepted:
                            deferred += 1
                            continue
                        if (cpu.reg_read(UC_X86_REG_IP) != 0x5063 or
                            bytes(cpu.mem_read(base + 0x5EF5, 256)) != bytes(slots.slots) or
                            int.from_bytes(cpu.mem_read(base + 0x5FF5, 2), "little") != slots.cursor or
                            bytes(cpu.mem_read(base + 0x7CB3, 2048)) != bytes(grid)):
                            raise ValueError(f"Destination differs: "
                                             f"{facing}/{direction}/{selector}/{source}/{inactive}")
                        compared += 1
    if not compared or not external_count:
        raise ValueError("Missing supported or external-effect cases")
    print(f"Marked destination cases={compared}, external={external_count}, "
          f"conservative={deferred}, differences=0")


if __name__ == "__main__":
    main()
