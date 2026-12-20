#!/usr/bin/env python3
"""Check the CAPPO placement continuation when the party occupies the slot.

This isolates the branch with the original busy word set. It does not infer
when the live game sets that word.
"""
import argparse
import ctypes
from pathlib import Path

from verify_captive_gm_map import read_dos_executable, unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path, help="Local DOS archive or executable")
    parser.add_argument("--library", type=Path, help="Optional shared build of native placement code")
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
    from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS,
                                   UC_X86_REG_SP, UC_X86_REG_SI, UC_X86_REG_IP)

    module = unpack_lzexe(read_dos_executable(args.cappo, "CAPPO.EXE"))
    if module[0x4E76:0x4E7A] != bytes.fromhex("807c0266"):
        raise ValueError("Unexpected CAPPO placement entry")
    base = 0x1E3F0
    compared = 0
    for code in range(256):
        for redraw_gate in (0, 1):
            cpu = Uc(UC_ARCH_X86, UC_MODE_16)
            cpu.mem_map(0, 0x200000)
            cpu.mem_write(0x10000, module)
            record = bytes((23, 17, code, 0, 0, 0x25, 4, 0))
            cpu.mem_write(base + 0x5EF5, record)
            cpu.mem_write(base + 0x5E80, bytes((23, 0, 17, 0)))
            cpu.mem_write(base + 0x8D7B, b"\x01\x00")
            cpu.mem_write(base + 0x92AF, bytes((redraw_gate,)))
            cpu.mem_write(base + 0x7CB3 + 17 * 64 + 23, b"\xa0")
            cpu.mem_write(0x9FFFC, b"\x00\x70")
            for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x1E3F),
                               (UC_X86_REG_SS, 0x9000), (UC_X86_REG_SP, 0xFFFC),
                               (UC_X86_REG_SI, 0x5EF5)):
                cpu.reg_write(reg, value)
            draws = []

            def intercept_draw(uc, address, size, data):
                sp = uc.reg_read(UC_X86_REG_SP)
                target = int.from_bytes(uc.mem_read(0x90000 + sp, 2), "little")
                uc.reg_write(UC_X86_REG_SP, (sp + 2) & 0xFFFF)
                uc.reg_write(UC_X86_REG_IP, target)
                draws.append(True)

            cpu.hook_add(UC_HOOK_CODE, intercept_draw, begin=0x1A029, end=0x1A029)
            cpu.emu_start(0x14E76, 0x17000, count=1000)
            expected = bytearray(record)
            if not redraw_gate:
                expected[5] ^= 0x80
            if (cpu.reg_read(UC_X86_REG_IP) != 0x7000 or
                bytes(cpu.mem_read(base + 0x5EF5, 8)) != expected or
                bytes(cpu.mem_read(base + 0x7CB3 + 17 * 64 + 23, 1)) != b"\xa0" or
                len(draws) != int(not redraw_gate)):
                raise ValueError(f"Unexpected continuation for {code:02x}/{redraw_gate}")
            compared += 1
    # A different party position returns before selector matching. Check both
    # coordinate comparisons, including the busy-word cases.
    elsewhere = 0
    for code in range(256):
        for party in ((22, 17), (23, 16)):
            for busy in (0, 1):
                cpu = Uc(UC_ARCH_X86, UC_MODE_16)
                cpu.mem_map(0, 0x200000)
                cpu.mem_write(0x10000, module)
                record = bytes((23, 17, code, 0, 0, 0x25, 4, 0))
                cpu.mem_write(base + 0x5EF5, record)
                cpu.mem_write(base + 0x5E80, bytes((party[0], 0, party[1], 0)))
                cpu.mem_write(base + 0x8D7B, bytes((busy, 0)))
                cpu.mem_write(base + 0x92AF, b"\xff")
                cell = base + 0x7CB3 + 17 * 64 + 23
                cpu.mem_write(cell, b"\xa0")
                cpu.mem_write(0x9FFFC, b"\x00\x70")
                for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x1E3F),
                                   (UC_X86_REG_SS, 0x9000), (UC_X86_REG_SP, 0xFFFC),
                                   (UC_X86_REG_SI, 0x5EF5)):
                    cpu.reg_write(reg, value)
                cpu.emu_start(0x14E76, 0x17000, count=10000)
                if (cpu.reg_read(UC_X86_REG_IP) != 0x7000 or
                    bytes(cpu.mem_read(base + 0x5EF5, 8)) != record or
                    bytes(cpu.mem_read(cell, 1)) != b"\xa0"):
                    raise ValueError(f"Different-position continuation differs at {code}/{party}/{busy}")
                elsewhere += 1
    # With redraw gated by the placement pass, selectors that match none of
    # the orientation indices leave the slot unchanged for either busy state.
    unmatched = 0
    data = 0x0E3F * 16
    for direction in range(4):
        indices = module[data + 0x5E28 + 4 * direction:data + 0x5E2C + 4 * direction]
        for selector in range(16):
            pointer = int.from_bytes(module[data + 0x9C90 + 2 * selector:
                                            data + 0x9C92 + 2 * selector], "little")
            count = module[data + pointer]
            candidates = module[data + pointer + 1:data + pointer + 2 + (count if count <= 128 else 0)]
            if any(index in candidates for index in indices):
                continue
            for busy in (0, 1):
                cpu = Uc(UC_ARCH_X86, UC_MODE_16)
                cpu.mem_map(0, 0x200000)
                cpu.mem_write(0x10000, module)
                record = bytes((23, 17, 0x69, 0, 0, selector, 4, 0))
                cpu.mem_write(base + 0x5EF5, record)
                cpu.mem_write(base + 0x5E80, bytes((23, 0, 17, 0)))
                cpu.mem_write(base + 0x5E38, bytes(indices))
                cpu.mem_write(base + 0x8D7B, bytes((busy, 0)))
                cpu.mem_write(base + 0x92AF, b"\xff")
                cpu.mem_write(0x9FFFC, b"\x00\x70")
                for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x1E3F),
                                   (UC_X86_REG_SS, 0x9000), (UC_X86_REG_SP, 0xFFFC),
                                   (UC_X86_REG_SI, 0x5EF5)):
                    cpu.reg_write(reg, value)
                cpu.emu_start(0x14E76, 0x17000, count=1000)
                if (cpu.reg_read(UC_X86_REG_IP) != 0x7000 or
                        bytes(cpu.mem_read(base + 0x5EF5, 8)) != record):
                    raise ValueError(f"Unmatched party continuation differs at {direction}/{selector}/{busy}")
                unmatched += 1
    if not unmatched:
        raise ValueError("No unmatched party selectors checked")
    if args.library:
        byte = ctypes.c_uint8
        class Slots(ctypes.Structure):
            _fields_ = [("slots", byte * 256), ("cursor", ctypes.c_uint16)]
        lib = ctypes.CDLL(str(args.library.resolve()))
        run = lib.captive_cappo_placement_expire_pass_at_party
        run.argtypes = [ctypes.POINTER(Slots), byte, ctypes.POINTER(ctypes.c_size_t),
                        ctypes.POINTER(byte), ctypes.c_size_t, ctypes.POINTER(byte),
                        ctypes.c_size_t, ctypes.c_uint16, ctypes.c_void_p,
                        ctypes.c_void_p, ctypes.c_void_p, ctypes.c_uint16, ctypes.c_uint]
        run.restype = ctypes.c_bool
        image = (byte * len(module)).from_buffer_copy(module)
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x200000)
        cpu.mem_write(0x10000, module)
        cpu.mem_write(0x1000E, b"\x00")
        for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x1E3F),
                           (UC_X86_REG_SS, 0x9000)):
            cpu.reg_write(reg, value)
        table = 0x0E3F * 16 + 0x9C0C
        checked = 0
        for position in range(2048):
            x, y = position % 64, position // 64
            for direction in range(4):
                selector = next(i for i in range(16)
                                if not module[table + 9 * direction + i] & 0x80)
                record = bytes((x, y, 0x70, 0, 0, direction << 6 | selector, 4, 0))
                slots = Slots()
                for i in range(0, 256, 8):
                    slots.slots[i] = slots.slots[i + 1] = 0xC0
                slots.slots[0:8] = record
                original = bytes(slots.slots)
                grid = (byte * 2048)()
                grid[position] = 0xA0
                party = ((y + 1) % 32 << 8) | x
                offset = ctypes.c_size_t()
                if not run(ctypes.byref(slots), 0, ctypes.byref(offset), image, len(module),
                           grid, 2048, 3, None, None, None, party, 0):
                    raise ValueError(f"Native pass deferred at {x},{y}/{direction}")
                cpu.mem_write(base + 0x5EF5, original)
                cpu.mem_write(base + 0x7CB3, bytes(grid))
                cpu.mem_write(base + 0x5E80, bytes((party & 255, 0, party >> 8, 0)))
                cpu.mem_write(base + 0x5FF5, b"\x00\x00")
                cpu.mem_write(0x9FFFC, b"\x00\x70")
                cpu.reg_write(UC_X86_REG_DS, 0x1E3F)
                cpu.reg_write(UC_X86_REG_SP, 0xFFFC)
                cpu.reg_write(UC_X86_REG_SI, 0x5EF5)
                cpu.emu_start(0x14C96, 0x17000, count=1000)
                if cpu.reg_read(UC_X86_REG_IP) != 0x7000:
                    raise ValueError("Original placement did not return")
                cpu.emu_start(0x15054, 0x1505E, count=30)
                if (bytes(cpu.mem_read(base + 0x5EF5, 256)) != bytes(slots.slots) or
                    int.from_bytes(cpu.mem_read(base + 0x5FF5, 2), "little") != slots.cursor or
                    bytes(cpu.mem_read(base + 0x7CB3, 2048)) != bytes(grid)):
                    raise ValueError(f"Placement differs at {x},{y}/{direction}: "
                        f"native={bytes(slots.slots[:8]).hex()} "
                        f"original={bytes(cpu.mem_read(base + 0x5EF5, 8)).hex()} "
                        f"cursor={slots.cursor}/{int.from_bytes(cpu.mem_read(base + 0x5FF5, 2), 'little')}")
                checked += 1
        class Party(ctypes.Structure):
            _fields_ = [("position", ctypes.c_uint16), ("facing", ctypes.c_uint),
                        ("order", byte * 4), ("inactive_mask", byte)]

        run_party = lib.captive_cappo_placement_expire_pass_with_party
        run_party.argtypes = [ctypes.POINTER(Slots), byte, ctypes.POINTER(ctypes.c_size_t),
                              ctypes.POINTER(byte), ctypes.c_size_t, ctypes.POINTER(byte),
                              ctypes.c_size_t, ctypes.c_uint16, ctypes.c_void_p,
                              ctypes.c_void_p, ctypes.c_void_p, ctypes.POINTER(Party)]
        run_party.restype = ctypes.c_bool
        same_unmatched = 0
        data = 0x0E3F * 16
        for facing in range(4):
            indices = module[data + 0x5E28 + 4 * facing:data + 0x5E2C + 4 * facing]
            for direction in range(4):
                for selector in range(16):
                    selection = module[table + 9 * direction + selector]
                    if selection & 0x80:
                        continue
                    pointer = int.from_bytes(module[data + 0x9C90 + 2 * selection:
                                                    data + 0x9C92 + 2 * selection], "little")
                    count = module[data + pointer]
                    candidates = module[data + pointer + 1:
                                        data + pointer + 2 + (count if count <= 128 else 0)]
                    for inactive in range(16):
                        if any(not (inactive & (1 << i)) and index in candidates
                               for i, index in enumerate(indices)):
                            continue
                        record = bytes((20, 12, 0x70, 0, 0, direction << 6 | selector, 4, 0))
                        slots = Slots()
                        for i in range(0, 256, 8):
                            slots.slots[i] = slots.slots[i + 1] = 0xC0
                        slots.slots[0:8] = record
                        original = bytes(slots.slots)
                        grid = (byte * 2048)()
                        grid[12 * 64 + 20] = 0xA0
                        offset = ctypes.c_size_t()
                        party = Party(0x0C14, facing, (byte * 4)(0, 1, 2, 3), inactive)
                        if not run_party(ctypes.byref(slots), 0, ctypes.byref(offset), image,
                                         len(module), grid, 2048, 3, None, None, None,
                                         ctypes.byref(party)):
                            raise ValueError(f"Unmatched native pass deferred at {facing}/{direction}/{selector}/{inactive}")
                        cpu.mem_write(base + 0x5EF5, original)
                        cpu.mem_write(base + 0x7CB3, bytes(grid))
                        cpu.mem_write(base + 0x5E80, bytes((20, 0, 12, 0)))
                        cpu.mem_write(base + 0x5E38, bytes(indices))
                        cpu.mem_write(base + 0x8D7B, b"\x00\x00")
                        cpu.mem_write(base + 0x92AF, b"\xff")
                        cpu.mem_write(base + 0x5FF5, b"\x00\x00")
                        for i in range(4):
                            cpu.mem_write(base + 0x8DC7 + i * 0x10E + 0x32,
                                          (2 if inactive & (1 << i) else 0).to_bytes(2, "little"))
                        cpu.reg_write(UC_X86_REG_DS, 0x1E3F)
                        cpu.reg_write(UC_X86_REG_SP, 0xFFFC)
                        cpu.emu_start(0x15042, 0x15063, count=50000)
                        if (cpu.reg_read(UC_X86_REG_IP) != 0x5063 or
                            bytes(cpu.mem_read(base + 0x5EF5, 256)) != bytes(slots.slots) or
                            bytes(cpu.mem_read(base + 0x7CB3, 2048)) != bytes(grid)):
                            raise ValueError(f"Same-position pass differs at {facing}/{direction}/{selector}/{inactive}")
                        same_unmatched += 1
        if not same_unmatched:
            raise ValueError("No same-position unmatched cases checked")
        # Cover the remaining record classes at a marked party position.
        # Only compare native passes that claim to have resolved the record.
        # Stop at external effects, which require separate state modelling.
        from unicorn import UC_HOOK_CODE
        # Install hooks before executing any code on this CPU. Translated
        # blocks from the earlier checks can otherwise bypass new hooks.
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x200000)
        cpu.mem_write(0x10000, module)
        cpu.mem_write(0x1000E, b"\x00")
        for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x1E3F),
                           (UC_X86_REG_SS, 0x9000)):
            cpu.reg_write(reg, value)
        external = []
        def stop_external(uc, address, size, data):
            external.append(address)
            uc.emu_stop()
        for address in (0x14E54, 0x1501A, 0x18999, 0x14E0C):
            cpu.hook_add(UC_HOOK_CODE, stop_external, begin=address, end=address)
        classes = 0
        deferred_safe = []
        external_cases = 0
        for facing in range(4):
            indices = module[data + 0x5E28 + 4 * facing:data + 0x5E2C + 4 * facing]
            for direction in range(4):
                for selector in range(16):
                    if module[table + 9 * direction + selector] & 0x80:
                        continue
                    for code in range(0x73):
                        for flag in (0, 0x80):
                            for inactive in (0, 1, 3, 7, 15):
                                record = bytes((20, 12, code, flag, 0,
                                                direction << 6 | selector, 4, 0))
                                slots = Slots()
                                for i in range(0, 256, 8):
                                    slots.slots[i] = slots.slots[i + 1] = 0xC0
                                slots.slots[0:8] = record
                                original = bytes(slots.slots)
                                grid = (byte * 2048)()
                                grid[12 * 64 + 20] = 0xA0
                                offset = ctypes.c_size_t()
                                party = Party(0x0C14, facing, (byte * 4)(0, 1, 2, 3), inactive)
                                accepted = run_party(ctypes.byref(slots), 0, ctypes.byref(offset), image,
                                                 len(module), grid, 2048, 3, None, None, None,
                                                 ctypes.byref(party))
                                cpu.mem_write(base + 0x5EF5, original)
                                cpu.mem_write(base + 0x7CB3, bytes(grid))
                                cpu.mem_write(base + 0x5E80, bytes((20, 0, 12, 0)))
                                cpu.mem_write(base + 0x5E38, bytes(indices))
                                cpu.mem_write(base + 0x8D7B, b"\x00\x00")
                                cpu.mem_write(base + 0x92AF, b"\xff")
                                cpu.mem_write(base + 0x5FF5, b"\x00\x00")
                                for i in range(4):
                                    cpu.mem_write(base + 0x8DC7 + i * 0x10E + 0x32,
                                                  (2 if inactive & (1 << i) else 0).to_bytes(2, "little"))
                                cpu.reg_write(UC_X86_REG_DS, 0x1E3F)
                                cpu.reg_write(UC_X86_REG_SP, 0xFFFC)
                                external.clear()
                                cpu.emu_start(0x15042, 0x15063, count=50000)
                                if external:
                                    # Matched 67h..6Eh/70h continuations. The
                                    # full continuation is checked separately by
                                    # verify_captive_placement_matched_party.py.
                                    if accepted and (0x67 <= code <= 0x6E or code == 0x70) and flag == 0 and external[0] == 0x18999:
                                        continue
                                    if accepted:
                                        raise ValueError(f"Native pass skipped an external effect at "
                                                         f"{facing}/{direction}/{code}/{flag}/{inactive}: {external[0]:x}")
                                    external_cases += 1
                                    continue
                                if not accepted:
                                    deferred_safe.append((facing, direction, code, flag, inactive))
                                    continue
                                if (cpu.reg_read(UC_X86_REG_IP) != 0x5063 or
                                    bytes(cpu.mem_read(base + 0x5EF5, 256)) != bytes(slots.slots) or
                                    int.from_bytes(cpu.mem_read(base + 0x5FF5, 2), "little") != slots.cursor or
                                    bytes(cpu.mem_read(base + 0x7CB3, 2048)) != bytes(grid)):
                                    raise ValueError(f"Marked record differs at {facing}/{direction}/{code}/{flag}")
                                classes += 1
        if deferred_safe:
            raise ValueError(f"Native pass deferred without an external call: {deferred_safe[:8]}")
        if not classes:
            raise ValueError("No additional marked record classes checked")
        print(f"Native unflagged 70h with party elsewhere checked={checked}, "
              f"same-position unmatched={same_unmatched}, marked classes={classes}, "
              f"external effects deferred={external_cases}")
    print(f"Placement continuations checked={compared}, elsewhere={elsewhere}, unmatched={unmatched}, differences=0")


if __name__ == "__main__":
    main()
