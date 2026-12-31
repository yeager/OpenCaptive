#!/usr/bin/env python3
"""Inspect CAPPO's reset continuation with external calls intercepted locally."""
import argparse
from pathlib import Path
import random

from verify_captive_gm_map import unpack_lzexe


def verify(image):
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
    from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_ES,
        UC_X86_REG_SS, UC_X86_REG_SP, UC_X86_REG_IP, UC_X86_REG_EFLAGS)

    if image[0x5500:0x5509] != bytes.fromhex("505351525756551e06"):
        raise ValueError("unexpected CAPPO reset entry")
    cs, ds, ss = 0x4000, 0x6000, 0x9000
    dungeon = 0x0e3f * 16
    code = cs * 16
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    cpu.mem_write(code, image[:0x10000])
    for reg, value in ((UC_X86_REG_CS, cs), (UC_X86_REG_DS, ds),
                       (UC_X86_REG_SS, ss), (UC_X86_REG_EFLAGS, 2)):
        cpu.reg_write(reg, value)
    # These calls are outside the reset continuation being checked. Preserve
    # registers and simulate a near return without executing their bodies.
    external = {0x55d4, 0x55ed, 0x5714, 0x5626, 0x0ce1, 0xd7cc, 0x53bf}
    calls = []

    def intercept(machine, address, size, _):
        offset = address - code
        if offset not in external:
            return
        calls.append(offset)
        sp = machine.reg_read(UC_X86_REG_SP)
        ret = int.from_bytes(machine.mem_read(ss * 16 + sp, 2), "little")
        machine.reg_write(UC_X86_REG_SP, (sp + 2) & 0xffff)
        machine.reg_write(UC_X86_REG_IP, ret)

    cpu.hook_add(UC_HOOK_CODE, intercept)
    rng = random.Random(0x5500)

    def put(offset, data):
        cpu.mem_write(dungeon + offset, data)

    def word(offset):
        return int.from_bytes(cpu.mem_read(dungeon + offset, 2), "little")

    for flag in (0, 1, 2):
        for context in (0, 1):
            put(0x92c4, bytes([flag]))
            put(0x92e2, context.to_bytes(2, "little"))
            put(0x9297, b"\xff")
            put(0x92f4, b"\xff\xff")
            put(0x92ea, b"\xff\xff")
            put(0x92e4, b"\x00\x00")
            put(0x92c5, b"\x00")
            initial = rng.randbytes(24)
            source = rng.randbytes(24)
            alternate = rng.randbytes(24)
            put(0x8d45, initial)
            put(0x5e4c, source)
            # 0xc45c is used by the alternate branch.
            put(0xc45c, alternate)
            calls.clear()
            cpu.reg_write(UC_X86_REG_DS, ds)
            cpu.reg_write(UC_X86_REG_ES, ds)
            cpu.reg_write(UC_X86_REG_SP, 0xfffc)
            cpu.mem_write(ss * 16 + 0xfffc, (0xff00).to_bytes(2, "little"))
            cpu.emu_start(code + 0x5500, code + 0xff00, count=500)
            if cpu.reg_read(UC_X86_REG_IP) != 0xff00:
                raise AssertionError("reset continuation did not return")
            if cpu.reg_read(UC_X86_REG_DS) != ds or cpu.reg_read(UC_X86_REG_ES) != ds:
                raise AssertionError("caller segments were not restored")
            if word(0x92be) or word(0x92c2):
                raise AssertionError("reset counters were not cleared")
            if flag == 1:
                if cpu.mem_read(dungeon + 0x9297, 1) != b"\x00" or word(0x92f4):
                    raise AssertionError("active reset did not clear pending state")
                if word(0x92ea) or word(0x92e4) != 0xffff:
                    raise AssertionError("active reset did not clear selection")
                if word(0x92e2) != (0xffff if context == 0 else context):
                    raise AssertionError("reset context differs")
            elif cpu.mem_read(dungeon + 0x92c5, 1) != b"\x00":
                raise AssertionError("inactive reset did not clear its ready flag")
            expected_calls = [0x55d4, 0x55ed] * 4 + [0x5714, 0x5626]
            if flag == 1:
                expected_calls.append(0x0ce1)
                if context == 0:
                    expected_calls.append(0xd7cc)
            expected_calls.append(0x53bf)
            if calls != expected_calls:
                raise AssertionError("reset external call sequence differs")
            if bytes(cpu.mem_read(dungeon + 0x8d45, 24)) != (alternate if flag == 1 else source):
                raise AssertionError("reset copy differs")
    return 6


def verify_dispatch_reset(image):
    """Check the combined dispatcher and reset with a shared dungeon segment."""
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
    from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_ES,
        UC_X86_REG_SS, UC_X86_REG_SP, UC_X86_REG_IP, UC_X86_REG_EFLAGS)

    code, dungeon, stack = 0x40000, 0x0e3f0, 0x90000
    cases = [(3, seed, 0, 40) for seed in (0, 0xffff)]
    cases += [(phase, 0, context, counter) for phase in (1, 2)
              for context in (0, 1) for counter in (0, 1)]
    for phase, seed, context, counter in cases:
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x100000)
        cpu.mem_write(code, image[:0x10000])
        for reg, value in ((UC_X86_REG_CS, 0x4000), (UC_X86_REG_DS, 0x0e3f),
                (UC_X86_REG_ES, 0x0e3f), (UC_X86_REG_SS, 0x9000),
                (UC_X86_REG_SP, 0xfffc), (UC_X86_REG_EFLAGS, 2)):
            cpu.reg_write(reg, value)
        def put(offset, value, size=2):
            cpu.mem_write(dungeon + offset, value.to_bytes(size, "little"))
        def get(offset, size=2):
            return int.from_bytes(cpu.mem_read(dungeon + offset, size), "little")
        for offset, value in ((0x92e2, 7 if phase == 3 else 0), (0x92f4, counter), (0x92e4, 0),
                (0x92e0, seed), (0x8cfd, phase), (0x8d75, context),
                (0x92f6, 0x1234), (0x931e, 2), (0x9320, 2)):
            put(offset, value)
        put(0x9297, 0xff, 1)
        put(0x92c4, 0, 1)
        cpu.mem_write(stack + 0xfffc, b"\x00\xff")

        def intercept(machine, address, size, _):
            if address - code not in (0xcb60, 0x55d4, 0x55ed, 0x5714,
                                       0x5626, 0x0ce1, 0xd7cc, 0x53bf):
                return
            sp = machine.reg_read(UC_X86_REG_SP)
            ret = int.from_bytes(machine.mem_read(stack + sp, 2), "little")
            machine.reg_write(UC_X86_REG_SP, (sp + 2) & 0xffff)
            machine.reg_write(UC_X86_REG_IP, ret)
        cpu.hook_add(UC_HOOK_CODE, intercept)
        cpu.emu_start(code + 0x6440, code + 0xff00, count=1000)
        if cpu.reg_read(UC_X86_REG_IP) != 0xff00:
            raise AssertionError("combined reset did not return")
        expected = ((seed + 1) & 0xffff, 0) if phase == 3 else (seed, 2)
        if (get(0x92c4, 1), get(0x92e2), get(0x92f4), get(0x9297, 1),
                get(0x92e0), get(0x931e)) != (1, 0xffff, 0, 0, *expected):
            raise AssertionError("combined reset state differs")
        if phase != 3 and (get(0x8d75), get(0x92f6)) != (0, 0xfffe if context else 0x1234):
            raise AssertionError("refresh context differs")
    return len(cases)


def verify_probe_reset(image):
    """Run D7CC through its four record banks and the held-event slot."""
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
    from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS,
        UC_X86_REG_SS, UC_X86_REG_SP, UC_X86_REG_IP)

    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    code, data = 0x40000, 0x0e3f0
    cpu.mem_write(code, image[:0x10000])
    for reg, value in ((UC_X86_REG_CS, 0x4000), (UC_X86_REG_DS, 0x0e3f),
                       (UC_X86_REG_SS, 0x9000), (UC_X86_REG_SP, 0xfffc)):
        cpu.reg_write(reg, value)
    cpu.mem_write(0x9fffc, b"\x00\xff")
    slots = [0x8dc7 + d * 0x10e + 0x36 + s * 4
             for d in range(4) for s in range(24)] + [0x92ce]
    expected = []
    for i, offset in enumerate(slots):
        record = bytes((i, 0x5b if i % 2 == 0 else 0x5c, 3, 4))
        cpu.mem_write(data + offset, record)
        expected.append(bytes(4) if record[1] == 0x5b else record)
    cpu.emu_start(code + 0xd7cc, code + 0xd81e, count=10000)
    if cpu.reg_read(UC_X86_REG_IP) != 0xd81e:
        raise AssertionError("probe reset did not reach the generation boundary")
    for offset, record in zip(slots, expected):
        if bytes(cpu.mem_read(data + offset, 4)) != record:
            raise AssertionError("probe reset differs")
    return len(slots)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo_exe", type=Path)
    args = parser.parse_args()
    image = unpack_lzexe(args.cappo_exe.read_bytes())
    print(f"CAPPO reset continuation cases={verify(image)}, "
          f"combined dispatcher cases={verify_dispatch_reset(image)}, "
          f"probe slots={verify_probe_reset(image)}, differences=0")


if __name__ == "__main__":
    main()
