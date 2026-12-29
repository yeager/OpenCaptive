#!/usr/bin/env python3
"""Compare the first passage placement ordinal with local CAPPO."""
import argparse
from pathlib import Path
import struct
import subprocess

from verify_captive_gm_map import read_dos_executable, unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    parser.add_argument("helper", type=Path)
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
    from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_ES,
                                   UC_X86_REG_SS, UC_X86_REG_SP, UC_X86_REG_IP)

    image = unpack_lzexe(read_dos_executable(args.cappo, "CAPPO.EXE"))
    if image[0x9887:0x988b] != bytes.fromhex("8b0e798d"):
        raise ValueError("Unexpected CAPPO passage routine")
    cases = [(depth, high, gate) for depth in (*range(18), 255, 65535)
             for high in range(256) for gate in (0, 255)]
    native = subprocess.check_output(
        [str(args.helper.resolve()), "--passage-ordinal"],
        input="".join(f"{d} {h} {g}\n" for d, h, g in cases),
        text=True).splitlines()
    if len(native) != len(cases):
        raise ValueError("Unexpected native result count")
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, image)
    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x3000),
                       (UC_X86_REG_ES, 0x3000), (UC_X86_REG_SS, 0x9000)):
        cpu.reg_write(reg, value)
    reached = []

    def observe(machine, address, size, _):
        if address == 0x16f35:
            reached.append(True)
            machine.emu_stop()

    cpu.hook_add(UC_HOOK_CODE, observe)

    def word(offset, value):
        cpu.mem_write(0x30000 + offset, struct.pack("<H", value))

    def call(offset):
        cpu.mem_write(0x9fffc, b"\x00\x70")
        cpu.reg_write(UC_X86_REG_SP, 0xfffc)
        cpu.emu_start(0x10000 + offset, 0x17000, count=200)

    for (depth, high, gate), expected in zip(cases, native):
        word(0x8d79, depth)
        word(0x9309, high)
        cpu.mem_write(0x3929b, bytes([gate]))
        word(0x5e95, 0x0c14)
        cpu.mem_write(0x39c71, b"\x71\x18")
        word(0x5ff5, 0)
        word(0x5efd, 0x8888)
        call(0x9887)
        if cpu.reg_read(UC_X86_REG_IP) != 0x7000:
            raise ValueError("Passage calculation did not return")
        reached.clear()
        call(0x6eff)
        if not reached:
            raise ValueError("Placement writer was not reached")
        actual = cpu.mem_read(0x39c73, 1)[0]
        if actual != int(expected):
            raise ValueError(f"Ordinal mismatch for {depth}/{high}/{gate}")
        record = bytes(cpu.mem_read(0x35efd, 8))
        if record != bytes((20, 12, 0x71, 0x18, actual, 4, 0x14, 1)):
            raise ValueError("Placement ring record mismatch")
    # 71B1 calls 98E8 directly. It does not set 929B; the caller's
    # current gate controls the 9887 calculation. 98E3 is a separate entry.
    from unicorn.x86_const import UC_X86_REG_SI, UC_X86_REG_AX
    redraw = []
    ordinals = []

    def observe_redraw(machine, address, size, _):
        if address == 0x18933:
            raise AssertionError("Unexpected adjacent-party effect")
        if address == 0x19962:
            redraw.append((int.from_bytes(machine.mem_read(0x35e95, 2), "little"),
                           machine.mem_read(0x3929b, 1)[0],
                           machine.reg_read(UC_X86_REG_SI)))
        if address == 0x16eff:
            value = machine.reg_read(UC_X86_REG_AX)
            ordinals.append(255 if value >> 8 else value & 255)
            machine.emu_stop()

    redraw_hook = cpu.hook_add(UC_HOOK_CODE, observe_redraw)
    expected_ordinals = dict(zip(cases, map(int, native)))
    for i in range(256):
        position = ((i % 32) << 8) | (i % 64)
        depth, high, gate = i % 18, (i * 73) & 255, (255 if i & 1 else 0)
        word(0x5e80, position & 255)
        word(0x5e82, position >> 8)
        word(0x5e95, position)
        word(0x8d6b, 0x7cb3)
        word(0x8d79, depth)
        word(0x9309, high)
        cpu.mem_write(0x3929b, bytes([gate]))
        cpu.mem_write(0x30000 + 0x7cb3 + (position >> 8) * 64 + (position & 255), b"\x22")
        cpu.reg_write(UC_X86_REG_AX, position)
        redraw.clear()
        ordinals.clear()
        call(0x98e8)
        if redraw != [(position, gate, 0x5e95)] or ordinals != [expected_ordinals[depth, high, gate]]:
            raise AssertionError("Unexpected party redraw boundary")
        # A dropped item enters through 8419, which resolves the current
        # party cell and calls 71A6 without setting the passage gate.
        cpu.mem_write(0x3929b, b"\x00")
        cpu.mem_write(0x30000 + 0x7cb3 + (position >> 8) * 64 + (position & 255), b"\x22")
        # Keep the test record outside the map, which starts at DS:7CB3.
        cpu.mem_write(0x31000, b"\x00\x5b\x00\x00")
        cpu.reg_write(UC_X86_REG_SI, 0x1000)
        redraw.clear()
        ordinals.clear()
        call(0x8419)
        if redraw != [(position, 0, 0x5e95)] or ordinals != [expected_ordinals[depth, high, 0]]:
            raise AssertionError(f"Unexpected dropped-item passage ordinal: {i}, {redraw}, {ordinals}")
    # Verify the lifetime of 929B as well as its value at the writer.
    # Skip 985C here so the caller can return through 996C.
    cpu.hook_del(redraw_hook)
    gates = []

    def observe_gate(machine, address, size, _):
        if address == 0x19962:
            gates.append(machine.mem_read(0x3929b, 1)[0])
            machine.reg_write(UC_X86_REG_IP, 0x9965)

    cpu.hook_add(UC_HOOK_CODE, observe_gate)
    for entry in (0x98e3, 0x98e8):
        for gate in range(256):
            position = 0x0c14
            word(0x5e80, 20)
            word(0x5e82, 12)
            word(0x5e95, position)
            cpu.mem_write(0x3929b, bytes([gate]))
            cpu.reg_write(UC_X86_REG_AX, position)
            gates.clear()
            call(entry)
            if (gates != [255 if entry == 0x98e3 else gate] or
                cpu.reg_read(UC_X86_REG_IP) != 0x7000 or
                cpu.mem_read(0x3929b, 1)[0] != 0):
                raise AssertionError(f"Unexpected passage gate lifetime: {entry:x}/{gate}")
    print(f"Passage placement ordinals compared={len(cases)}, party redraws=256, "
          "drop redraws=256, gate lifetimes=512, differences=0")


if __name__ == "__main__":
    main()
