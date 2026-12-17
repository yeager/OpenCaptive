#!/usr/bin/env python3
"""Compare CAPPO's north-edge return flag with the native helper."""
import argparse
from pathlib import Path
import random
import struct
import subprocess

from verify_captive_gm_map import unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo_exe", type=Path)
    parser.add_argument("native_helper", type=Path)
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
    from unicorn.x86_const import UC_X86_REG_CS, UC_X86_REG_DS

    image = unpack_lzexe(args.cappo_exe.read_bytes())
    if image[0x700E:0x7011] != bytes.fromhex("a1805e"):
        raise ValueError("unexpected CAPPO return edge")
    rng = random.Random(700)
    cases = []
    for i in range(1000):
        x = rng.randrange(65536)
        y = 0 if i & 1 else rng.randrange(1, 65536)
        facing = 0 if i & 2 else rng.randrange(1, 256)
        target = x if i & 4 else rng.randrange(65536)
        phase = 3 if i & 8 else rng.randrange(4, 65536)
        cases.append((x, y, facing, target, phase, rng.randrange(256)))
    output = subprocess.check_output(
        [str(args.native_helper.resolve()), "--return-edge"], text=True,
        input="".join(" ".join(map(str, case)) + "\n" for case in cases)).splitlines()
    if len(output) != len(cases):
        raise ValueError("invalid native result count")
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, image)
    cpu.reg_write(UC_X86_REG_CS, 0x1000)
    cpu.reg_write(UC_X86_REG_DS, 0x3000)
    stopped = []

    def stop_at_boundary(uc, address, size, _):
        if address in (0x16F70, 0x17023):
            stopped.append(True)
            uc.emu_stop()

    cpu.hook_add(UC_HOOK_CODE, stop_at_boundary)
    differences = 0
    for (x, y, facing, target, phase, dirty), line in zip(cases, output):
        # The edge routine does not gate on the independent return clock.
        return_phase = rng.choice((0, 1, 2, 3, 4, 65535))
        cpu.mem_write(0x3931E, struct.pack("<H", return_phase))
        for offset, value in ((0x5E80, x), (0x5E82, y), (0x5E7E, target), (0x8CFD, phase)):
            cpu.mem_write(0x30000 + offset, struct.pack("<H", value))
        cpu.mem_write(0x35E84, bytes([facing]))
        cpu.mem_write(0x39297, bytes([dirty]))
        stopped.clear()
        cpu.emu_start(0x16F5F, 0x17024, count=40)
        if not stopped:
            raise ValueError("CAPPO did not reach a return boundary")
        differences += int(line) != cpu.mem_read(0x39297, 1)[0]
        differences += int.from_bytes(cpu.mem_read(0x3931E, 2), "little") != return_phase
    print(f"Return edge cases={len(cases)}, differences={differences}")
    return int(differences != 0)


if __name__ == "__main__":
    raise SystemExit(main())
