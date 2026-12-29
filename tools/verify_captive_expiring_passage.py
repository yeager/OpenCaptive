#!/usr/bin/env python3
"""Compare expiring passage slots with local CAPPO, keeping data local."""
import argparse
import ctypes as c
from pathlib import Path
import random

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
    data = 0x0e3f * 16
    base = 0x10000 + data
    byte = c.c_uint8

    class Slots(c.Structure):
        _fields_ = [("slots", byte * 256), ("cursor", c.c_uint16)]

    class Party(c.Structure):
        _fields_ = [("position", c.c_uint16), ("facing", c.c_uint),
                    ("order", byte * 4), ("inactive_mask", byte)]

    class Passage(c.Structure):
        _fields_ = [("position", c.c_uint16), ("direction", byte),
                    ("flags", byte), ("active", byte)]

    class Context(c.Structure):
        _fields_ = [("records", c.POINTER(Passage)), ("depth", c.c_uint16),
                    ("random_high", byte), ("groups", c.POINTER(byte)),
                    ("groups_size", c.c_size_t),
                    # The C pass copies the complete context. These tests leave
                    # the optional fields after groups_size zero-initialized.
                    ("optional_context", c.c_uint64 * 32)]

    run = c.CDLL(str(args.library.resolve())).captive_cappo_placement_expire_pass_with_passages
    run.argtypes = [c.POINTER(Slots), byte, c.c_void_p, c.POINTER(byte), c.c_size_t,
                    c.POINTER(byte), c.c_size_t, c.c_uint16, c.c_void_p, c.c_void_p,
                    c.c_void_p, c.POINTER(Party), c.POINTER(Context)]
    run.restype = c.c_bool
    image = (byte * len(module)).from_buffer_copy(module)
    rng = random.Random(0x985c)
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, module)
    cpu.mem_write(0x15036, b"\x3f\x1e")  # Relocated DS immediate.
    cpu.mem_write(0x12a5b, b"\x3f\x1e")  # 2A5A also loads DGROUP.
    cpu.mem_write(0x186c6, b"\x3f\x1e")  # 86C4 selects a droid record.
    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x1e3f),
                       (UC_X86_REG_SS, 0x9000)):
        cpu.reg_write(reg, value)

    def skip_draw(uc, address, size, _):
        sp = uc.reg_read(UC_X86_REG_SP)
        ret = int.from_bytes(uc.mem_read(0x90000 + sp, 2), "little")
        uc.reg_write(UC_X86_REG_SP, (sp + 2) & 0xffff)
        uc.reg_write(UC_X86_REG_IP, ret)

    cpu.hook_add(UC_HOOK_CODE, skip_draw, begin=0x1a029, end=0x1a029)
    def reject_effect(uc, address, size, _):
        raise ValueError(f"Unexpected active party or group effect at {address:05x}")

    cpu.hook_add(UC_HOOK_CODE, reject_effect, begin=0x18989, end=0x18989)
    cpu.hook_add(UC_HOOK_CODE, reject_effect, begin=0x18a31, end=0x18a31)
    checked = adjacent = same = deferred = pending_checked = 0
    for trial in range(1024):
        x, y = rng.randrange(3, 60), rng.randrange(3, 28)
        position = (y << 8) | x
        px, py = rng.randrange(64), rng.randrange(32)
        if trial % 4:
            px = x + rng.choice((-2, -1, 0, 1, 2))
            py = y + rng.choice((-2, -1, 0, 1, 2))
        if trial % 8 == 0:
            px, py = x, y
        party_pos = (py << 8) | px
        depth, high = rng.randrange(32), rng.randrange(256)
        slots = Slots()
        for i in range(0, 256, 8):
            slots.slots[i] = slots.slots[i+1] = 0xc0
        slots.cursor = rng.randrange(32) * 8
        # The last slot isolates the opening from subsequent scans of the
        # newly written placements.
        source = rng.choice([n for n in range(0x67) if n not in (0x60, 0x61, 0x6c)])
        pending = trial % 2 == 1
        slots.slots[248:] = bytes((x, y, source, 0, 0, 0x10 if pending else 0,
                                  rng.randrange(2, 256) if pending else 1, 0))
        bank = (Passage * 4)()
        for i in range(4):
            bank[i] = Passage(position if i < trial % 5 else 0xffff,
                              rng.randrange(256), rng.randrange(256), rng.randrange(2))
        original_bank = [(p.position, p.direction, p.flags, p.active) for p in bank]
        original_slots = bytes(slots.slots)
        original_cursor = slots.cursor
        grid = (byte * 2048)()
        grid[y*64+x] = 0x22 | (trial & 1) | (0x80 if trial & 2 else 0)
        original_grid = bytes(grid)
        order = list(range(4))
        rng.shuffle(order)
        facing, inactive = rng.randrange(4), rng.randrange(16)
        party = Party(party_pos, facing, (byte * 4)(*order), inactive)
        groups = (byte * 4)(0x82, 0x88, 0x81, 0x88)
        context = Context(bank, depth, high, groups, len(groups))
        if not run(c.byref(slots), 0, None, image, len(module), grid, 2048, 3,
                   None, None, None, c.byref(party), c.byref(context)):
            deferred += 1
            continue
        def word(offset, value):
            cpu.mem_write(base + offset, value.to_bytes(2, "little"))
        cpu.mem_write(base + 0x5ef5, original_slots)
        cpu.mem_write(base + 0x7cb3, original_grid)
        word(0x5ff5, original_cursor)
        word(0x5e80, party_pos & 255)
        word(0x5e82, party_pos >> 8)
        word(0x8d79, depth)
        cpu.mem_write(base + 0x9309, bytes([high]))
        cpu.mem_write(base + 0x929b, b"\0")
        cpu.mem_write(base + 0x92c4, b"\0")
        word(0x8d7b, 0)
        selected = bytearray(4)
        for i, slot in enumerate(order):
            selected[slot] = module[data + 0x5e28 + 4 * facing + i]
        cpu.mem_write(base + 0x5e38, bytes(selected))
        for i in range(4):
            word(0x8dc7 + i * 0x10e + 0x32, 2 if inactive & (1 << i) else 0)
        word(0x6a4f, 0xffff)
        word(0x6a51, 0x8000)  # Empty group index for 29F3.
        for i, (p, d, f, a) in enumerate(original_bank):
            cpu.mem_write(base + 0x93ae + 4*i, p.to_bytes(2, "little") + bytes([d, f]))
            cpu.mem_write(base + 0x93be + i, bytes([a]))
        cpu.mem_write(0x9fffc, b"\x00\x70")
        cpu.reg_write(UC_X86_REG_SP, 0xfffc)
        cpu.emu_start(0x15042, 0x17000, count=50000)
        if cpu.reg_read(UC_X86_REG_IP) != 0x7000:
            raise ValueError(f"CAPPO pass did not return at trial {trial}, "
                             f"IP={cpu.reg_read(UC_X86_REG_IP):04x}")
        if (bytes(cpu.mem_read(base + 0x5ef5, 256)) != bytes(slots.slots) or
                int.from_bytes(cpu.mem_read(base + 0x5ff5, 2), "little") != slots.cursor or
                bytes(cpu.mem_read(base + 0x7cb3, 2048)) != bytes(grid)):
            actual = bytes(cpu.mem_read(base + 0x5ef5, 256))
            different = [i for i in range(256) if actual[i] != slots.slots[i]]
            raise ValueError(f"Slot or map mismatch at trial {trial}, "
                             f"slot bytes={[(i, actual[i], slots.slots[i]) for i in different[:24]]}, cursor="
                             f"{int.from_bytes(cpu.mem_read(base + 0x5ff5, 2), 'little')}/{slots.cursor}, "
                             f"map equal={bytes(cpu.mem_read(base + 0x7cb3, 2048)) == bytes(grid)}")
        for i, p in enumerate(bank):
            raw = bytes(cpu.mem_read(base + 0x93ae + 4*i, 4))
            if (int.from_bytes(raw[:2], "little"), raw[2], raw[3],
                    cpu.mem_read(base + 0x93be + i, 1)[0]) != (
                    p.position, p.direction, p.flags, p.active):
                raise ValueError(f"Passage table mismatch at trial {trial}")
        checked += 1
        pending_checked += int(pending)
        adjacent += int(abs(px - x) == 1 or abs(py - y) == 1)
        same += int(px == x and py == y)
    if not adjacent or not same or not deferred or not pending_checked:
        raise ValueError("Missing neighbour or deferred coverage")
    print(f"Expiring passage passes compared={checked}, neighbour={adjacent}, same={same}, "
          f"pending={pending_checked}, deferred={deferred}, differences=0")


if __name__ == "__main__":
    main()
